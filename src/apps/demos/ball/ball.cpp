#include "ball.h"

BallApp::BallApp() : App("Ball") {
}

void BallApp::run() {
    // Persistent-canvas mode: the ball's trail accumulates instead of
    // being erased or alternating between two buffers each frame.
    setPersistentCanvas(true);
    // Tracked dirty mode: the compositor's drawCanvas call marks the
    // whole app-canvas rectangle dirty each frame; that becomes the
    // partial push. Ball code doesn't need to markDirty itself.
    lilka::display.setDirtyMode(lilka::DirtyMode::Tracked);

    float x = (float)canvas->width() / 2;
    float y = (float)canvas->height() / 4;
    float xVelo = 320;
    float yVelo = 0;
    float x2 = (float)canvas->width() / 3;
    float y2 = (float)canvas->height() / 2;
    float xVelo2 = 320;
    float yVelo2 = 100;
    float gravity = 1000.0;
    int16_t radius = 16;
    uint64_t prevRenderTime = millis();

    while (1) {
        uint64_t now = millis();
        uint64_t frameTime = now - prevRenderTime;
        prevRenderTime = now;

        float delta = frameTime / 1000.0f;

        yVelo += gravity * delta;
        x += xVelo * delta;
        y += yVelo * delta;

        yVelo2 += gravity * delta;
        x2 += xVelo2 * delta;
        y2 += yVelo2 * delta;

        if (x < radius || x > canvas->width() - radius) {
            xVelo *= -0.95;
            x = x < radius ? radius : canvas->width() - radius;
        }
        if (y < radius || y > canvas->height() - radius) {
            yVelo *= -0.95;
            xVelo *= 0.98;
            y = y < radius ? radius : canvas->height() - radius;
        }

        if (x2 < radius || x2 > canvas->width() - radius) {
            xVelo2 *= -0.95;
            x2 = x2 < radius ? radius : canvas->width() - radius;
        }
        if (y2 < radius || y2 > canvas->height() - radius) {
            yVelo2 *= -0.95;
            xVelo2 *= 0.98;
            y2 = y2 < radius ? radius : canvas->height() - radius;
        }

        // test collisions
        float dx = x2 - x;
        float dy = y2 - y;
        float distSq = dx * dx + dy * dy;
        float minDist = radius * 2.0f;

        if (distSq < minDist * minDist) {
            float dist = sqrt(distSq);
            if (dist == 0.0f) dist = 0.001f;

            // Collision normal
            float nx = dx / dist;
            float ny = dy / dist;

            // Relative velocity
            float rvx = xVelo2 - xVelo;
            float rvy = yVelo2 - yVelo;

            // Speed toward each other
            float velAlongNormal = rvx * nx + rvy * ny;

            // Ignore if already separating
            if (velAlongNormal < 0) {
                float restitution = 0.95f; // 1.0 = perfectly elastic
                float impulse = -(1 + restitution) * velAlongNormal / 2.0f;

                xVelo  -= impulse * nx;
                yVelo  -= impulse * ny;
                xVelo2 += impulse * nx;
                yVelo2 += impulse * ny;
            }

            // Separate overlapping balls
            float overlap = (minDist - dist) * 0.5f;
            x  -= nx * overlap;
            y  -= ny * overlap;
            x2 += nx * overlap;
            y2 += ny * overlap;
        }

        lilka::State state = lilka::controller.getState();
        if (state.a.justPressed) {
            lilka::display.setDirtyMode(lilka::DirtyMode::Full);
            setPersistentCanvas(false);
            return;
        } else if (state.b.justPressed) {
            // Clear the trail on demand.
            canvas->fillScreen(lilka::colors::Black);
        } else if (state.up.justPressed) {
            yVelo = -500;
            yVelo2 = -500;
        } else if (state.down.justPressed) {
            yVelo = 500;
            yVelo2 = 500;
        } else if (state.left.justPressed) {
            xVelo = -500;
            xVelo2 = -500;
        } else if (state.right.justPressed) {
            xVelo = 500;
            xVelo2 = 500;
        }

        // No fillScreen: rely on persistent canvas to preserve the trail.
        canvas->fillCircle(x, y, radius, lilka::colors::White);
        canvas->fillCircle(x, y, radius-2, lilka::colors::Black);
        canvas->fillCircle(x2, y2, radius, lilka::colors::White);
        canvas->fillCircle(x2, y2, radius-2, lilka::colors::Black);

        

        // prevRenderTime = millis();
        canvas->setCursor(16, 32);
        canvas->println("FPS: " + String(1000.0f / std::max<uint64_t>(1, frameTime)));
        // prevRenderTime = millis();
        queueDraw();
    }
}