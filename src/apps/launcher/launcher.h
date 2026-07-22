#pragma once

#include "services/network/network.h"
#include "apps/icons/app.h"
#include "keira/app.h"
#include "keira/keira.h"

typedef struct item_t {
    const char* name;
    const menu_icon_t* icon;
    uint16_t color;
    std::vector<item_t> submenu;
    std::function<void()> callback;
    std::function<void(void*)> update;
    // Layout this item's OWN submenu opens with, if it has one. Independent
    // of whatever layout the menu currently containing this item uses -
    // e.g. a LIST-mode settings menu can contain a SUBMENU item that opens
    // as GRID. Only meaningful on SUBMENU items; ignored otherwise.
    lilka::MenuLayout layout;

public:
    static item_t SUBMENU(
        const char* name, const std::vector<item_t>& submenu, const menu_icon_t* icon = NULL,
        uint16_t color = lilka::colors::White, lilka::MenuLayout layout = lilka::MenuLayout::LIST
    ) {
        return item_t{
            name,
            icon,
            color,
            submenu,
            nullptr,
            nullptr,
            layout,
        };
    }

    static item_t MENU(
        const char* name, std::function<void()> callback, const menu_icon_t* icon = NULL,
        uint16_t color = lilka::colors::White, std::function<void(void*)> update = nullptr
    ) {
        return item_t{
            name,
            icon,
            color,
            {},
            callback,
            update,
        };
    }

    static item_t APP(
        const char* name, std::function<void()> callback, const menu_icon_t* icon = NULL,
        uint16_t color = lilka::colors::White, std::function<void(void*)> update = nullptr
    ) {
        return item_t::MENU(name, callback, icon ? icon : &app_img, color, update);
    }

} ITEM;

#define ITEM_LIST std::vector<item_t>

class LauncherApp : public App {
public:
    LauncherApp();

private:
    void run() override;
    ITEM_LIST loadCatalogItems();
    std::vector<String> catalogItemNames_;

    void showMenu(
        const char* title, ITEM_LIST& menu, bool back = true, lilka::MenuLayout layout = lilka::MenuLayout::LIST
    );
    template <typename T, typename... Args>
    void runApp(Args&&... args);

    // --- Item tree builders (was one ~400-line statement in run()) ---
    ITEM_LIST buildDemosMenu();
    ITEM_LIST buildTestsMenu();
    ITEM_LIST buildAppsMenu();
    ITEM_LIST buildDevMenu();
    ITEM_LIST buildServicesMenu();
    ITEM_LIST buildSettingsMenu();

    // --- Repeated item-shape extractions ---
    // The web/telnet/ftp/mdns "Status: On/Off" toggle pattern.
    item_t serviceToggleItem(const char* name, std::function<bool()> getEnabled, std::function<void(bool)> setEnabled);
    // The statusbar's clock/mem/cpumon/network/battery mode-cycling
    // pattern: tap to advance setXMode(getXMode()+1), postfix shows the
    // current mode's label from `labels`.
    item_t statusBarModeItem(
        const char* name, std::function<uint8_t()> getMode, std::function<void(uint8_t)> setMode,
        std::vector<String> labels, const menu_icon_t* icon = nullptr
    );
    void setWiFiTxPower();
    void wifiToggle();
    void wifiManager();
    void setSpiSDSpeed();
    void setMDNSHostname();
    void about();
    void info();
    void showEasterEgg();
    void partitions();
    void formatSD();
    void factoryReset();
};
