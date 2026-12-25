# SPDX-License-Identifier: MIT
# Copyright (c) 2026 pico-zxspectrum contributors
# The boot chooser of the Fruit Jam (FruitJamChooser.c) with the partition table (pt.json)
add_executable(FruitJamChooser FruitJamChooser.c)
target_link_libraries(FruitJamChooser pico_stdlib pico_bootrom hardware_flash hardware_powman hardware_watchdog)
pico_enable_stdio_usb(FruitJamChooser 0)
pico_enable_stdio_uart(FruitJamChooser 0)
pico_embed_pt_in_binary(FruitJamChooser ${CMAKE_CURRENT_LIST_DIR}/pt.json)
# The boot ROM checks the hash and goes to BOOTSEL when the chooser is damaged
pico_hash_binary(FruitJamChooser)
# At its address in the flash, not into a partition
pico_set_uf2_family(FruitJamChooser "absolute")
pico_add_extra_outputs(FruitJamChooser)
