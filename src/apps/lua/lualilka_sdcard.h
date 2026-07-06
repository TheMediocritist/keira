#pragma once

#include <lua.hpp>
#include <Arduino.h>
#include <SD.h>

#ifdef KEIRA_MONO_DISPLAY
// This board's SD card is on SDMMC, not SPI. Route direct SD usage there.
// (Placed after all includes so <SD.h>'s own declarations are untouched.)
#    include <SD_MMC.h>
#    define SD SD_MMC
#endif

#define FILE_OBJECT "File"

int lualilka_sdcard_register(lua_State* L);
