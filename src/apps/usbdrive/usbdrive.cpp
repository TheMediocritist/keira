#include "usbdrive.h"
#include "keira/keira.h"
#include "keira/keira_lang.h"

#include <lilka.h>
#include <SD.h>
#include <SPI.h>

#ifdef KEIRA_MONO_DISPLAY
// This board's SD card is on SDMMC, not SPI. Normal Keira file access goes
// through SD_MMC (see fileutils.cpp) - kept here only for isSDAvailable()
// style checks, NOT for raw sector access (readRAW/writeRAW/sectorSize
// don't exist on this SD_MMC wrapper in our pinned toolchain version).
#    include <SD_MMC.h>
// Raw sector access for USB MSC: bypass the Arduino wrapper entirely and
// talk to the SDMMC peripheral directly via ESP-IDF. The wrapper and this
// raw driver can't both own the bus at once, so initUSBMSC()/deinitUSBMSC()
// release/reacquire the Arduino-level mount around the raw driver's lifetime.
#    include <driver/sdmmc_host.h>
#    include <sdmmc_cmd.h>
#endif

// TinyUSB includes for composite device (CDC + MSC)
#include "USB.h"
#include "USBCDC.h"
#include "USBMSC.h"

// Global pointers for MSC callbacks
static USBMSC* mscDevice = nullptr;
static bool sdCardReady = false;
static bool driveEjected = false; // Track if host safely ejected the drive
static uint32_t sdCardSectors = 0;
static uint16_t sdCardSectorSize = 512;

// Raw ESP-IDF SDMMC card handle, owned exclusively while USB MSC is active.
static sdmmc_card_t rawCard;
static bool rawHostInitialized = false;

// MSC Callbacks - these are called by TinyUSB
static int32_t onMSCRead(uint32_t lba, uint32_t offset, void* buffer, uint32_t bufsize) {
    if (!sdCardReady) return -1;

    uint32_t sectorsToRead = (bufsize + sdCardSectorSize - 1) / sdCardSectorSize;
    esp_err_t err = sdmmc_read_sectors(&rawCard, buffer, lba, sectorsToRead);
    if (err != ESP_OK) {
        lilka::serial.err("USB MSC: sdmmc_read_sectors failed: %s", esp_err_to_name(err));
        return -1;
    }
    return bufsize;
}

static int32_t onMSCWrite(uint32_t lba, uint32_t offset, uint8_t* buffer, uint32_t bufsize) {
    if (!sdCardReady) return -1;

    uint32_t sectorsToWrite = (bufsize + sdCardSectorSize - 1) / sdCardSectorSize;
    esp_err_t err = sdmmc_write_sectors(&rawCard, buffer, lba, sectorsToWrite);
    if (err != ESP_OK) {
        lilka::serial.err("USB MSC: sdmmc_write_sectors failed: %s", esp_err_to_name(err));
        return -1;
    }
    return bufsize;
}

// Called when host wants to eject the drive
static bool onMSCStartStop(uint8_t power_condition, bool start, bool load_eject) {
    lilka::serial.log("USB MSC: StartStop power=%d start=%d eject=%d", power_condition, start, load_eject);

    if (load_eject) {
        if (!start) {
            // Host is ejecting the drive. The USB device itself stays
            // enumerated (Windows doesn't disconnect on eject, it just
            // stops trusting the volume) - so tell TinyUSB to report "no
            // medium present" for any further status queries. Without
            // this, reads/writes just silently fail on a device that
            // still claims to have media, which Windows reads as
            // "corrupted disk" and offers to format.
            sdCardReady = false;
            driveEjected = true;
            if (mscDevice) mscDevice->mediaPresent(false);
            lilka::serial.log("USB MSC: Drive safely ejected by host");
        } else {
            // Host is loading/mounting the drive again.
            sdCardReady = true;
            driveEjected = false;
            if (mscDevice) mscDevice->mediaPresent(true);
            lilka::serial.log("USB MSC: Drive mounted by host");
        }
    }

    return true;
}

// Note: USBMSC (arduino-esp32 cores/esp32/USBMSC.h) has no onReady()
// callback - mediaPresent() above is the only lever for signaling media
// state to the host. An earlier onMSCReady() stub referencing a
// nonexistent hook has been removed.

// Check if drive was safely ejected
bool USBDriveApp::isDriveEjected() {
    return driveEjected;
}

USBDriveApp::USBDriveApp() : App("USB Drive"), mscInitialized(false) {
    // setFlags(APP_FLAG_FULLSCREEN);
}

bool USBDriveApp::initUSBMSC() {
    // Check if SD card is available (via the normal Keira mount)
    if (!lilka::fileutils.isSDAvailable()) {
        lilka::serial.err("USB MSC: SD card not available");
        return false;
    }

    // Release the Arduino-level mount: the SDMMC peripheral can only have
    // one owner, and we're about to claim it directly for raw sector access.
    SD_MMC.end();

    sdmmc_host_t host = SDMMC_HOST_DEFAULT();
    host.max_freq_khz = SDMMC_FREQ_DEFAULT;

    sdmmc_slot_config_t slotConfig = SDMMC_SLOT_CONFIG_DEFAULT();
    slotConfig.clk = static_cast<gpio_num_t>(LILKA_SDMMC_CLK);
    slotConfig.cmd = static_cast<gpio_num_t>(LILKA_SDMMC_CMD);
    slotConfig.d0 = static_cast<gpio_num_t>(LILKA_SDMMC_D0);
    slotConfig.width = 1; // 1-bit bus, matching fileutils.cpp's config
    slotConfig.flags |= SDMMC_SLOT_FLAG_INTERNAL_PULLUP;

    esp_err_t err = sdmmc_host_init();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        lilka::serial.err("USB MSC: sdmmc_host_init failed: %s", esp_err_to_name(err));
        SD_MMC.setPins(LILKA_SDMMC_CLK, LILKA_SDMMC_CMD, LILKA_SDMMC_D0);
        SD_MMC.begin(LILKA_SD_ROOT, true, false, SDMMC_FREQ_DEFAULT);
        return false;
    }
    rawHostInitialized = true;

    err = sdmmc_host_init_slot(SDMMC_HOST_SLOT_1, &slotConfig);
    if (err != ESP_OK) {
        lilka::serial.err("USB MSC: sdmmc_host_init_slot failed: %s", esp_err_to_name(err));
        sdmmc_host_deinit();
        rawHostInitialized = false;
        SD_MMC.setPins(LILKA_SDMMC_CLK, LILKA_SDMMC_CMD, LILKA_SDMMC_D0);
        SD_MMC.begin(LILKA_SD_ROOT, true, false, SDMMC_FREQ_DEFAULT);
        return false;
    }

    err = sdmmc_card_init(&host, &rawCard);
    if (err != ESP_OK) {
        lilka::serial.err("USB MSC: sdmmc_card_init failed: %s", esp_err_to_name(err));
        sdmmc_host_deinit();
        rawHostInitialized = false;
        SD_MMC.setPins(LILKA_SDMMC_CLK, LILKA_SDMMC_CMD, LILKA_SDMMC_D0);
        SD_MMC.begin(LILKA_SD_ROOT, true, false, SDMMC_FREQ_DEFAULT);
        return false;
    }

    // Real card geometry, straight from the card's CSD register - no
    // reliance on the Arduino wrapper's (missing, in our version) helpers.
    sdCardSectorSize = rawCard.csd.sector_size;
    sdCardSectors = rawCard.csd.capacity;
    uint64_t cardSize = static_cast<uint64_t>(sdCardSectors) * sdCardSectorSize;
    sdCardReady = true;

    lilka::serial.log(
        "USB MSC: Card size: %llu bytes, sector size: %d, sectors: %lu", cardSize, sdCardSectorSize, sdCardSectors
    );

    // Create MSC device
    mscDevice = new USBMSC();
    if (!mscDevice) {
        lilka::serial.err("USB MSC: Failed to create MSC device");
        sdCardReady = false;
        return false;
    }

    // Configure MSC
    mscDevice->vendorID("Lilka");
    mscDevice->productID("SD Card");
    mscDevice->productRevision("1.0");
    mscDevice->onRead(onMSCRead);
    mscDevice->onWrite(onMSCWrite);
    mscDevice->onStartStop(onMSCStartStop);
    mscDevice->mediaPresent(true);

    // Begin MSC with sector count and size
    if (!mscDevice->begin(sdCardSectors, sdCardSectorSize)) {
        lilka::serial.err("USB MSC: Failed to begin MSC");
        delete mscDevice;
        mscDevice = nullptr;
        sdCardReady = false;
        return false;
    }

    // Configure composite USB device (CDC + MSC)
    // CDC is already configured at boot (ARDUINO_USB_CDC_ON_BOOT=1)
    // We just need to ensure USB is started - it will enumerate as composite device
    USB.productName("Lilka");
    USB.manufacturerName("Lilka Team");

    if (!USB) {
        USB.begin();
    }

    lilka::serial.log("USB MSC: Composite device (CDC+MSC) initialized");
    return true;
}

void USBDriveApp::deinitUSBMSC() {
    if (mscInitialized) {
        sdCardReady = false;

        if (mscDevice) {
            mscDevice->end();
            delete mscDevice;
            mscDevice = nullptr;
        }

        // Note: USB.end() might cause issues, so we just disable the MSC
        // The USB stack will be reset on reboot

        mscInitialized = false;
        lilka::serial.log("USB MSC: Deinitialized");
    }

    // Release our raw claim on the SDMMC bus and hand it back to the
    // Arduino wrapper, so normal Keira SD access works again if the user
    // backed out without rebooting (the successful-eject path reboots
    // shortly after this anyway, making this redundant but harmless there).
    if (rawHostInitialized) {
        sdmmc_host_deinit();
        rawHostInitialized = false;
    }
    SD_MMC.setPins(LILKA_SDMMC_CLK, LILKA_SDMMC_CMD, LILKA_SDMMC_D0);
    if (!SD_MMC.begin(LILKA_SD_ROOT, true, false, SDMMC_FREQ_DEFAULT)) {
        lilka::serial.err("USB MSC: failed to restore normal SD_MMC mount after MSC use");
    }
}

void USBDriveApp::run() {
    // Show experimental feature disclaimer
    if (!confirm(K_S_USB_DRIVE_EXPERIMENTAL_TITLE, K_S_USB_DRIVE_EXPERIMENTAL_WARNING)) return; // User cancelled

    // Check SD card first
    if (!lilka::fileutils.isSDAvailable()) {
        canvas->fillScreen(lilka::colors::Black);
        canvas->setTextColor(lilka::colors::Red);
        canvas->setFont(FONT_9x15);
        canvas->setCursor(16, 40);
        canvas->print(K_S_USB_DRIVE_NO_SD);
        canvas->setTextColor(lilka::colors::White);
        canvas->setCursor(16, 120);
        canvas->print(K_S_USB_DRIVE_PRESS_A_TO_EXIT);
        queueDraw();

        // Wait for button press
        while (true) {
            lilka::State state = lilka::controller.getState();
            if (state.a.justPressed || state.b.justPressed) {
                return;
            }
            vTaskDelay(50 / portTICK_PERIOD_MS);
        }
    }

    canvas->fillScreen(lilka::colors::Black);
    canvas->setTextColor(lilka::colors::White);
    canvas->setFont(FONT_9x15);
    canvas->setCursor(16, 40);
    canvas->print(K_S_USB_DRIVE_INITIALIZING);
    canvas->setTextColor(lilka::colors::Light_gray);
    canvas->setFont(FONT_6x13);
    canvas->setCursor(16, 70);
    canvas->print(K_S_USB_DRIVE_CONNECT_USB);
    queueDraw();

    // Try to initialize USB MSC
    mscInitialized = initUSBMSC();

    if (!mscInitialized) {
        // Show error - SD card is OK but USB init failed
        canvas->fillScreen(lilka::colors::Black);
        canvas->setTextColor(lilka::colors::Red);
        canvas->setFont(FONT_9x15);
        canvas->setCursor(16, 40);
        canvas->print(K_S_USB_DRIVE_INIT_ERROR);
        canvas->setTextColor(lilka::colors::White);
        canvas->setCursor(16, 120);
        canvas->print(K_S_USB_DRIVE_PRESS_A_TO_EXIT);
        queueDraw();

        // Wait for button press
        while (true) {
            lilka::State state = lilka::controller.getState();
            if (state.a.justPressed || state.b.justPressed) {
                return;
            }
            vTaskDelay(50 / portTICK_PERIOD_MS);
        }
    }

    // Show success screen with instructions
    while (true) {
        canvas->fillScreen(lilka::colors::Black);

        // Title
        canvas->setTextColor(lilka::colors::Jasmine);
        canvas->setFont(FONT_9x15);
        canvas->setCursor(16, 30);
        canvas->print(K_S_USB_DRIVE_TITLE);

        // USB icon (simple representation)
        int centerX = canvas->width() / 2;
        int iconY = 60;
        canvas->fillRoundRect(centerX - 20, iconY, 40, 50, 5, lilka::colors::Dim_gray);
        canvas->fillRect(centerX - 15, iconY + 5, 30, 20, lilka::colors::White);
        canvas->fillRect(centerX - 5, iconY + 50, 10, 15, lilka::colors::Dim_gray);

        // Status - show different message if ejected
        if (isDriveEjected()) {
            canvas->setTextColor(lilka::colors::Arylide_yellow);
            canvas->setCursor(16, 140);
            canvas->print(K_S_USB_DRIVE_EJECTED);
        } else {
            canvas->setTextColor(lilka::colors::Mint);
            canvas->setCursor(16, 140);
            canvas->print(K_S_USB_DRIVE_CONNECTED);
        }

        // Instructions
        canvas->setTextColor(lilka::colors::Light_gray);
        canvas->setFont(FONT_6x13);
        canvas->setCursor(16, 170);
        canvas->print(K_S_USB_DRIVE_PC_INSTRUCTION);

        canvas->setCursor(16, 185);
        canvas->print(K_S_USB_DRIVE_SAFE_EJECT);

        // Exit instruction
        canvas->setTextColor(lilka::colors::Arylide_yellow);
        canvas->setCursor(16, 205);
        canvas->print(K_S_USB_DRIVE_PRESS_A_TO_EXIT);

        queueDraw();

        // Check for exit button with delay to prevent flickering
        vTaskDelay(50 / portTICK_PERIOD_MS);
        lilka::State state = lilka::controller.getState();
        if (state.a.justPressed) {
            // Warn if not safely ejected
            if (!isDriveEjected()) {
                canvas->fillScreen(lilka::colors::Black);
                canvas->setTextColor(lilka::colors::Red);
                canvas->setFont(FONT_9x15);
                canvas->setCursor(16, 60);
                canvas->print(K_S_USB_DRIVE_NOT_EJECTED);
                canvas->setTextColor(lilka::colors::White);
                canvas->setFont(FONT_6x13);
                canvas->setCursor(16, 100);
                canvas->print(K_S_USB_DRIVE_EJECT_WARNING);
                canvas->setTextColor(lilka::colors::Arylide_yellow);
                canvas->setCursor(16, 140);
                canvas->print(K_S_USB_DRIVE_PRESS_START_CONTINUE);
                canvas->setCursor(16, 160);
                canvas->print(K_S_USB_DRIVE_PRESS_B_CANCEL);
                queueDraw();

                // Wait for confirmation
                bool cancelled = false;
                while (true) {
                    lilka::State confirmState = lilka::controller.getState();
                    if (confirmState.start.justPressed) {
                        break; // Continue with exit
                    }
                    if (confirmState.b.justPressed) {
                        cancelled = true;
                        break; // Cancel - go back to main loop
                    }
                    vTaskDelay(50 / portTICK_PERIOD_MS);
                }

                if (cancelled) {
                    continue; // Cancel - go back to main screen
                }
            }

            // Show reboot message - USB stack changes require reboot
            canvas->fillScreen(lilka::colors::Black);
            canvas->setTextColor(lilka::colors::Arylide_yellow);
            canvas->setFont(FONT_9x15);
            canvas->setCursor(16, 80);
            canvas->print(K_S_USB_DRIVE_DISCONNECTING);
            canvas->setTextColor(lilka::colors::White);
            canvas->setFont(FONT_6x13);
            canvas->setCursor(16, 120);
            canvas->print(K_S_USB_DRIVE_REBOOT_REQUIRED);
            queueDraw();

            deinitUSBMSC();
            vTaskDelay(2000 / portTICK_PERIOD_MS);

            // Reboot the device
            ESP.restart();
            return;
        }

        vTaskDelay(100 / portTICK_PERIOD_MS);
    }
}

void USBDriveApp::onExit() {
    deinitUSBMSC();
}
