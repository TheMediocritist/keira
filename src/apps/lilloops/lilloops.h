#pragma once

#include "keira/app.h"
#include "engine.h"

class LilLoopsApp : public App {
public:
    LilLoopsApp();
    explicit LilLoopsApp(String path);

private:
    void run() override;

    LoopEngine engine;
    String initialPath;

    // Screens
    void drawGrid();
    void drawSong();
    void drawSettings();
    void drawFooter(const char* hint);
    void drawVisualizer(int32_t top, int32_t height);

    // File IO
    String filePicker(bool isSave);
    bool loadProject(String path);
    bool saveProject(String path);
    void mainMenu();

    // UI state
    uint8_t screen = 0; // 0 = grid, 1 = song, 2 = settings
    uint8_t channelIndex = 0;
    uint8_t patternIndex[LL_CHANNEL_COUNT] = {0, 0, 0, 0};
    uint8_t cursorStep = 0; // 0..15
    uint8_t paramLane = 0; // which parameter A+dpad edits
    uint8_t songCursorRow = 0;
    uint8_t songCursorCol = 0;
    uint8_t settingsCursor = 0;
    bool exitRequested = false;
    bool editedDuringHold = false;
};
