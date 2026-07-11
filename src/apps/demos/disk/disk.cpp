#include "disk.h"

DiskApp::DiskApp() : App("Disk") {
    setFlags(AppFlags::APP_FLAG_FULLSCREEN); 
    // lilka::display.setAutoPresent(0);
    // lilka::display.setDirtyMode(lilka::DirtyMode::Tracked);
    setPersistentCanvas(true);
    setFrameRate(20);
    lilka::display.setDirtyMode(lilka::DirtyMode::Tracked);

}

void DiskApp::run() {
    float x = random(16, canvas->width() - 16);
    float y = random(16, canvas->height() - 16);
    float prevX = x;
    float prevY = y;
    float xDir = 10;
    float yDir = 10;
    int16_t radius = 16;
    uint64_t prevRenderTime = 20;
    uint16_t frames = 0;

    while (1) {
        x += xDir;
        y += yDir;
        bool hit = false;
        if (x < radius ) {
            x = radius;
            xDir *= -1;
            hit = true;
        }
        if (x > canvas->width() - radius) {
            x = canvas->width() - radius;
            xDir *= -1;
            hit = true;
        }

        if (y < radius) {
            y = radius;
            yDir *= -1;
            hit = true;
        }
        if (y > canvas->height() - radius) {
            y = canvas->height() - radius;
            yDir *= -1;
            hit = true;
        }
        if (hit) {
            // Rotate vector a little bit randomly
            float angle = ((float)random(-15, 15)) / 180 * PI;
            float xDirNew = xDir * cos(angle) - yDir * sin(angle);
            float yDirNew = xDir * sin(angle) + yDir * cos(angle);
            xDir = xDirNew;
            yDir = yDirNew;
        }
        if (lilka::controller.getState().a.justPressed) {
            return;
        }

        // canvas->fillScreen(lilka::colors::White);
        canvas->fillCircle(prevX, prevY, radius, lilka::colors::White);  // erase old
        canvas->fillCircle(x, y, radius, lilka::colors::Black);          // draw new
        prevX = x; prevY = y;
        
        uint32_t now = millis();
        uint32_t dt = now - prevRenderTime;
        prevRenderTime = now;
        float fps = (dt > 0) ? (1000.0f / dt) : 0.0f;
        canvas->fillRect(16,16,160,32, lilka::colors::White);
        canvas->setTextColor(lilka::colors::Black);
        canvas->setCursor(16, 32);
        canvas->println("FPS: " + String(fps));
        canvas->setCursor(16, 48);
        canvas->println("Frames: " + String(frames));

        // Test rounded rects.
        canvas->drawRoundRect(100, 100, 100, 100, 10, lilka::colors::Black);
        canvas->drawRoundRect(290, 100, 100, 100, 6, lilka::colors::Black);
        
        queueDraw();
        frames +=1;
    }
}
