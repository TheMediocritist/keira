#include <math.h>
#include <string.h>

#include "engine.h"
#include "lilka/serial.h"
#include "keira/utils/acquire.h"
#include "keira/mutex.h"

#define LL_SECONDS_PER_SAMPLE (1.0f / LL_SAMPLE_RATE)

LoopEngine::LoopEngine() :
    masterVolume(0.25f),
    xMutex(xSemaphoreCreateMutex()),
    xTaskDone(xSemaphoreCreateBinary()),
    sink(NULL),
    mode(LL_MODE_STOPPED),
    shutdownRequest(false),
    taskRunning(false),
    playStep(0),
    playRow(0),
    currentSample(0),
    nextStepSample(0) {
    KMTX_UNLOCK(xMutex);
    KMTX_UNLOCK(xTaskDone);
    memset(visBuffer, 0, sizeof(visBuffer));
    memset(voices, 0, sizeof(voices));
    resetProject();
}

LoopEngine::~LoopEngine() {
    shutdown();
    vSemaphoreDelete(xMutex);
    vSemaphoreDelete(xTaskDone);
}

void LoopEngine::lock() {
    KMTX_LOCK(xMutex);
}

void LoopEngine::unlock() {
    KMTX_UNLOCK(xMutex);
}

void LoopEngine::resetProject() {
    Acquire acquire(xMutex);
    memset(&project, 0, sizeof(project));
    memcpy(project.magic, "LLP1", 4);
    project.bpm = 120;
    project.songLength = 1;
    project.songLoop = 1;
    const waveform_t defaultWaves[LL_CHANNEL_COUNT] = {
        WAVEFORM_SQUARE, WAVEFORM_SQUARE, WAVEFORM_TRIANGLE, WAVEFORM_NOISE};
    for (int c = 0; c < LL_CHANNEL_COUNT; c++) {
        ll_channel_t* ch = &project.channels[c];
        ch->waveform = defaultWaves[c];
        ch->volume = 12;
        for (int p = 0; p < LL_PATTERN_COUNT; p++) {
            for (int s = 0; s < LL_STEP_COUNT; s++) {
                ll_step_t* step = &ch->patterns[p].steps[s];
                step->on = 0;
                step->note = {0, 4}; // C-4
                step->volume = 12;
                step->attack = 0;
                step->decay = 6;
                step->fx = {EFFECT_TYPE_NONE, 0};
            }
        }
    }
}

bool LoopEngine::isPlaying() {
    return mode != LL_MODE_STOPPED;
}

ll_play_mode_t LoopEngine::getMode() {
    return mode;
}

uint8_t LoopEngine::getPlayStep() {
    return playStep;
}

uint8_t LoopEngine::getPlayRow() {
    return playRow;
}

void LoopEngine::start(Sink* newSink) {
    if (taskRunning) {
        return;
    }
    {
        Acquire acquire(xMutex);
        sink = newSink;
    }
    shutdownRequest = false;
    mode = LL_MODE_STOPPED;
    KMTX_LOCK(xTaskDone);
    taskRunning = true;
    if (xTaskCreatePinnedToCore(
            [](void* pv) {
                LoopEngine* engine = static_cast<LoopEngine*>(pv);
                engine->audioTask();
                engine->taskRunning = false;
                KMTX_UNLOCK(engine->xTaskDone);
                vTaskDelete(NULL);
            },
            "lilloopAudio",
            8192,
            this,
            1,
            nullptr,
            0
        ) != pdPASS) {
        lilka::serial.err("LilLoop: failed to create audio task");
        taskRunning = false;
        KMTX_UNLOCK(xTaskDone);
    }
}

void LoopEngine::shutdown() {
    if (!taskRunning) {
        return;
    }
    shutdownRequest = true;
    KMTX_LOCK(xTaskDone);
    KMTX_UNLOCK(xTaskDone);
}

void LoopEngine::playPattern(const uint8_t patternPerChannel[LL_CHANNEL_COUNT]) {
    Acquire acquire(xMutex);
    memcpy(activePatterns, patternPerChannel, LL_CHANNEL_COUNT);
    playStep = 0;
    nextStepSample = currentSample; // trigger step 0 on the next sample
    mode = LL_MODE_PATTERN;
}

void LoopEngine::playSong(uint8_t startRow) {
    Acquire acquire(xMutex);
    if (startRow >= project.songLength) {
        startRow = 0;
    }
    playRow = startRow;
    for (int c = 0; c < LL_CHANNEL_COUNT; c++) {
        activePatterns[c] = project.song[startRow][c];
    }
    playStep = 0;
    nextStepSample = currentSample;
    mode = LL_MODE_SONG;
}

void LoopEngine::stop() {
    Acquire acquire(xMutex);
    mode = LL_MODE_STOPPED;
    // Voices keep ringing out naturally (decay envelopes finish on their own)
}

void LoopEngine::previewStep(uint8_t channelIndex, const ll_step_t* step) {
    Acquire acquire(xMutex);
    ll_step_t s = *step;
    s.on = 1; // force audible even if the step is a rest
    triggerStep(channelIndex, &s);
}

// Must be called with xMutex held
void LoopEngine::triggerStep(uint8_t channelIndex, const ll_step_t* step) {
    if (!step->on) {
        return; // rests don't cut the ringing note; decay does
    }
    ll_voice_t* voice = &voices[channelIndex];
    const ll_channel_t* channel = &project.channels[channelIndex];
    noteinfo_t note = step->note;
    voice->frequency = note.toFrequency();
    voice->baseAmp = (step->volume / (float)LL_VAL_MAX) * (channel->volume / (float)LL_VAL_MAX);
    voice->attackSec = (step->attack / (float)LL_VAL_MAX) * 0.25f; // up to 250 ms
    // Decay: from short blip to ~2 s ring-out (quadratic mapping feels right)
    float d = step->decay / (float)LL_VAL_MAX;
    voice->decaySec = 0.03f + d * d * 2.0f;
    voice->triggerTime = currentSample * LL_SECONDS_PER_SAMPLE;
    voice->fx = step->fx;
    voice->fxStartTime = voice->triggerTime;
    voice->waveform = channel->waveform;
}

void LoopEngine::renderBuffer(int16_t* out, uint32_t sampleCount) {
    Acquire acquire(xMutex);
    int64_t samplesPerStep = (int64_t)(LL_SAMPLE_RATE * 60.0f / (project.bpm * 4)); // 16th notes

    for (uint32_t i = 0; i < sampleCount; i++) {
        if (mode != LL_MODE_STOPPED && currentSample >= nextStepSample) {
            for (int c = 0; c < LL_CHANNEL_COUNT; c++) {
                const ll_step_t* step = &project.channels[c].patterns[activePatterns[c]].steps[playStep];
                triggerStep(c, step);
            }
            nextStepSample = currentSample + samplesPerStep;
            uint8_t next = (playStep + 1) % LL_STEP_COUNT;
            if (next == 0 && mode == LL_MODE_SONG) {
                uint8_t row = (playRow + 1) % project.songLength;
                playRow = row;
                for (int c = 0; c < LL_CHANNEL_COUNT; c++) {
                    activePatterns[c] = project.song[row][c];
                }
            }
            playStep = next;
        }

        float timeSec = currentSample * LL_SECONDS_PER_SAMPLE;
        float mix = 0.0f;
        for (int c = 0; c < LL_CHANNEL_COUNT; c++) {
            ll_voice_t* voice = &voices[c];
            if (voice->frequency <= 0.0f || voice->baseAmp <= 0.0f) {
                continue;
            }
            float t = timeSec - voice->triggerTime;
            float env;
            if (voice->attackSec > 0.0f && t < voice->attackSec) {
                env = t / voice->attackSec;
            } else {
                float td = t - voice->attackSec;
                env = 1.0f - td / voice->decaySec;
                if (env <= 0.0f) {
                    voice->frequency = 0.0f; // voice finished
                    continue;
                }
                env *= env; // quadratic tail sounds more natural
            }

            float freq = voice->frequency;
            float amp = voice->baseAmp * env;
            float phase = 0.0f;
            effect_fn_t fxFn = effect_functions[voice->fx.type];
            fxFn(timeSec, timeSec - voice->fxStartTime, &freq, &amp, &phase, voice->fx.param);

            waveform_fn_t waveFn = waveform_functions[voice->waveform];
            if (waveFn) {
                mix += waveFn(timeSec, freq, amp, phase);
            }
        }
        mix = mix / LL_CHANNEL_COUNT * masterVolume * 4.0f; // headroom boost, then clamp
        if (mix > 1.0f) mix = 1.0f;
        if (mix < -1.0f) mix = -1.0f;
        out[i] = (int16_t)(mix * 32767.0f);
        currentSample++;
    }
}

void LoopEngine::audioTask() {
    int16_t buffer[LL_BUFFER_SIZE];
    Sink* localSink;
    {
        Acquire acquire(xMutex);
        localSink = sink;
    }
    if (localSink) {
        localSink->start();
    }
    while (!shutdownRequest) {
        renderBuffer(buffer, LL_BUFFER_SIZE);
        memcpy(visBuffer, buffer, sizeof(buffer));
        if (localSink) {
            localSink->write(buffer, LL_BUFFER_SIZE);
        } else {
            vTaskDelay(pdMS_TO_TICKS(LL_BUFFER_SIZE * 1000 / LL_SAMPLE_RATE));
        }
    }
    if (localSink) {
        localSink->stop();
    }
    mode = LL_MODE_STOPPED;
    memset(visBuffer, 0, sizeof(visBuffer));
}
