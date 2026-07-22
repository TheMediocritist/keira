#include <ff.h>
#include <FS.h>
#include <qrcode.h>
#include "keira/utils/mem.h"
#include "keira/keira.h"
#include "launcher.h"
#include "keira/appmanager.h"

#include "keira/servicemanager.h"
// Services:
#include "services/network/network.h"
#include "services/ftp/ftp.h"
#include "services/telnet/telnet.h"
#include "services/web/web.h"
#include "services/mdns/mdns.h"
// Demos:
#include "apps/demos/lines/lines.h"
#include "apps/demos/disk/disk.h"
#include "apps/demos/ball/ball.h"
#include "apps/demos/transform/transform.h"
#include "apps/demos/cube/cube.h"
#include "apps/demos/epilepsy/epilepsy.h"
#include "apps/demos/petpet/petpet.h"
// Tests:
#include "apps/tests/keyboard/keyboard.h"
#include "apps/tests/user_spi/user_spi.h"
#include "apps/tests/scan_i2c/scan_i2c.h"
#include "apps/tests/callbacktest/callbacktest.h"
#include "apps/tests/combo/combo.h"
// Apps
#include "apps/statusbar/statusbar.h"
#include "apps/wificonfig/wificonfig.h"
#include "apps/letris/letris.h"
#include "apps/gpiomanager/gpiomanager.h"
#include "apps/tamagotchi/tamagotchi.h"
#include "apps/lua/luarunner.h"
#include "apps/mjs/mjsrunner.h"
#include "apps/nes/nesapp.h"
#include "apps/weather/weather.h"
#include "apps/madplayer/madplayer.h"
#include "apps/lilcatalog/lilcatalog.h"
#include "apps/liltracker/liltracker.h"
#include "apps/lilloops/lilloops.h"
#include "apps/fmanager/fmanager.h"
#include "apps/pastebin/pastebinApp.h"
#include "apps/usbdrive/usbdrive.h"
#include "apps/soundsettings/sound.h"

// Icons
#include "apps/icons/demos.h"
#include "apps/icons/sdcard.h"
#include "apps/icons/memory.h"
#include "apps/icons/dev.h"
#include "apps/icons/settings.h"
#include "apps/icons/services.h"
#include "apps/icons/info.h"
#include "apps/icons/app_group.h"
#include "apps/icons/lua_live.h"
#include "apps/icons/lilloops.h"
#include "apps/icons/lilcat.h"
#include "apps/icons/letris.h"
#include "apps/icons/clock.h"
#include "apps/icons/weather.h"
#include "apps/icons/liltracker.h"
#include "apps/icons/tama.h"
#include "apps/icons/repl.h"
#include "apps/icons/espnow.h"
#include "apps/icons/cpumon.h"
#include "apps/icons/wifi_3.h"
#include "apps/icons/battery.h"
#include "apps/icons/info.h"
#include "apps/icons/bluetooth.h"

// Libs
#include <WiFi.h> // for setWiFiTxPower
#include <Preferences.h>
#include <lilka/spi.h>
#include <nvs_flash.h>

#include "keira/ksystem.h"
#include "keira/utils/string.h"

LauncherApp::LauncherApp() : App("Launcher") {
    setktStackSize(8192); // Yeah, this one is heavy as fuck
}

void LauncherApp::run() {
#ifdef KEIRA_DEBUG_APP
#    ifdef KEIRA_DEBUG_APP_PARAMS
    this->runApp<KEIRA_DEBUG_APP>(KEIRA_DEBUG_APP_PARAMS);
#    else
    this->runApp<KEIRA_DEBUG_APP>();
#    endif
#endif
    for (lilka::Button button : {lilka::Button::UP, lilka::Button::DOWN, lilka::Button::LEFT, lilka::Button::RIGHT}) {
        lilka::controller.setAutoRepeat(button, 10, 300);
    }

    item_t root_item = ITEM::SUBMENU(
        K_S_LAUNCHER_MAIN_MENU,
        {
            ITEM::SUBMENU(K_S_LAUNCHER_APPS, buildAppsMenu(), &demos_img, lilka::colors::Pink),
            ITEM::APP(
                K_S_LAUNCHER_FMANAGER,
                [this]() { this->runApp<FileManagerApp>("/"); },
                &sdcard_img,
                lilka::colors::Arylide_yellow
            ),
            ITEM::APP(
                K_S_LAUNCHER_USB_DRIVE, [this]() { this->runApp<USBDriveApp>(); }, &memory_img, lilka::colors::Mint
            ),
            ITEM::SUBMENU(K_S_LAUNCHER_DEV_MENU, buildDevMenu(), &dev_img, lilka::colors::Jasmine),
            ITEM::SUBMENU(K_S_LAUNCHER_SERVICES, buildServicesMenu(), &services_img, lilka::colors::White),
            ITEM::SUBMENU(K_S_SETTINGS, buildSettingsMenu(), &settings_img, lilka::colors::Orchid),
            ITEM::APP("Franky Chat", [this]() { this->runApp<FileManagerApp>("/"); }, &espnow_img, lilka::colors::White
            ),
        }
    );
    // Only the root/main screen is a grid - every submenu opened from here
    // defaults to LIST via item_t's own default, unless a specific
    // SUBMENU(...) call opts into GRID via its optional layout argument.
    showMenu(root_item.name, root_item.submenu, false, lilka::MenuLayout::GRID);
}

// --- Repeated item-shape extractions --------------------------------------

item_t LauncherApp::serviceToggleItem(const char* name, std::function<bool()> getEnabled, std::function<void(bool)> setEnabled) {
    return ITEM::MENU(
        name,
        [getEnabled, setEnabled]() { setEnabled(!getEnabled()); },
        nullptr,
        lilka::colors::White,
        [getEnabled](void* item) {
            lilka::MenuItem* menuItem = static_cast<lilka::MenuItem*>(item);
            menuItem->postfix = getEnabled() ? K_S_ON : K_S_OFF;
        }
    );
}

item_t LauncherApp::statusBarModeItem(
    const char* name, std::function<uint8_t()> getMode, std::function<void(uint8_t)> setMode,
    std::vector<String> labels, const menu_icon_t* icon
) {
    return ITEM::MENU(
        name,
        [getMode, setMode]() { setMode(getMode() + 1); },
        icon,
        lilka::colors::White,
        [getMode, labels](void* item) {
            lilka::MenuItem* menuItem = static_cast<lilka::MenuItem*>(item);
            uint8_t mode = getMode();
            menuItem->postfix = (mode < labels.size()) ? labels[mode] : labels.back();
        }
    );
}

// --- Item tree builders ----------------------------------------------------

ITEM_LIST LauncherApp::buildDemosMenu() {
    return {
        ITEM::APP(K_S_LAUNCHER_LINES, [this]() { this->runApp<DemoLines>(); }),
        ITEM::APP(K_S_LAUNCHER_DISK, [this]() { this->runApp<DiskApp>(); }),
        ITEM::APP(K_S_LAUNCHER_TRANSFORM, [this]() { this->runApp<TransformApp>(); }),
        ITEM::APP(K_S_LAUNCHER_BALL, [this]() { this->runApp<BallApp>(); }),
        ITEM::APP(K_S_LAUNCHER_CUBE, [this]() { this->runApp<CubeApp>(); }),
        ITEM::APP(K_S_LAUNCHER_EPILEPSY, [this]() { this->runApp<EpilepsyApp>(); }),
        ITEM::APP(K_S_LAUNCHER_PET_PET, [this]() { this->runApp<PetPetApp>(); }),
    };
}

ITEM_LIST LauncherApp::buildTestsMenu() {
    return {
        ITEM::APP(K_S_LAUNCHER_KEYBOARD, [this]() { this->runApp<KeyboardApp>(); }),
        ITEM::APP(K_S_LAUNCHER_SPI_TEST, [this]() { this->runApp<UserSPIApp>(); }),
        ITEM::APP(K_S_LAUNCHER_I2C_SCANNER, [this]() { this->runApp<ScanI2CApp>(); }),
        ITEM::APP(K_S_LAUNCHER_COMBO, [this]() { this->runApp<ComboApp>(); }),
        ITEM::APP(K_S_LAUNCHER_CALLBACK_TEST, [this]() { this->runApp<CallBackTestApp>(); }),
    };
}

ITEM_LIST LauncherApp::buildAppsMenu() {
    ITEM_LIST appsItems = {
        ITEM::SUBMENU(K_S_LAUNCHER_DEMOS, buildDemosMenu(), &app_group_img, lilka::colors::White),
        ITEM::SUBMENU(K_S_LAUNCHER_TESTS, buildTestsMenu(), &app_group_img, lilka::colors::White),
        ITEM::APP(K_S_LAUNCHER_LILLOOPS, [this]() { this->runApp<LilLoopsApp>(); }, &lilloops_img, lilka::colors::White),
        ITEM::APP(K_S_LAUNCHER_LILCATALOG, [this]() { this->runApp<LilCatalogApp>(); }, &lilcat_img, lilka::colors::White),
        ITEM::APP(K_S_LAUNCHER_LILTRACKER, [this]() { this->runApp<LilTrackerApp>(); }, &liltracker_img, lilka::colors::White),
        ITEM::APP(K_S_LAUNCHER_LETRIS, [this]() { this->runApp<LetrisApp>(); }, &letris_img, lilka::colors::White),
        ITEM::APP(K_S_LAUNCHER_TAMAGOTCHI, [this]() { this->runApp<TamagotchiApp>(); }, &tama_img, lilka::colors::White),
        ITEM::APP(K_S_LAUNCHER_WEATHER, [this]() { this->runApp<WeatherApp>(); }, &weather_img, lilka::colors::White),
        ITEM::APP(K_S_LAUNCHER_PASTEBIN, [this]() { this->runApp<pastebinApp>(); }),
        ITEM::APP(K_S_LAUNCHER_GPIO_MANAGER, [this]() { this->runApp<GPIOManagerApp>(); }),
    };
    for (auto& item : loadCatalogItems()) {
        appsItems.push_back(std::move(item));
    }
    return appsItems;
}

ITEM_LIST LauncherApp::buildDevMenu() {
    return {
        ITEM::APP(K_S_LAUNCHER_LIVE_LUA, [this]() { this->runApp<LuaLiveRunnerApp>(); }, &lua_live_img, lilka::colors::White),
        ITEM::APP(K_S_LAUNCHER_LUA_REPL, [this]() { this->runApp<LuaReplApp>(); }, &repl_img, lilka::colors::White),
    };
}

ITEM_LIST LauncherApp::buildServicesMenu() {
    return {
        ITEM::SUBMENU(
            K_S_LAUNCHER_WEB,
            {
                serviceToggleItem(
                    K_S_STATUS,
                    []() { return static_cast<WebService*>(ksystem.services["web"])->getEnabled(); },
                    [](bool v) { static_cast<WebService*>(ksystem.services["web"])->setEnabled(v); }
                ),
            }
        ),
        ITEM::SUBMENU(
            K_S_LAUNCHER_TELNET,
            {
                serviceToggleItem(
                    K_S_STATUS,
                    []() { return static_cast<TelnetService*>(ksystem.services["telnet"])->getEnabled(); },
                    [](bool v) { static_cast<TelnetService*>(ksystem.services["telnet"])->setEnabled(v); }
                ),
            }
        ),
        ITEM::SUBMENU(
            K_S_LAUNCHER_FTP,
            {
                serviceToggleItem(
                    K_S_STATUS,
                    []() { return static_cast<FTPService*>(ksystem.services["ftp"])->getEnabled(); },
                    [](bool v) { static_cast<FTPService*>(ksystem.services["ftp"])->setEnabled(v); }
                ),
                ITEM::MENU(
                    K_S_LAUNCHER_FTP_USER,
                    nullptr,
                    nullptr,
                    lilka::colors::White,
                    [this](void* item) {
                        lilka::MenuItem* menuItem = static_cast<lilka::MenuItem*>(item);
                        FTPService* ftpService = static_cast<FTPService*>(ksystem.services["ftp"]);
                        menuItem->postfix = ftpService->getUser();
                    }
                ),
                ITEM::MENU(
                    K_S_LAUNCHER_FTP_PASSWORD,
                    [this]() {
                        FTPService* ftpService = static_cast<FTPService*>(ksystem.services["ftp"]);
                        ftpService->createPassword();
                    },
                    nullptr,
                    lilka::colors::White,
                    [this](void* item) {
                        lilka::MenuItem* menuItem = static_cast<lilka::MenuItem*>(item);
                        FTPService* ftpService = static_cast<FTPService*>(ksystem.services["ftp"]);
                        menuItem->postfix = ftpService->getPassword();
                    }
                ),
                ITEM::MENU(
                    K_S_LAUNCHER_FTP_IP,
                    nullptr,
                    nullptr,
                    lilka::colors::White,
                    [this](void* item) {
                        lilka::MenuItem* menuItem = static_cast<lilka::MenuItem*>(item);
                        NetworkService* networkService = static_cast<NetworkService*>(ksystem.services["network"]);
                        menuItem->postfix = networkService->getipAddr();
                    }
                ),
            }
        ),
        ITEM::SUBMENU(
            K_S_LAUNCHER_MDNS,
            {
                serviceToggleItem(
                    K_S_STATUS,
                    []() { return static_cast<MDNSService*>(ksystem.services["mdns"])->getEnabled(); },
                    [](bool v) { static_cast<MDNSService*>(ksystem.services["mdns"])->setEnabled(v); }
                ),
                ITEM::MENU(
                    K_S_LAUNCHER_MDNS_HOSTNAME,
                    [this]() { this->setMDNSHostname(); },
                    nullptr,
                    lilka::colors::White,
                    [this](void* item) {
                        lilka::MenuItem* menuItem = static_cast<lilka::MenuItem*>(item);
                        MDNSService* mdnsService = static_cast<MDNSService*>(ksystem.services["mdns"]);
                        menuItem->postfix = mdnsService->getFullHostname();
                    }
                ),
            }
        ),
    };
}

ITEM_LIST LauncherApp::buildSettingsMenu() {
    return {
        ITEM::SUBMENU(
            K_S_LAUNCHER_WIFI,
            {
                serviceToggleItem(
                    K_S_LAUNCHER_WIFI_ADAPTER,
                    []() { return static_cast<NetworkService*>(ksystem.services["network"])->getEnabled(); },
                    [](bool v) { static_cast<NetworkService*>(ksystem.services["network"])->setEnabled(v); }
                ),
                ITEM::MENU(K_S_LAUNCHER_WIFI_NETWORKS, [this]() { this->wifiManager(); }),
                ITEM::MENU(K_S_LAUNCHER_WIFI_TX_POWER, [this]() { this->setWiFiTxPower(); }),
            }
        ),
        ITEM::MENU("Bluetooth", [this]() { this->wifiManager(); },
        &bluetooth_img
        ),
        ITEM::SUBMENU(
            K_S_LAUNCHER_SD,
            {
                ITEM::MENU(K_S_PARTITION_TABLE, [this]() { this->partitions(); }),
                ITEM::MENU(K_S_LAUNCHER_SD_FORMAT, [this]() { this->formatSD(); }),
                ITEM::MENU(K_S_LAUNCHER_SD_SPEED, [this]() { this->setSpiSDSpeed(); }),
            }
        ),
        ITEM::MENU(K_S_LAUNCHER_SOUND, [this]() { this->runApp<SoundConfigApp>(); }),
        ITEM::SUBMENU(
            K_S_LAUNCHER_STATUSBAR,
            {
                statusBarModeItem(
                    K_S_LAUNCHER_CLOCK,
                    []() { return static_cast<StatusBarApp*>(ksystem.apps.getpanel())->getClockMode(); },
                    [](uint8_t m) { static_cast<StatusBarApp*>(ksystem.apps.getpanel())->setClockMode(m); },
                    {K_S_LAUNCHER_CLOCK_0, K_S_LAUNCHER_CLOCK_1, K_S_LAUNCHER_CLOCK_2, K_S_LAUNCHER_CLOCK_3},
                    &clock_img
                ),
                statusBarModeItem(
                    K_S_LAUNCHER_MEM,
                    []() { return static_cast<StatusBarApp*>(ksystem.apps.getpanel())->getMemMode(); },
                    [](uint8_t m) { static_cast<StatusBarApp*>(ksystem.apps.getpanel())->setMemMode(m); },
                    {K_S_LAUNCHER_MEM_0, K_S_LAUNCHER_MEM_1, K_S_LAUNCHER_MEM_2},
                    &memory_img
                ),
                statusBarModeItem(
                    "CPU Monitor",
                    []() { return static_cast<StatusBarApp*>(ksystem.apps.getpanel())->getCpumonMode(); },
                    [](uint8_t m) { static_cast<StatusBarApp*>(ksystem.apps.getpanel())->setCpumonMode(m); },
                    // NOTE: preserved EXACTLY as the pre-refactor switch had it, including
                    // its apparent bugs - slot 2 uses a battery-labeled string (was
                    // K_S_LAUNCHER_BATTERY_3 in the original switch) on a CPU-monitor
                    // item, which is almost certainly a leftover from copy-pasting the
                    // Battery item below. Needs a real K_S_LAUNCHER_CPUMON_* label set;
                    // flagging here rather than guessing one. Also: StatusBarApp::
                    // setCpumonMode() persists to NVS key "mem" (shared with Mem mode,
                    // see statusbar.cpp) - a separate pre-existing bug in a different
                    // file, not touched by this refactor.
                    {K_S_LAUNCHER_MEM_0, K_S_LAUNCHER_MEM_1, K_S_LAUNCHER_BATTERY_3, K_S_LAUNCHER_MEM_2},
                    &cpumon_img
                ),
                statusBarModeItem(
                    K_S_LAUNCHER_NETWORK,
                    []() { return static_cast<StatusBarApp*>(ksystem.apps.getpanel())->getNetworkMode(); },
                    [](uint8_t m) { static_cast<StatusBarApp*>(ksystem.apps.getpanel())->setNetworkMode(m); },
                    {K_S_LAUNCHER_NETWORK_0, K_S_LAUNCHER_NETWORK_1},
                    &wifi_3_img
                ),
                statusBarModeItem(
                    K_S_LAUNCHER_BATTERY,
                    []() { return static_cast<StatusBarApp*>(ksystem.apps.getpanel())->getBatteryMode(); },
                    [](uint8_t m) { static_cast<StatusBarApp*>(ksystem.apps.getpanel())->setBatteryMode(m); },
                    {K_S_LAUNCHER_BATTERY_0, K_S_LAUNCHER_BATTERY_1, K_S_LAUNCHER_BATTERY_2, K_S_LAUNCHER_BATTERY_3},
                    &battery_img
                ),
            }
        ),
        ITEM::SUBMENU(
            "Location",
            {
                ITEM::MENU(K_S_OS_NAME, [this]() { this->about(); }),
                ITEM::MENU(K_S_LAUNCHER_DEVICE_INFO, [this]() { this->info(); }),
            }
        ),
        ITEM::SUBMENU(
            "Time & Date",
            {
                ITEM::MENU(K_S_OS_NAME, [this]() { this->about(); }),
                ITEM::MENU(K_S_LAUNCHER_DEVICE_INFO, [this]() { this->info(); }),
            }
        ),
        ITEM::SUBMENU(
            K_S_LAUNCHER_ABOUT,
            {
                ITEM::MENU(K_S_OS_NAME, [this]() { this->about(); }),
                ITEM::MENU(K_S_LAUNCHER_DEVICE_INFO, [this]() { this->info(); }),
            },
            &info_img
        ),
        ITEM::MENU(K_S_LAUNCHER_FACTORY_RESET, [this]() { this->factoryReset(); }),
        ITEM::MENU(K_S_LAUNCHER_REBOOT, []() { esp_restart(); }),
    };
}

void LauncherApp::showMenu(const char* title, ITEM_LIST& list, bool back, lilka::MenuLayout layout) {
    int itemCount = list.size();
    lilka::Menu menu(title);
    menu.setLayout(layout);
    for (int i = 0; i < list.size(); i++) {
        menu.addItem(list[i].name, list[i].icon, list[i].color);
    }
    if (back) {
        menu.addActivationButton(K_BTN_BACK);
        menu.addItem(K_S_MENU_BACK);
    }
    while (1) {
        // Re-assert this level's canvas/statusbar state — matters not just on
        // first entry, but every time we regain control after a child submenu
        // (which may have changed it) returns.
        if (layout == lilka::MenuLayout::LIST) {
            // set fullscreen flag, hiding the statusbar
            setFlags(APP_FLAG_FULLSCREEN);
        } else {
            // clear it, restoring the normal statusbar layout
            setFlags(APP_FLAG_DEFAULT);
        }
        initCanvas();

    // while (!menu.isFinished()) {
    // while (1) {
        while (!menu.isFinished()) {
            for (int i = 0; i < list.size(); i++) {
                if (list[i].update != nullptr) {
                    lilka::MenuItem menuItem;
                    menu.getItem(i, &menuItem);
                    list[i].update(&menuItem);
                    menu.setItem(i, menuItem.title, menuItem.icon, menuItem.color, menuItem.postfix);
                }
            }
            menu.update();
            menu.draw(canvas);
            queueDraw();
        }
        if (menu.getButton() == K_BTN_BACK) {
            break;
        }
        int16_t index = menu.getCursor();
        if (back && index == itemCount) {
            break;
        }

        item_t item = list[index];
        if (item.callback != nullptr) {
            item.callback();
        }
        if (!item.submenu.empty()) {
            // Each SUBMENU item carries its own preferred layout (default
            // LIST) - lets any submenu opt into GRID independently of
            // whatever layout its parent menu is using.
            showMenu(item.name, item.submenu, true, item.layout);
        }
    }
}
template <typename T, typename... Args>
void LauncherApp::runApp(Args&&... args) {
    ksystem.apps.spawn(new T(std::forward<Args>(args)...));
}

ITEM_LIST LauncherApp::loadCatalogItems() {
    struct ScanEntry {
        String name;
        String execPath;
        ExecutionType type;
    };
    std::vector<ScanEntry> scanned;

    DIR* dir = opendir("/sd/lilcatalog/manifests");
    if (!dir) {
        return {};
    }

    const struct dirent* de;
    while ((de = readdir(dir)) != nullptr) {
        String filename = de->d_name;
        if (!filename.endsWith(".json")) {
            continue;
        }

        String entryId = filename.substring(0, filename.length() - 5);
        String manifestPath = "/sd/lilcatalog/manifests/" + filename;

        FILE* f = fopen(manifestPath.c_str(), "r");
        if (!f) {
            continue;
        }

        fseek(f, 0, SEEK_END);
        long fileSize = ftell(f);
        fseek(f, 0, SEEK_SET);

        if (fileSize <= 0 || fileSize > 8192) {
            fclose(f);
            continue;
        }

        String json;
        char buf[256];
        size_t n;
        while ((n = fread(buf, 1, sizeof(buf) - 1, f)) > 0) {
            buf[n] = '\0';
            json += buf;
        }
        fclose(f);

        JsonDocument doc(&spiRamAllocator);
        if (deserializeJson(doc, json)) {
            continue;
        }

        String name = doc["name"].as<String>();
        if (name.isEmpty()) {
            continue;
        }

        String execTypeStr;
        String execLocation;
        if (doc.containsKey("entryfile")) {
            execTypeStr = doc["entryfile"]["type"].as<String>();
            execLocation = doc["entryfile"]["location"].as<String>();
        }
        if (execLocation.isEmpty()) {
            continue;
        }

        String execPath = "/sd/lilcatalog/" + entryId + "/" + execLocation;
        FILE* execCheck = fopen(execPath.c_str(), "r");
        if (!execCheck) {
            continue;
        }
        fclose(execCheck);

        ExecutionType execType = EXEC_TYPE_UNKNOWN;
        if (execTypeStr == "lua") {
            execType = EXEC_TYPE_LUA;
        } else if (execTypeStr == "binary") {
            execType = EXEC_TYPE_BINARY;
        } else if (execTypeStr == "dynapp" || execTypeStr == "so") {
            execType = EXEC_TYPE_DYNAPP;
        } else {
            String loc = execLocation;
            loc.toLowerCase();
            if (loc.endsWith(".lua")) execType = EXEC_TYPE_LUA;
            else if (loc.endsWith(".bin")) execType = EXEC_TYPE_BINARY;
            else if (loc.endsWith(".so")) execType = EXEC_TYPE_DYNAPP;
        }

        if (execType == EXEC_TYPE_UNKNOWN) {
            continue;
        }

        scanned.push_back({name, execPath, execType});
    }
    closedir(dir);

    ITEM_LIST items;
    catalogItemNames_.reserve(scanned.size());
    for (auto& e : scanned) {
        catalogItemNames_.push_back(e.name);
        const char* nameCStr = catalogItemNames_.back().c_str();
        String execPath = e.execPath;
        ExecutionType execType = e.type;
        items.push_back(
            ITEM::APP(
                nameCStr,
                [this, execPath, execType]() {
                    switch (execType) {
                        case EXEC_TYPE_LUA:
                            ksystem.apps.spawn(new LuaFileRunnerApp(execPath));
                            break;
                        case EXEC_TYPE_BINARY:
                            ksystem.apps.spawn(new MultiBootApp(execPath));
                            break;
                        case EXEC_TYPE_DYNAPP:
                            ksystem.apps.spawn(new DynApp(execPath));
                            break;
                        default:
                            break;
                    }
                },
                nullptr,
                lilka::colors::Aquamarine
            )
        );
    }
    return items;
}

void LauncherApp::setWiFiTxPower() {
    String names[] = {
        "19.5 dBm", "19 dBm", "18.5 dBm", "17 dBm", "15 dBm", "13 dBm", "11 dBm", "8.5 dBm", "7 dBm", "2 dBm", "-1 dBm"
    };
    wifi_power_t values[] = {
        WIFI_POWER_19_5dBm,
        WIFI_POWER_19dBm,
        WIFI_POWER_18_5dBm,
        WIFI_POWER_17dBm,
        WIFI_POWER_15dBm,
        WIFI_POWER_13dBm,
        WIFI_POWER_11dBm,
        WIFI_POWER_8_5dBm,
        WIFI_POWER_7dBm,
        WIFI_POWER_5dBm,
        WIFI_POWER_2dBm,
        WIFI_POWER_MINUS_1dBm
    };
    lilka::Menu wifiSetTxMenu;
    wifiSetTxMenu.setTitle(K_S_LAUNCHER_SELECT_TX_POWER);
    wifiSetTxMenu.addActivationButton(K_BTN_BACK); // Exit
    // Add names
    for (auto i = 0; i < sizeof(names) / sizeof(names[0]); i++)
        wifiSetTxMenu.addItem(names[i]);
    // Perform draw
    while (!wifiSetTxMenu.isFinished()) {
        wifiSetTxMenu.update();
        wifiSetTxMenu.draw(canvas);
        queueDraw();
    }
    auto button = wifiSetTxMenu.getButton();

    if (button == K_BTN_BACK) return;

    auto index = wifiSetTxMenu.getCursor();

    // Set power immediately
    WiFi.setTxPower(values[index]);

    // Save value to NVS
    NVS_LOCK;
    Preferences prefs;
    // This is a bit dumb, stor somewhere
    prefs.begin(ksystem.services["network"]->getName(), false);
    prefs.putInt("txPower", static_cast<int>(values[index]));
    prefs.end();
    NVS_UNLOCK;
}

void LauncherApp::setSpiSDSpeed() {
    uint32_t sdFrequencies[] = {
        4000000, // 4  MHz
        16000000, // 16 MHz
        20000000, // 20 MHz
        40000000, // 40 MHz
        80000000 // 80 MHz
    };

    lilka::Menu setSpiSDSpeedMenu;
    setSpiSDSpeedMenu.setTitle(K_S_LAUNCHER_SD_SPEED);
    setSpiSDSpeedMenu.addActivationButton(K_BTN_BACK); // Exit

    // Add frequencies to menu
    for (auto i = 0; i < sizeof(sdFrequencies) / sizeof(sdFrequencies[0]); i++)
        setSpiSDSpeedMenu.addItem(StringFormat("%d MHz", sdFrequencies[i] / 1000000));

    // Perform draw
    while (!setSpiSDSpeedMenu.isFinished()) {
        setSpiSDSpeedMenu.update();
        setSpiSDSpeedMenu.draw(canvas);
        queueDraw();
    }
    auto button = setSpiSDSpeedMenu.getButton();

    if (button == K_BTN_BACK) return;

    auto index = setSpiSDSpeedMenu.getCursor();

    // store new frequency to NVS
    NVS_LOCK;
    Preferences prefs;
    prefs.begin(LILKA_SPI_NVS_NAMESPACE, false);
    uint32_t sdFrequency = sdFrequencies[index];
    prefs.putUInt(LILKA_SPI_NVS_SD_FREQUENCY_KEY, sdFrequency);
    prefs.end();
    NVS_UNLOCK;

    alert("", K_S_CHANGE_ON_NEXT_BOOT);
}

void LauncherApp::wifiToggle() {
    NetworkService* networkService = static_cast<NetworkService*>(ksystem.services["network"]);
    networkService->setEnabled(!networkService->getEnabled());
}

void LauncherApp::setMDNSHostname() {
    MDNSService* mdnsService = static_cast<MDNSService*>(ksystem.services["mdns"]);

    lilka::InputDialog inputDialog(K_S_LAUNCHER_MDNS_ENTER_HOSTNAME);
    inputDialog.setValue(mdnsService->getHostname());

    while (!inputDialog.isFinished()) {
        inputDialog.update();
        inputDialog.draw(canvas);
        queueDraw();
    }

    String newHostname = inputDialog.getValue();
    if (!newHostname.isEmpty()) {
        mdnsService->setHostname(newHostname);
    }
}

void LauncherApp::wifiManager() {
    NetworkService* networkService = static_cast<NetworkService*>(ksystem.services["network"]);
    if (!networkService->getEnabled()) {
        alert(K_S_ERROR, K_S_LAUNCHER_ENABLE_WIFI_FIRST);
        return;
    }
    ksystem.apps.spawn(new WiFiConfigApp());
}
void LauncherApp::about() {
    static int clickCount = 0;
    clickCount++;

    if (clickCount >= 5) {
        clickCount = 0;
        showEasterEgg();
        return;
    }

    alert(
        K_S_OS_NAME,
        StringFormat(
            K_S_LAUNCHER_ABOUT_FMT,
            ksystem.getVersionStr().c_str(),
            lilka::sdk.getVersionStr().c_str(),
            esp_get_idf_version()
        )
    );
}
void LauncherApp::info() {
    NetworkService* networkService = static_cast<NetworkService*>(ksystem.services["network"]);
    alert(
        K_S_LAUNCHER_DEVICE_INFO,
        StringFormat(
            K_S_LAUNCHER_DEVICE_INFO_FMT,
            ARDUINO_BOARD,
            ESP.getChipModel(),
            ESP.getChipRevision(),
            ESP.getCpuFreqMHz(),
            ESP.getChipCores(),
            networkService->getipAddr().c_str()
        )
    );
}
void LauncherApp::showEasterEgg() {
    const char* url = "https://youtu.be/dQw4w9WgXcQ";

    // Use a static variable to store QR code for display callback
    static lilka::Canvas* qrCanvas = nullptr;
    static int qrScale = 0;
    static int qrOffsetX = 0;
    static int qrOffsetY = 0;

    qrCanvas = canvas;

    auto displayFunc = [](esp_qrcode_handle_t qrcode) {
        int size = esp_qrcode_get_size(qrcode);
        qrScale = min((int)qrCanvas->width(), (int)(qrCanvas->height() - 40)) / size;
        qrOffsetX = (qrCanvas->width() - size * qrScale) / 2;
        qrOffsetY = 30 + (qrCanvas->height() - 40 - size * qrScale) / 2;

        qrCanvas->fillScreen(lilka::colors::White);
        qrCanvas->setTextColor(lilka::colors::Black);
        qrCanvas->setFont(FONT_5x7);
        qrCanvas->setTextBound(0, 0, qrCanvas->width(), qrCanvas->height());
        qrCanvas->setCursor(qrCanvas->width() / 2 - 40, 20);
        qrCanvas->print(K_S_LAUNCHER_EASTER_EGG);

        for (int y = 0; y < size; y++) {
            for (int x = 0; x < size; x++) {
                if (esp_qrcode_get_module(qrcode, x, y)) {
                    qrCanvas->fillRect(
                        qrOffsetX + x * qrScale, qrOffsetY + y * qrScale, qrScale, qrScale, lilka::colors::Black
                    );
                }
            }
        }
    };

    esp_qrcode_config_t cfg = ESP_QRCODE_CONFIG_DEFAULT();
    cfg.display_func = displayFunc;
    cfg.max_qrcode_version = 10;
    cfg.qrcode_ecc_level = ESP_QRCODE_ECC_LOW;

    if (esp_qrcode_generate(&cfg, url) != ESP_OK) {
        alert(K_S_ERROR, "Failed to generate QR code");
        return;
    }

    queueDraw();

    while (true) {
        lilka::State state = lilka::controller.getState();
        if (state.a.justPressed || state.b.justPressed || state.start.justPressed) {
            break;
        }
        taskYIELD();
    }
}
void LauncherApp::partitions() {
    // TODO : support more than 16 partitions
    String names[16];
    int partitionCount = lilka::sys.get_partition_labels(names);

    ITEM_LIST partitionsMenu;
    for (int i = 0; i < partitionCount; i++) {
        String partition = names[i];
        partitionsMenu.push_back(ITEM::MENU(names[i].c_str(), [this, partition]() {
            alert(
                partition,
                StringFormat(
                    K_S_LAUNCHER_PARTITION_FMT,
                    String(lilka::sys.get_partition_address(partition.c_str()), HEX).c_str(),
                    String(lilka::sys.get_partition_size(partition.c_str()), HEX).c_str()
                )
            );
        }));
    }
    showMenu(K_S_PARTITION_TABLE, partitionsMenu);
}
void LauncherApp::formatSD() {
    if (!confirm(K_S_LAUNCHER_FORMAT, K_S_LAUNCHER_FORMAT_DISCLAIMER_ALERT)) return;

    lilka::ProgressDialog dialog(K_S_LAUNCHER_FORMAT, K_S_LAUNCHER_PLEASE_STANDBY);
    dialog.draw(canvas);
    queueDraw();
    if (!lilka::fileutils.createSDPartTable()) {
        alert(K_S_ERROR, K_S_LAUNCHER_FORMAT_ERROR_ALERT);
        esp_restart();
    }
    if (!lilka::fileutils.formatSD()) {
        this->alert(K_S_ERROR, K_S_LAUNCHER_FORMAT_ERROR_ALERT);
        esp_restart();
    }
    this->alert(K_S_LAUNCHER_FORMAT, K_S_LAUNCHER_FORMAT_SUCCESS_ALLERT);
    esp_restart();
}

void LauncherApp::factoryReset() {
    if (!confirm(K_S_LAUNCHER_FACTORY_RESET, K_S_LAUNCHER_FACTORY_RESET_DISCLAIMER_ALERT)) return;

    lilka::ProgressDialog dialog(K_S_LAUNCHER_FACTORY_RESET, K_S_LAUNCHER_PLEASE_STANDBY);
    dialog.draw(canvas);
    queueDraw();

    nvs_flash_erase();

    this->alert(K_S_LAUNCHER_FACTORY_RESET, K_S_LAUNCHER_FACTORY_RESET_SUCCESS_ALERT);
    esp_restart();
}
