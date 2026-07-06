# Substitute the known-good factory bootloader for the arduino-esp32 prebuilt
# one, which boot-loops on this board's chip (ESP32-S3 QFN56 rev v0.2 with
# embedded AP_3v3 PSRAM).
#
# Dump the factory bootloader from the board once (in download mode):
#   pio pkg exec --package tool-esptoolpy -- esptool.py --port COM4 \
#       read_flash 0x0 0x8000 factory_bootloader.bin
# and keep factory_bootloader.bin in the project root. If the file is absent,
# uploads proceed with the stock bootloader (and will boot-loop).

import os
import shutil

Import("env")


def use_factory_bootloader(source, target, env):
    src = os.path.join(env["PROJECT_DIR"], "factory_bootloader.bin")
    dst = os.path.join(env.subst("$BUILD_DIR"), "bootloader.bin")
    if os.path.exists(src):
        shutil.copyfile(src, dst)
        print("*** Using factory bootloader from factory_bootloader.bin ***")
    else:
        print("*** WARNING: factory_bootloader.bin not found - stock bootloader will boot-loop on this board ***")


env.AddPreAction("upload", use_factory_bootloader)
