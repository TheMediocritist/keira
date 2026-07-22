#include "statusbar.h"
#include "keira/ksystem.h"
// Icons:
#include "apps/icons/battery.h"
#include "apps/icons/battery_danger.h"
#include "apps/icons/battery_absent.h"
#include "apps/icons/wifi_disabled.h"
#include "apps/icons/wifi_offline.h"
#include "apps/icons/wifi_connecting.h"
#include "apps/icons/wifi_0.h"
#include "apps/icons/wifi_1.h"
#include "apps/icons/wifi_2.h"
#include "apps/icons/wifi_3.h"
#include "apps/icons/mem.h"
#include "apps/icons/cpumon.h"
#include "keira/servicemanager.h"
// Services:
#include "services/clock/clock.h"
#include "services/network/network.h"
// Libraries:
#include <Preferences.h>

StatusBarApp::StatusBarApp() : App("StatusBar") {
    setFlags(AppFlags::APP_FLAG_STATUSBAR);
    loadSettings();
    initSystemWidgets();
}

void StatusBarApp::initSystemWidgets() {
    systemWidgets.clear();
    if (clockMode > 0) {
        systemWidgets.push_back({[this](lilka::Canvas* canvas) { return drawClock(canvas); }, lilka::ALIGN_START, 100});
    }
    if (cpumonMode > 0) {
        systemWidgets.push_back({[this](lilka::Canvas* canvas) { return drawCpumon(canvas); }, lilka::ALIGN_END, 24});
    }
    if (memMode > 0) {
        systemWidgets.push_back({[this](lilka::Canvas* canvas) { return drawMem(canvas); }, lilka::ALIGN_END, 24});
    }
    if (networkMode > 0) {
        systemWidgets.push_back({[this](lilka::Canvas* canvas) { return drawNetwork(canvas); }, lilka::ALIGN_END, 24});
    }
    if (batteryMode > 0) {
        systemWidgets.push_back({[this](lilka::Canvas* canvas) { return drawBattery(canvas); }, lilka::ALIGN_END, 64});
    }
}

uint8_t StatusBarApp::addWidget(std::function<int(lilka::Canvas*)> drawFn, uint8_t alignment, uint8_t maxWidth) {
    appWidgets.push_back({drawFn, alignment, maxWidth, ++appWidgetId});
    return appWidgetId;
}

bool StatusBarApp::removeWidget(uint8_t id) {
    auto it = std::remove_if(appWidgets.begin(), appWidgets.end(), [id](const StatusBarWidget& widget) {
        return widget.id == id;
    });
    if (it != appWidgets.end()) {
        appWidgets.erase(it, appWidgets.end());
        return true;
    }
    return false;
}

const uint16_t leftMargin = 24;
const uint16_t rightMargin = 24;
const uint16_t* wifiIcons[] = {wifi_0_img, wifi_1_img, wifi_2_img, wifi_3_img};

void StatusBarApp::run() {
    while (1) {
        canvas->fillScreen(lilka::colors::White);
        int availableWidth = canvas->width() - leftMargin - rightMargin;
        int xOffsetStart = leftMargin;
        int xOffsetEnd = canvas->width() - rightMargin;

        // lines
        canvas->fillRect(8, 9, canvas->width() - 16, 2, lilka::colors::Black);
        canvas->fillRect(8, 13, canvas->width() - 16, 2, lilka::colors::Black);
        canvas->fillRect(8, 17, canvas->width() - 16, 2, lilka::colors::Black);
        canvas->fillRect(8, 21, canvas->width() - 16, 2, lilka::colors::Black);
        canvas->drawFastHLine(0, 33, canvas->width(), lilka::colors::Black);

        // shadow line
        canvas->drawFastHLine(0, 31, canvas->width(), lilka::colors::Black);
        for (int i = 0; i < 200; ++i) {
            canvas->drawPixel(i * 2, 32, lilka::colors::Black);
        }

        // OS Version - centred
        String osTitle = "FrankyOS v0.1b";
        uint16_t osWidth = lilka::getTextWidth(FONT_5x8, osTitle.c_str());
        canvas->fillRect(200 - osWidth - 4, 0, osWidth * 2 + 8, 31, lilka::colors::White);
        canvas->setCursor(200 - osWidth, 22);
        canvas->setFont(FONT_5x8);
        canvas->setTextSize(2);
        canvas->setTextColor(lilka::colors::Black, lilka::colors::White);
        canvas->print(osTitle);

        // widgets
        drawLeftWidgets(systemWidgets, xOffsetStart, availableWidth);
        drawRightWidgets(systemWidgets, xOffsetEnd, availableWidth);
        drawLeftWidgets(appWidgets, xOffsetStart, availableWidth);
        drawRightWidgets(appWidgets, xOffsetEnd, availableWidth);

        // Draw everything
        queueDraw();
        vTaskDelay(200 / portTICK_PERIOD_MS); // Was 1000 - one refresh per second - reduced to test
    }
}

void StatusBarApp::drawLeftWidgets(const std::vector<StatusBarWidget>& widgets, int& xOffset, int& availableWidth) {
    for (int i = 0; i < widgets.size(); i++) {
        auto widget = widgets[i];
        if (widget.alignment == lilka::ALIGN_START) {
            auto widgetWidth = drawWidget(&widget, xOffset, availableWidth);
            if (widgetWidth < 0) {
                break;
            }
            xOffset += widgetWidth;
            availableWidth -= widgetWidth;
        }
    }
}

void StatusBarApp::drawRightWidgets(const std::vector<StatusBarWidget>& widgets, int& xOffset, int& availableWidth) {
    // малюємо системні віджети праворуч
    for (int i = widgets.size() - 1; i >= 0; i--) {
        auto widget = widgets[i];
        if (widget.alignment == lilka::ALIGN_END) {
            // xOffset -= widget.maxWidth;
            // auto widgetWidth = drawWidget(&widget, xOffset, availableWidth);
            // if (widgetWidth < 0) {
            //     break;
            // }
            // xOffset += widget.maxWidth - widgetWidth;
            // availableWidth -= widgetWidth;
            xOffset -= widget.maxWidth;
            auto widgetWidth = drawWidget(&widget, xOffset, availableWidth);
            if (widgetWidth < 0) {
                break;
            }
            xOffset += widget.maxWidth - widgetWidth;
            availableWidth -= widgetWidth;
        }
    }
}

int StatusBarApp::drawWidget(StatusBarWidget* widget, int x, int availableWidth) {
    // створюємо тимчасовий canvas та малюємо віджет
    lilka::Canvas widgetCanvas(widget->maxWidth, 24);
    widgetCanvas.fillScreen(lilka::colors::White);
    widgetCanvas.setTextColor(lilka::colors::Black, lilka::colors::White);
    // widgetCanvas.setFont(FONT_9x15);
    widgetCanvas.setFont(FONT_5x8);
    auto widgetWidth = widget->drawFn(&widgetCanvas);

    if (widgetWidth <= 0) {
        return 0;
    }

    if (widgetWidth > widget->maxWidth) {
        widgetWidth = widget->maxWidth;
    }

    if (widgetWidth > availableWidth) {
        return -1;
    }

    if (widget->alignment == lilka::ALIGN_END) {
        x += widget->maxWidth - widgetWidth;
    }
    canvas->blitMono(&widgetCanvas, x, 0, widgetWidth, 24);
    return widgetWidth;
}

int StatusBarApp::drawClock(lilka::Canvas* canvas) {
    ClockService* clockService = static_cast<ClockService*>(ksystem.services["clock"]);
    struct tm timeinfo = clockService->getTime();
    char strftime_buf[16];
    auto clockFormat = "%H:%M";
    if (clockMode == 1) {
        clockFormat = "%H:%M:%S";
    } else if (clockMode == 3 && timeinfo.tm_sec % 2 == 0) {
        clockFormat = "%H %M";
    }
    strftime(strftime_buf, sizeof(strftime_buf), clockFormat, &timeinfo);
    canvas->setCursor(0, 22);
    canvas->setTextSize(2);
    canvas->print(strftime_buf);
    return canvas->getCursorX();
}

int StatusBarApp::drawMem(lilka::Canvas* canvas) {
    auto colorRAM = lilka::colors::Black;
    auto colorPSRAM = lilka::colors::Black;

    auto freeRAM = ESP.getFreeHeap();
    auto freePSRAM = ESP.getFreePsram();
    auto totalRAM = ESP.getHeapSize();
    auto totalPSRAM = ESP.getPsramSize();

    if (memMode == 1) {
        // auto totalRAM = ESP.getHeapSize();
        // auto totalPSRAM = ESP.getPsramSize();

        int16_t padding = 2;
        int16_t barWidth = 24 - padding * 2;
        int16_t barHeight = 9;
        int16_t barWidthRAM = barWidth * (totalRAM - freeRAM) / totalRAM;
        barWidthRAM = (barWidthRAM > 1) ? barWidthRAM : 1;
        int16_t barWidthPSRAM = barWidth * (totalPSRAM - freePSRAM) / totalPSRAM;
        barWidthPSRAM = (barWidthPSRAM > 1) ? barWidthPSRAM : 1;
        canvas->fillRect(padding, padding + 1, barWidthRAM, barHeight, colorRAM);
        canvas->fillRect(padding, padding * 2 + barHeight + 1, barWidthPSRAM, barHeight, colorPSRAM);
        canvas->draw16bitRGBBitmapWithTranColor(0, 9, mem_img, lilka::colors::Black, 24, 24);
        return 24;
    } else {
        
        int16_t padding = 2;
        int16_t barWidth = 24 - padding * 2;
        int16_t barHeight = 6;
        int16_t barWidthRAM = barWidth * (totalRAM - freeRAM) / totalRAM;
        barWidthRAM = (barWidthRAM > 1) ? barWidthRAM : 1;
        int16_t barWidthPSRAM = barWidth * (totalPSRAM - freePSRAM) / totalPSRAM;
        barWidthPSRAM = (barWidthPSRAM > 1) ? barWidthPSRAM : 1;
        canvas->fillRect(padding, 9, barWidthRAM, barHeight, colorRAM);
        canvas->fillRect(padding, 17, barWidthPSRAM, barHeight, colorPSRAM);
        canvas->draw16bitRGBBitmapWithTranColor(0, 9, mem_img, lilka::colors::Black, 24, 24);

        canvas->setFont(FONT_5x8);
        canvas->setTextSize(1);
        canvas->setCursor(24, 15);
        char ram_str[15];
        char ramtot_str[15];
        formatSize(freeRAM, ram_str, sizeof(ram_str));
        formatSize(totalRAM, ramtot_str, sizeof(ram_str));
        canvas->setTextColor(colorRAM, lilka::colors::Black);
        canvas->print(ram_str);
        // canvas->print(":");
        // canvas->print(ramtot_str);

        canvas->setCursor(24, 23);
        char psram_str[15];
        char pstot_str[15];
        formatSize(freePSRAM, psram_str, sizeof(psram_str));
        formatSize(totalPSRAM, pstot_str, sizeof(psram_str));
        canvas->setTextColor(colorPSRAM, lilka::colors::Black);
        canvas->print(psram_str);
        // canvas->print(":");
        // canvas->print(pstot_str);

        return canvas->getCursorX();
    }
}

int StatusBarApp::drawCpumon(lilka::Canvas* canvas) {
    auto colorCPU1 = lilka::colors::Black;
    auto colorCPU2 = lilka::colors::Black;

    auto cpu1 = lilka::cpumon.getLoad(0);
    auto cpu2 = lilka::cpumon.getLoad(1);

    if (cpumonMode == 1) {
        // draw CPU percentage icon with dynamic bars
        int16_t padding = 4;
        int16_t barWidth = 24 - padding * 2;
        int16_t barHeight = 6;
        int16_t barWidthCPU1 = barWidth * cpu1 / 100;
        int16_t barWidthCPU2 = barWidth * cpu2 / 100;
        canvas->fillRect(padding, 9, barWidthCPU1, barHeight, colorCPU1);
        canvas->fillRect(padding, 17, barWidthCPU2, barHeight, colorCPU2);
        canvas->draw16bitRGBBitmapWithTranColor(0, 0, cpumon_img, lilka::colors::Black, 24, 24);
        return 24;
    } else if (cpumonMode == 2) {
        // draw text only
        canvas->setFont(FONT_5x8);
        canvas->setTextSize(1);
        canvas->setCursor(1, 15);
        char cpu1_str[15];
        snprintf(cpu1_str, sizeof(cpu1_str), "%3d%%", cpu1);
        canvas->setTextColor(colorCPU1, lilka::colors::White);
        canvas->print("C0:");
        canvas->print(cpu1_str);

        canvas->setCursor(1, 23);
        char cpu2_str[15];
        snprintf(cpu2_str, sizeof(cpu2_str), "%3d%%", cpu2);
        canvas->setTextColor(colorCPU2, lilka::colors::White);
        canvas->print("C1:");
        canvas->print(cpu2_str);

        return canvas->getCursorX();
    } else {
        // draw CPU percentage icon with dynamic bars and text
        int16_t padding = 4;
        int16_t barWidth = 24 - padding * 2;
        int16_t barHeight = 7;
        int16_t barWidthCPU1 = barWidth * cpu1 / 100;
        int16_t barWidthCPU2 = barWidth * cpu2 / 100;
        canvas->fillRect(padding, padding, barWidthCPU1, barHeight, colorCPU1);
        canvas->fillRect(padding, padding + barHeight + 2, barWidthCPU2, barHeight, colorCPU2);
        canvas->draw16bitRGBBitmapWithTranColor(0, 0, cpumon_img, lilka::colors::White, 24, 24);


        // add text beside the icon
        canvas->setFont(FONT_5x8);
        canvas->setTextSize(1);

        canvas->setCursor(24, 15);
        char cpu1_str[15];
        snprintf(cpu1_str, sizeof(cpu1_str), "%3d%%", cpu1);
        canvas->setTextColor(colorCPU1, lilka::colors::White);
        canvas->print("C:");
        canvas->print(cpu1_str);

        canvas->setCursor(24, 23);
        char cpu2_str[15];
        snprintf(cpu2_str, sizeof(cpu2_str), "%3d%%", cpu2);
        canvas->setTextColor(colorCPU2, lilka::colors::White);
        canvas->print("C1:");
        canvas->print(cpu2_str);

        return canvas->getCursorX();
    }
}

int StatusBarApp::drawNetwork(lilka::Canvas* canvas) {
    NetworkService* networkService = static_cast<NetworkService*>(ksystem.services["network"]);

    const uint16_t* stateIcons[] = {
        wifi_disabled_img, // NETWORK_STATE_DISABLED = 0
        wifi_offline_img, // NETWORK_STATE_OFFLINE  = 1
        wifi_connecting_img
    };

    // Check if network service is runing
    if (networkService == NULL) {
        canvas->draw16bitRGBBitmapWithTranColor(0, 4, stateIcons[NETWORK_STATE_DISABLED], lilka::colors::White, 24, 24);
        return 24;
    }

    // Determine current network state
    auto netState = networkService->getnetworkState();

    // Draw network state icon(Not online)
    if (netState != NETWORK_STATE_ONLINE) {
        canvas->draw16bitRGBBitmapWithTranColor(0, 4, stateIcons[netState], lilka::colors::White, 24, 24);
        return 24;
    }

    // Draw signal strength
    canvas->draw16bitRGBBitmapWithTranColor(0, 4, wifiIcons[networkService->getsignalStrength()], lilka::colors::White, 24, 24);

    return 24;
}

int StatusBarApp::drawBattery(lilka::Canvas* canvas) {
    auto level = lilka::battery.readLevel();
    auto xOffset = 0;
    const uint16_t* icon = nullptr;
    canvas->setTextSize(2);
    if (batteryMode == 1 || batteryMode == 2) {
        if (level == -1) {
            icon = battery_absent_img;
        } else if (level <= 10) {
            icon = battery_danger_img;
        } else {
            icon = battery_img;
        }
    }

    if (icon) {
        // canvas->fillRect(0, 4, 30, 24, lilka::colors::White);
        canvas->draw16bitRGBBitmapWithTranColor(0, 4, icon, lilka::colors::White, 24, 24);
        // fill battery level
        if (level > -1) {
            // clang-format off
            auto fullWidth = 16;
            constexpr int steps = 8;
            auto filledSteps = std::max(1, std::min(steps, level * steps / 100));
            auto filledWidth = filledSteps * (fullWidth / steps);
            canvas->fillRect(3, 12, filledWidth, 8, lilka::colors::Black);
            // clang-format on
        }
        xOffset += 30;
    }

    if (batteryMode == 1 || batteryMode == 3) {
        canvas->setCursor(xOffset, 22);
        if (level > -1) {
            canvas->print(String(level) + "%");
        } else {
            canvas->print("N/A");
        }
        xOffset = canvas->getCursorX() + 2;
    }
    return xOffset;
}

void StatusBarApp::formatSize(uint32_t bytes, char* buf, size_t len) {
    if (bytes >= 1048576) snprintf(buf, len, "%.1fM", bytes / 1048576.0f);
    else if (bytes >= 1024) snprintf(buf, len, "%uk", bytes / 1024);
    else snprintf(buf, len, "%uB", bytes);
}

void StatusBarApp::loadSettings() {
    NVS_LOCK;
    Preferences prefs;
    prefs.begin(STATUSBAR_KEIRA_NAMESPACE, true);
    clockMode = prefs.getInt("clock", 1);
    memMode = prefs.getInt("mem", 1);
    cpumonMode = prefs.getInt("cpumon", 0);
    networkMode = prefs.getInt("network", 1);
    batteryMode = prefs.getInt("battery", 1);
    prefs.end();
    NVS_UNLOCK;
}

void StatusBarApp::setMode(const char* key, uint8_t& mode, uint8_t newMode, uint8_t maxMode) {
    mode = newMode % (maxMode + 1);
    NVS_LOCK;
    Preferences prefs;
    prefs.begin(STATUSBAR_KEIRA_NAMESPACE, false);
    prefs.putInt(key, mode);
    prefs.end();
    NVS_UNLOCK;

    initSystemWidgets();
}

uint8_t StatusBarApp::getClockMode() {
    return clockMode;
}
uint8_t StatusBarApp::getMemMode() {
    return memMode;
}
uint8_t StatusBarApp::getCpumonMode() {
    return cpumonMode;
}
uint8_t StatusBarApp::getNetworkMode() {
    return networkMode;
}
uint8_t StatusBarApp::getBatteryMode() {
    return batteryMode;
}

void StatusBarApp::setClockMode(uint8_t mode) {
    setMode("clock", clockMode, mode, 3);
}
void StatusBarApp::setMemMode(uint8_t mode) {
    setMode("mem", memMode, mode, 2);
}
void StatusBarApp::setCpumonMode(uint8_t mode) {
    setMode("mem", cpumonMode, mode, 3); 
}
void StatusBarApp::setNetworkMode(uint8_t mode) {
    setMode("network", networkMode, mode, 1);
}
void StatusBarApp::setBatteryMode(uint8_t mode) {
    setMode("battery", batteryMode, mode, 3);
}
