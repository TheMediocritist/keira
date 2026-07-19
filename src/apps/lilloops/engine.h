#pragma once

// LilLoop — Nanoloop-inspired 4x4 step sequencer / synthesizer for Keira OS.
// Reuses LilTracker's DSP primitives (waveforms, effects, note tables, I2S sink)
// but has its own 4-channel engine with per-step attack/decay envelopes.

#include <FreeRTOS.h>
#include <semphr.h>
#include <stdint.h>

#include "../liltracker/note.h"
#include "../liltracker/waveforms.h"
#include "../liltracker/effects.h"
#include "../liltracker/sink.h"

#define LL_CHANNEL_COUNT 4
#define LL_STEP_COUNT    16
#define LL_PATTERN_COUNT 8
#define LL_SONG_LENGTH   16

#define LL_SAMPLE_RATE   44100
#define LL_BUFFER_SIZE   512

#define LL_MIN_BPM       40
#define LL_MAX_BPM       320

#define LL_VAL_MAX       15 // volume/attack/decay are 0..15, Nanoloop-style

typedef struct {
    uint8_t on; // 0 = rest, 1 = trigger
    noteinfo_t note;
    uint8_t volume; // 0..15
    uint8_t attack; // 0..15 (0 = instant)
    uint8_t decay; // 0..15 (15 = ~2 s ring-out)
    effect_t fx;
} PACKED ll_step_t;

typedef struct {
    ll_step_t steps[LL_STEP_COUNT];
} PACKED ll_pattern_t;

typedef struct {
    waveform_t waveform;
    uint8_t volume; // channel mix level 0..15
    ll_pattern_t patterns[LL_PATTERN_COUNT];
} PACKED ll_channel_t;

typedef struct {
    char magic[4]; // "LLP1"
    int16_t bpm;
    uint8_t songLength; // used rows in song
    uint8_t songLoop; // reserved (always loops)
    uint8_t song[LL_SONG_LENGTH][LL_CHANNEL_COUNT]; // pattern index per channel
    ll_channel_t channels[LL_CHANNEL_COUNT];
} PACKED ll_project_t;

typedef enum : uint8_t {
    LL_MODE_STOPPED,
    LL_MODE_PATTERN, // loop the currently edited pattern per channel
    LL_MODE_SONG, // play the song chain
} ll_play_mode_t;

// Runtime voice state (one per channel)
typedef struct {
    float frequency; // 0 = silent
    float baseAmp; // step volume * channel volume, 0..1
    float attackSec;
    float decaySec;
    float triggerTime; // engine time when the step was triggered
    effect_t fx;
    float fxStartTime;
    waveform_t waveform;
} ll_voice_t;

class LoopEngine {
public:
    LoopEngine();
    ~LoopEngine();

    // Project data. UI accesses it through the mutex helpers below.
    ll_project_t project;

    void resetProject();
    void lock();
    void unlock();

    // Audio task lifecycle: start() when the app opens, shutdown() when it exits.
    void start(Sink* sink);
    void shutdown();

    // Playback control
    void playPattern(const uint8_t patternPerChannel[LL_CHANNEL_COUNT]);
    void playSong(uint8_t startRow);
    void stop();
    bool isPlaying();
    ll_play_mode_t getMode();
    uint8_t getPlayStep(); // 0..15, current step while playing
    uint8_t getPlayRow(); // current song row in song mode

    // Live preview of a single step (used while editing notes)
    void previewStep(uint8_t channelIndex, const ll_step_t* step);

    float masterVolume; // 0..1

    // Visualizer: last combined buffer copy
    int16_t visBuffer[LL_BUFFER_SIZE];

#ifdef LL_HOST_SIM
    // Host-only hook: used by the desktop simulator to pull audio without a
    // FreeRTOS task. Not compiled on the device.
    void hostRender(int16_t* out, uint32_t sampleCount) { renderBuffer(out, sampleCount); }
#endif

private:
    void audioTask();
    void triggerStep(uint8_t channelIndex, const ll_step_t* step);
    void renderBuffer(int16_t* out, uint32_t sampleCount);

    SemaphoreHandle_t xMutex;
    SemaphoreHandle_t xTaskDone;
    Sink* sink;

    volatile ll_play_mode_t mode;
    volatile bool shutdownRequest;
    volatile bool taskRunning;
    volatile uint8_t playStep;
    volatile uint8_t playRow;
    uint8_t activePatterns[LL_CHANNEL_COUNT];

    int64_t currentSample;
    int64_t nextStepSample;

    ll_voice_t voices[LL_CHANNEL_COUNT];
};
