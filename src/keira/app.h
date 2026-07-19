#pragma once
// Libraries:
#include <lilka.h> // need to fix it in apps
#include <lilka/display.h>

// TODO: to be moved to statusbar
#define KEIRA_STATUSBAR_HEIGHT 32
#include "keira/thread.h"
#include "keira/bits/app.h"

// Uncomment this line to get debug information
// #define KEIRA_APP_DEBUG

#define APP_CAST(X)  reinterpret_cast<App>(X)
#define APP_PCAST(X) reinterpret_cast<App*>(X)

//============================================================================
// App Flags
//============================================================================
typedef enum : AppFlags_t {
    // App not fully initialized yet
    // This flag not to be used by any app
    APP_FLAG_NONE = 0,

    // Default canvas dimensions
    APP_FLAG_DEFAULT = 1 << 0,
    // Full screen canvas dimensions
    APP_FLAG_FULLSCREEN = 1 << 1,
    // StatusBar canvas dimensions
    APP_FLAG_STATUSBAR = 1 << 2,

    // Flags controlling app drawing
    APP_FLAG_INTERLACED = 1 << 3,
} AppFlags;
//////////////////////////////////////////////////////////////////////////////

class App : public KeiraThread {
    friend class AppManager;

public:
    //========================================================================
    //  App Constructors/Destructors
    //========================================================================
    App(const char* name);
    virtual ~App();
    //========================================================================
    lilka::Canvas* canvas = NULL;
    // Swap canvas and backCanvas, automaticaly changes redraw status
    void queueDraw();

protected:
    //========================================================================
    //  App Flags
    //========================================================================
    void setFlags(AppFlags_t flags);
    AppFlags_t getFlags();
    //========================================================================
    //  App UI Dialogs:
    //========================================================================
    // Simple lilka::Alert
    void alert(const String& title, const String& description);
    // Special lilka::Alert to be used in confirm operation cases
    // Returns false if confirm failed
    bool confirm(const String& title, const String& description);
    // Special lilka::Alert to perform errno check
    // Restores errno to default value
    // Returns false if errno set
    bool errnocheck();
    // Simple lilka::InputDialog
    String input(const String& title, const String& value = "", bool masked = false);

    /// Enable persistent-canvas mode: after queueDraw() swaps the two
    /// buffers, copy the just-displayed frame back into the writable
    /// canvas so drawing accumulates instead of alternating between
    /// two independent histories. ~15KB memcpy per swap, negligible on
    /// this hardware.
    void setPersistentCanvas(bool enabled) {
        persistentCanvas = enabled;
    }

    /// Cap this app's update loop to `fps` frames per second: queueDraw()
    /// blocks until the next frame deadline (absolute-time scheduling, no
    /// drift). 0 = uncapped (default, legacy behavior). Mirrors Playdate's
    /// playdate.display.setRefreshRate().
    void setFrameRate(uint32_t fps) {
        frameRateFps = fps;
        frameRateTick = 0; // re-anchor the schedule on next queueDraw
    }
    uint32_t getFrameRate() const {
        return frameRateFps;
    }

    //////////////////////////////////////////////////////////////////////////
    //========================================================================
    //  App Canvas management
    //========================================================================
    //  Retrieves current redraw status. true indicates redraw needed
    bool getRedraw();
    //  Set redraw status
    void setRedraw(bool redraw);
    // Initializes canvas, recreates canvas on flag changes
    void initCanvas();
    // Clear existing canvases memory
    void deinitCanvas();
    //////////////////////////////////////////////////////////////////////////
    lilka::Canvas* backCanvas = NULL;
    // When true, queueDraw() also copies backCanvas back into canvas
    // after swap so both buffers hold the same content. This preserves
    // pixel history across frames - useful for games that draw
    // incrementally (Playdate-style) or for exploratory pixel art.
    // Default: false (cheap pointer swap; each frame is drawn from scratch,
    // which is Keira's traditional model).
    bool persistentCanvas = false;
    // Frame-rate cap (0 = uncapped) and the absolute-tick schedule anchor.
    uint32_t frameRateFps = 0;
    TickType_t frameRateTick = 0;
    uint32_t frame = 0;
    uint32_t skippedFrames = 0; // Counted only in debug mode
    // TODO: lastFrame, FPS meter
private:
    SemaphoreHandle_t canvasMutex = xSemaphoreCreateMutex();
    bool redraw = false;
    AppFlags_t flags = AppFlags::APP_FLAG_NONE;
};
