#include <lilka.h>
#include <SD.h>

#include "keira/keira.h"
#include "lilloops.h"
#include "../liltracker/i2s_sink.h"
#include "keira/utils/defer.h"
#include "keira/utils/string.h"

#define LILLOOP_DIR "/lilloop"
#define LILLOOP_EXT ".llp"

// ---- Parameter lanes editable via A + d-pad ----
typedef enum : uint8_t {
    LANE_NOTE, // up/down = semitone, left/right = octave
    LANE_VOLUME, // up/down = volume
    LANE_ATTACK,
    LANE_DECAY,
    LANE_FX, // up/down = fx type, left/right = fx param
    LANE_COUNT,
} param_lane_t;

static const char* laneNames[LANE_COUNT] = {"NOTE", "VOL", "ATK", "DEC", "FX"};

static const char* waveNames[WAVEFORM_COUNT] = {"----", "SQR", "SAW", "TRI", "SIN", "NSE"};

static const char* noteNames[12] =
    {"C-", "C#", "D-", "D#", "E-", "F-", "F#", "G-", "G#", "A-", "A#", "B-"};

LilLoopsApp::LilLoopsApp() : App("LilLoop") {
    // this->setFlags(APP_FLAG_FULLSCREEN);
    this->setktCore(1);
    this->setktStackSize(16384);
    this->initialPath = "";
}

LilLoopsApp::LilLoopsApp(String path) : LilLoopsApp() {
    this->initialPath = lilka::fileutils.getLocalPathInfo(path).path;
}

void LilLoopsApp::run() {
    I2SSink i2sSink;
    engine.start(&i2sSink);
    Defer stopEngine([this]() { engine.shutdown(); });

    if (initialPath.length()) {
        loadProject(initialPath);
    }

    while (!exitRequested) {
        canvas->fillScreen(lilka::colors::White);
        canvas->setFont(FONT_8x13);
        canvas->setTextColor(lilka::colors::Black, lilka::colors::Black);
        canvas->setTextBound(0, 0, canvas->width(), canvas->height());

        if (screen == 0) {
            drawGrid();
        } else if (screen == 1) {
            drawSong();
        } else {
            drawSettings();
        }
        queueDraw();

        lilka::State state = lilka::controller.getState();

        // ---- Global keys ----
        if (state.select.justPressed) {
            screen = (screen + 1) % 3;
            continue;
        }
        if (state.start.justPressed) {
            mainMenu();
            continue;
        }
        if (state.d.justPressed) {
            if (engine.isPlaying()) {
                engine.stop();
            } else if (screen == 1) {
                engine.playSong(songCursorRow);
            } else {
                engine.playPattern(patternIndex);
            }
            continue;
        }

        bool dpad = state.up.justPressed || state.down.justPressed || state.left.justPressed ||
                    state.right.justPressed;

        if (screen == 0) {
            // ================= GRID SCREEN =================
            engine.lock();
            ll_step_t* step =
                &engine.project.channels[channelIndex].patterns[patternIndex[channelIndex]].steps[cursorStep];

            if (state.a.pressed && dpad) {
                // Edit the current parameter lane
                if (paramLane == LANE_NOTE) {
                    noteinfo_t n = step->note;
                    if (state.up.justPressed) n.add(1);
                    if (state.down.justPressed) n.add(-1);
                    if (state.right.justPressed) n.add(12);
                    if (state.left.justPressed) n.add(-12);
                    step->note = n;
                } else if (paramLane == LANE_VOLUME) {
                    if (state.up.justPressed && step->volume < LL_VAL_MAX) step->volume++;
                    if (state.down.justPressed && step->volume > 0) step->volume--;
                } else if (paramLane == LANE_ATTACK) {
                    if (state.up.justPressed && step->attack < LL_VAL_MAX) step->attack++;
                    if (state.down.justPressed && step->attack > 0) step->attack--;
                } else if (paramLane == LANE_DECAY) {
                    if (state.up.justPressed && step->decay < LL_VAL_MAX) step->decay++;
                    if (state.down.justPressed && step->decay > 0) step->decay--;
                } else if (paramLane == LANE_FX) {
                    if (state.up.justPressed) step->fx.type = (effect_type_t)((step->fx.type + 1) % EFFECT_TYPE_COUNT);
                    if (state.down.justPressed)
                        step->fx.type =
                            (effect_type_t)((step->fx.type + EFFECT_TYPE_COUNT - 1) % EFFECT_TYPE_COUNT);
                    if (state.right.justPressed) step->fx.param++;
                    if (state.left.justPressed) step->fx.param--;
                }
                step->on = 1;
                ll_step_t preview = *step;
                engine.unlock();
                if (!engine.isPlaying()) {
                    engine.previewStep(channelIndex, &preview);
                }
            } else if (state.b.pressed && dpad) {
                // Channel / pattern navigation
                if (state.left.justPressed)
                    channelIndex = (channelIndex + LL_CHANNEL_COUNT - 1) % LL_CHANNEL_COUNT;
                if (state.right.justPressed) channelIndex = (channelIndex + 1) % LL_CHANNEL_COUNT;
                if (state.up.justPressed)
                    patternIndex[channelIndex] = (patternIndex[channelIndex] + 1) % LL_PATTERN_COUNT;
                if (state.down.justPressed)
                    patternIndex[channelIndex] =
                        (patternIndex[channelIndex] + LL_PATTERN_COUNT - 1) % LL_PATTERN_COUNT;
                engine.unlock();
            } else if (dpad) {
                // Move cursor in the 4x4 grid
                int x = cursorStep % 4;
                int y = cursorStep / 4;
                if (state.left.justPressed) x = (x + 3) % 4;
                if (state.right.justPressed) x = (x + 1) % 4;
                if (state.up.justPressed) y = (y + 3) % 4;
                if (state.down.justPressed) y = (y + 1) % 4;
                cursorStep = y * 4 + x;
                engine.unlock();
            } else if (state.c.justPressed) {
                paramLane = (paramLane + 1) % LANE_COUNT;
                engine.unlock();
            } else {
                engine.unlock();
            }

            // A tap (press+release with no d-pad edit during the hold) toggles the step
            if (state.a.justPressed) {
                editedDuringHold = false;
            }
            if (state.a.pressed && dpad) {
                editedDuringHold = true;
            }
            if (state.a.justReleased && !editedDuringHold) {
                engine.lock();
                ll_step_t* s =
                    &engine.project.channels[channelIndex].patterns[patternIndex[channelIndex]].steps[cursorStep];
                s->on = !s->on;
                bool nowOn = s->on;
                ll_step_t preview = *s;
                engine.unlock();
                if (nowOn && !engine.isPlaying()) {
                    engine.previewStep(channelIndex, &preview);
                }
            }
        } else if (screen == 1) {
            // ================= SONG SCREEN =================
            engine.lock();
            if (state.a.pressed && dpad) {
                uint8_t* cell = &engine.project.song[songCursorRow][songCursorCol];
                if (state.up.justPressed) *cell = (*cell + 1) % LL_PATTERN_COUNT;
                if (state.down.justPressed) *cell = (*cell + LL_PATTERN_COUNT - 1) % LL_PATTERN_COUNT;
                if (state.right.justPressed && engine.project.songLength < LL_SONG_LENGTH)
                    engine.project.songLength++;
                if (state.left.justPressed && engine.project.songLength > 1) {
                    engine.project.songLength--;
                    if (songCursorRow >= engine.project.songLength)
                        songCursorRow = engine.project.songLength - 1;
                }
            } else if (dpad) {
                if (state.left.justPressed)
                    songCursorCol = (songCursorCol + LL_CHANNEL_COUNT - 1) % LL_CHANNEL_COUNT;
                if (state.right.justPressed) songCursorCol = (songCursorCol + 1) % LL_CHANNEL_COUNT;
                if (state.up.justPressed)
                    songCursorRow = (songCursorRow + engine.project.songLength - 1) % engine.project.songLength;
                if (state.down.justPressed)
                    songCursorRow = (songCursorRow + 1) % engine.project.songLength;
            }
            engine.unlock();
        } else {
            // ================= SETTINGS SCREEN =================
            // Rows: 0 = BPM, 1 = master volume, 2..5 = channel waveform, 6..9 = channel volume
            constexpr uint8_t SETTINGS_ROWS = 2 + LL_CHANNEL_COUNT * 2;
            engine.lock();
            if (dpad) {
                if (state.up.justPressed) settingsCursor = (settingsCursor + SETTINGS_ROWS - 1) % SETTINGS_ROWS;
                if (state.down.justPressed) settingsCursor = (settingsCursor + 1) % SETTINGS_ROWS;
                int delta = state.right.justPressed ? 1 : (state.left.justPressed ? -1 : 0);
                if (delta != 0) {
                    if (settingsCursor == 0) {
                        int bpm = engine.project.bpm + delta * (state.a.pressed ? 20 : 5);
                        if (bpm < LL_MIN_BPM) bpm = LL_MIN_BPM;
                        if (bpm > LL_MAX_BPM) bpm = LL_MAX_BPM;
                        engine.project.bpm = bpm;
                    } else if (settingsCursor == 1) {
                        float v = engine.masterVolume + delta * 0.05f;
                        if (v < 0.0f) v = 0.0f;
                        if (v > 1.0f) v = 1.0f;
                        engine.masterVolume = v;
                    } else if (settingsCursor < 2 + LL_CHANNEL_COUNT) {
                        uint8_t c = settingsCursor - 2;
                        int w = (engine.project.channels[c].waveform + delta + WAVEFORM_COUNT) % WAVEFORM_COUNT;
                        if (w == WAVEFORM_CONT) w = delta > 0 ? WAVEFORM_SQUARE : WAVEFORM_NOISE;
                        engine.project.channels[c].waveform = (waveform_t)w;
                    } else {
                        uint8_t c = settingsCursor - 2 - LL_CHANNEL_COUNT;
                        int v = engine.project.channels[c].volume + delta;
                        if (v < 0) v = 0;
                        if (v > LL_VAL_MAX) v = LL_VAL_MAX;
                        engine.project.channels[c].volume = v;
                    }
                }
            }
            engine.unlock();
        }

        vTaskDelay(pdMS_TO_TICKS(16));
    }
}

// ============================================================ DRAWING

void LilLoopsApp::drawGrid() {
    const int32_t w = canvas->width();
    const int32_t h = canvas->height();
    const int32_t footerH = 40;
    const int32_t gridArea = h - footerH;
    const int32_t cellSpace = 10;
    const int32_t cell = (gridArea < w ? gridArea : w) / 4 - cellSpace;
    const int32_t gridW = cell * 4;
    const int32_t gx = (w - gridW) / 2;
    const int32_t gy = (gridArea - gridW) / 2;

    engine.lock();
    ll_pattern_t* pattern = &engine.project.channels[channelIndex].patterns[patternIndex[channelIndex]];
    uint8_t playStep = engine.getPlayStep();
    bool playing = engine.isPlaying();
    ll_step_t cursorStepCopy = pattern->steps[cursorStep];
    int16_t bpm = engine.project.bpm;
    waveform_t wave = engine.project.channels[channelIndex].waveform;

    for (int s = 0; s < LL_STEP_COUNT; s++) {
        int x = gx + (s % 4) * cell;
        int y = gy + (s / 4) * cell;
        int pad = cell / 8;
        ll_step_t* step = &pattern->steps[s];

        // The playhead inverts the whole cell
        bool isPlayhead = playing && ((playStep + LL_STEP_COUNT - 1) % LL_STEP_COUNT) == s;
        if (isPlayhead) {
            canvas->fillRect(x + 1, y + 1, cell * 0.25, cell * 0.25, lilka::colors::Black);
        }
        uint16_t fg = isPlayhead ? lilka::colors::Black : lilka::colors::Black;

        // draw all 16 cells
        canvas->drawRect(x, y, cell, cell, fg);

        // REFERENCE
        // step->on — uint8_t, 0 = rest / 1 = trigger
        // step->note — noteinfo_t (packed struct)
        //     step->note.index — uint8_t, semitone within octave, 0..11 (0=C, 1=C#, …, 11=B)
        //     step->note.octave — uint8_t, 0..9
        //     step->note.add(int16_t semitones) — transpose in place; handles octave rollover
        //     step->note.toFrequency() — float Hz
        //     step->note.toStr() — char* like "C-4"
        //     step->note.fromFrequency(float) — inverse of toFrequency
        // step->volume — uint8_t, 0..15 (Nanoloop-style)
        // step->attack — uint8_t, 0..15 (0 = instant, 15 ≈ 250 ms)
        // step->decay — uint8_t, 0..15 (0 ≈ 30 ms blip, 15 ≈ 2 s ring-out; quadratic mapping)
        // step->fx — effect_t (packed struct from LilTracker's effects.h)
        // step->fx.type — effect_type_t enum: EFFECT_TYPE_NONE, EFFECT_TYPE_ARPEGGIO, EFFECT_TYPE_VIBRATO, EFFECT_TYPE_TREMOLO, EFFECT_TYPE_VOLUME_SLIDE
        // step->fx.param — uint8_t, effect-specific parameter byte (for arpeggio: high nibble = first offset, low nibble = second, hence 0x47)
        
        if (step->on) {
            // Filled circle; radius shows step volume
            int maxR = (cell - pad * 4) / 2;
            int r = 2 + (maxR - 2) * step->volume / LL_VAL_MAX;

            
            // draw note info
            canvas->drawTextAligned(step->note.toStr(), x + cell / 2, y + cell / 2,
                lilka::ALIGN_CENTER, lilka::ALIGN_CENTER);
        } else {
            canvas->drawCircle(x + cell / 2, y + cell / 2, 2, fg);

        }
        if (s == cursorStep) {

            canvas->drawRect(x + 1, y + 1, cell - 2, cell - 2, fg);
        }
    }
    engine.unlock();

    // Side panel: step info for the cursor
    canvas->setFont(FONT_6x12);
    char str[48];
    int32_t infoX = gx + gridW + 6;
    if (infoX + 60 > w) {
        infoX = 2; // narrow screens: overlay top-left
    }
    noteinfo_t n = cursorStepCopy.note;
    snprintf(
        str,
        sizeof(str),
        "%s%d",
        noteNames[n.index % 12],
        n.octave
    );
    canvas->drawTextAligned(str, infoX, gy + 10, lilka::ALIGN_START, lilka::ALIGN_CENTER);
    snprintf(str, sizeof(str), "V%02d", cursorStepCopy.volume);
    canvas->drawTextAligned(str, infoX, gy + 24, lilka::ALIGN_START, lilka::ALIGN_CENTER);
    snprintf(str, sizeof(str), "A%02d", cursorStepCopy.attack);
    canvas->drawTextAligned(str, infoX, gy + 38, lilka::ALIGN_START, lilka::ALIGN_CENTER);
    snprintf(str, sizeof(str), "D%02d", cursorStepCopy.decay);
    canvas->drawTextAligned(str, infoX, gy + 52, lilka::ALIGN_START, lilka::ALIGN_CENTER);
    snprintf(
        str, sizeof(str), "%c%02X", effect_signs[cursorStepCopy.fx.type], cursorStepCopy.fx.param
    );
    canvas->drawTextAligned(str, infoX, gy + 66, lilka::ALIGN_START, lilka::ALIGN_CENTER);

    // Footer
    canvas->setFont(FONT_8x13);
    snprintf(
        str,
        sizeof(str),
        "CH%d P%d %s %d BPM [%s]",
        channelIndex + 1,
        patternIndex[channelIndex] + 1,
        waveNames[wave],
        bpm,
        laneNames[paramLane]
    );
    canvas->drawTextAligned(str, w / 2, h - footerH + 12, lilka::ALIGN_CENTER, lilka::ALIGN_CENTER);
    drawFooter("A:step A+dpad:edit B+dpad:ch/pat C:lane D:play");
}

void LilLoopsApp::drawSong() {
    const int32_t w = canvas->width();
    const int32_t h = canvas->height();
    char str[32];

    canvas->drawTextAligned("SONG", w / 2, 12, lilka::ALIGN_CENTER, lilka::ALIGN_CENTER);

    engine.lock();
    uint8_t songLength = engine.project.songLength;
    uint8_t playRow = engine.getPlayRow();
    bool songPlaying = engine.getMode() == LL_MODE_SONG;

    const int32_t rowH = 16;
    const int32_t colW = 40;
    const int32_t tableW = colW * (LL_CHANNEL_COUNT + 1);
    const int32_t tx = (w - tableW) / 2;
    const int32_t ty = 28;

    canvas->setFont(FONT_8x13_MONO);
    for (int c = 0; c < LL_CHANNEL_COUNT; c++) {
        snprintf(str, sizeof(str), "CH%d", c + 1);
        canvas->drawTextAligned(
            str, tx + colW * (c + 1) + colW / 2, ty, lilka::ALIGN_CENTER, lilka::ALIGN_CENTER
        );
    }
    int visibleRows = (h - ty - 30) / rowH;
    int firstRow = 0;
    if (songCursorRow >= visibleRows) {
        firstRow = songCursorRow - visibleRows + 1;
    }
    for (int r = firstRow; r < songLength && r < firstRow + visibleRows; r++) {
        int y = ty + rowH * (r - firstRow + 1);
        snprintf(str, sizeof(str), "%02d", r + 1);
        canvas->drawTextAligned(str, tx + colW / 2, y, lilka::ALIGN_CENTER, lilka::ALIGN_CENTER);
        if (songPlaying && r == playRow) {
            canvas->fillCircle(tx + 6, y, 3, lilka::colors::Black);
        }
        for (int c = 0; c < LL_CHANNEL_COUNT; c++) {
            int x = tx + colW * (c + 1);
            snprintf(str, sizeof(str), "%d", engine.project.song[r][c] + 1);
            if (r == songCursorRow && c == songCursorCol) {
                canvas->fillRect(x + 4, y - rowH / 2 + 1, colW - 8, rowH - 2, lilka::colors::Black);
                canvas->setTextColor(lilka::colors::White, lilka::colors::White);
                canvas->drawTextAligned(str, x + colW / 2, y, lilka::ALIGN_CENTER, lilka::ALIGN_CENTER);
                canvas->setTextColor(lilka::colors::Black, lilka::colors::Black);
            } else {
                canvas->drawTextAligned(str, x + colW / 2, y, lilka::ALIGN_CENTER, lilka::ALIGN_CENTER);
            }
        }
    }
    engine.unlock();

    canvas->setFont(FONT_8x13);
    snprintf(str, sizeof(str), "LEN %02d", songLength);
    canvas->drawTextAligned(str, w / 2, h - 28, lilka::ALIGN_CENTER, lilka::ALIGN_CENTER);
    drawFooter("A+ud:pattern A+lr:length D:play song");
}

void LilLoopsApp::drawSettings() {
    const int32_t w = canvas->width();
    const int32_t h = canvas->height();
    char str[48];

    canvas->drawTextAligned("SETTINGS", w / 2, 12, lilka::ALIGN_CENTER, lilka::ALIGN_CENTER);

    engine.lock();
    const int32_t rowH = 18;
    const int32_t ty = 34;
    constexpr uint8_t SETTINGS_ROWS = 2 + LL_CHANNEL_COUNT * 2;
    for (int r = 0; r < SETTINGS_ROWS; r++) {
        if (r == 0) {
            snprintf(str, sizeof(str), "BPM        %3d", engine.project.bpm);
        } else if (r == 1) {
            snprintf(str, sizeof(str), "MASTER VOL %3.0f%%", engine.masterVolume * 100);
        } else if (r < 2 + LL_CHANNEL_COUNT) {
            int c = r - 2;
            snprintf(str, sizeof(str), "CH%d WAVE   %s", c + 1, waveNames[engine.project.channels[c].waveform]);
        } else {
            int c = r - 2 - LL_CHANNEL_COUNT;
            snprintf(str, sizeof(str), "CH%d VOL    %2d", c + 1, engine.project.channels[c].volume);
        }
        int y = ty + rowH * r;
        if (r == settingsCursor) {
            canvas->fillRect(w / 2 - 90, y - rowH / 2 + 1, 180, rowH - 2, lilka::colors::Black);
            canvas->setTextColor(lilka::colors::White, lilka::colors::White);
            canvas->drawTextAligned(str, w / 2, y, lilka::ALIGN_CENTER, lilka::ALIGN_CENTER);
            canvas->setTextColor(lilka::colors::Black, lilka::colors::Black);
        } else {
            canvas->drawTextAligned(str, w / 2, y, lilka::ALIGN_CENTER, lilka::ALIGN_CENTER);
        }
    }
    engine.unlock();

    drawVisualizer(ty + rowH * SETTINGS_ROWS + 4, h - (ty + rowH * SETTINGS_ROWS) - 30);
    drawFooter("ud:select lr:change (A+lr:coarse BPM)");
}

void LilLoopsApp::drawVisualizer(int32_t top, int32_t height) {
    if (height < 12) {
        return;
    }
    const int32_t w = canvas->width();
    int mid = top + height / 2;
    int prevX = 0;
    int prevY = mid;
    for (int x = 0; x < w; x++) {
        int idx = x * LL_BUFFER_SIZE / w;
        int y = mid - engine.visBuffer[idx] * (height / 2) / 32768;
        canvas->drawLine(prevX, prevY, x, y, lilka::colors::Black);
        prevX = x;
        prevY = y;
    }
}

void LilLoopsApp::drawFooter(const char* hint) {
    canvas->setFont(FONT_5x8);
    canvas->drawTextAligned(
        hint, canvas->width() / 2, canvas->height() - 8, lilka::ALIGN_CENTER, lilka::ALIGN_CENTER
    );
    canvas->setFont(FONT_8x13);
}

// ============================================================ MENU & FILE IO

void LilLoopsApp::mainMenu() {
    lilka::Menu menu("LilLoop");
    menu.addItem("Save");
    menu.addItem("Load");
    menu.addItem("New project");
    menu.addItem("Back");
    menu.addItem("Exit");
    while (!menu.isFinished()) {
        menu.update();
        menu.draw(canvas);
        queueDraw();
    }
    switch (menu.getCursor()) {
        case 0: {
            String path = filePicker(true);
            if (path.length()) {
                if (saveProject(path)) {
                    alert("LilLoop", "Saved");
                }
            }
            break;
        }
        case 1: {
            String path = filePicker(false);
            if (path.length()) {
                loadProject(path);
            }
            break;
        }
        case 2:
            if (confirm("New project", "Erase everything?")) {
                engine.stop();
                engine.resetProject();
            }
            break;
        case 3:
            break;
        case 4:
            exitRequested = true;
            break;
    }
}

String LilLoopsApp::filePicker(bool isSave) {
    if (!SD.exists(LILLOOP_DIR)) {
        SD.mkdir(LILLOOP_DIR);
    }
    size_t fileCount = lilka::fileutils.getEntryCount(&SD, LILLOOP_DIR);
    std::vector<lilka::Entry> entries(fileCount);
    std::vector<String> filenames;
    if (fileCount) {
        lilka::fileutils.listDir(&SD, LILLOOP_DIR, entries.data());
    }

    lilka::Menu menu(isSave ? "Save project" : "Open project");
    if (isSave) {
        menu.addItem("New file...");
    }
    for (size_t i = 0; i < fileCount; i++) {
        if (entries[i].type == lilka::EntryType::ENT_DIRECTORY) {
            continue;
        }
        if (!entries[i].name.endsWith(LILLOOP_EXT)) {
            continue;
        }
        menu.addItem(entries[i].name);
        filenames.push_back(entries[i].name);
    }
    menu.addItem(K_S_MENU_BACK);

    while (!menu.isFinished()) {
        menu.update();
        menu.draw(canvas);
        queueDraw();
    }

    int16_t selectedItem = menu.getCursor();
    if (selectedItem == menu.getItemCount() - 1) {
        return "";
    }
    if (isSave) {
        if (selectedItem == 0) {
            String filename = input("File name");
            filename.trim();
            if (filename.length() == 0) {
                return "";
            }
            String lower = filename;
            lower.toLowerCase();
            if (!lower.endsWith(LILLOOP_EXT)) {
                filename += LILLOOP_EXT;
            }
            return String(LILLOOP_DIR) + "/" + filename;
        }
        return String(LILLOOP_DIR) + "/" + filenames[selectedItem - 1];
    }
    return String(LILLOOP_DIR) + "/" + filenames[selectedItem];
}

bool LilLoopsApp::loadProject(String path) {
    File file = SD.open(path, FILE_READ);
    if (!file) {
        alert(K_S_ERROR, StringFormat(K_S_CANT_OPEN_FILE_FMT, path.c_str()));
        return false;
    }
    Defer closeFile([&file]() { file.close(); });
    if (file.size() != sizeof(ll_project_t)) {
        alert(K_S_ERROR, "Bad file size");
        return false;
    }
    ll_project_t temp;
    file.read(reinterpret_cast<uint8_t*>(&temp), sizeof(temp));
    if (memcmp(temp.magic, "LLP1", 4) != 0) {
        alert(K_S_ERROR, "Not a LilLoop project");
        return false;
    }
    engine.stop();
    engine.lock();
    memcpy(&engine.project, &temp, sizeof(temp));
    engine.unlock();
    return true;
}

bool LilLoopsApp::saveProject(String path) {
    if (SD.exists(path)) {
        if (!SD.remove(path)) {
            alert(K_S_ERROR, StringFormat(K_S_CANT_REMOVE_FILE_FMT, path.c_str()));
            return false;
        }
    }
    File file = SD.open(path, FILE_WRITE);
    if (!file) {
        alert(K_S_ERROR, StringFormat(K_S_CANT_OPEN_FILE_FMT, path.c_str()));
        return false;
    }
    Defer closeFile([&file]() { file.close(); });
    engine.lock();
    file.write(reinterpret_cast<const uint8_t*>(&engine.project), sizeof(ll_project_t));
    engine.unlock();
    return true;
}
