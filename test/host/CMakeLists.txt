# Host (PC) unit tests for the portable parts of the emulator.
#
#   cmake -S test/host -B build/host
#   make -C build/host
#   (cd build/host && ctest --output-on-failure --timeout 60)
#
cmake_minimum_required(VERSION 3.12)

project(pico-zxspectrum-host-tests C CXX)

set(CMAKE_CXX_STANDARD 17)
add_compile_options(-Wall -g -fsanitize=address,undefined)
add_link_options(-fsanitize=address,undefined)

get_filename_component(PICO_FOLDER ${CMAKE_CURRENT_LIST_DIR}/../../.. ABSOLUTE)
get_filename_component(PICO_PROJECT_FOLDER ${CMAKE_CURRENT_LIST_DIR}/../.. ABSOLUTE)

include(CTest)

add_library(Unity STATIC ${PICO_FOLDER}/Unity/src/unity.c)
target_include_directories(Unity PUBLIC ${PICO_FOLDER}/Unity/src)

file(GLOB PULSE_PROC_SRC ${PICO_PROJECT_FOLDER}/src/PulseProc*.cpp)

set(HOST_TEST_INCLUDES
  ${CMAKE_CURRENT_LIST_DIR}
  ${CMAKE_CURRENT_LIST_DIR}/stub
  ${PICO_PROJECT_FOLDER}/src
  ${PICO_FOLDER}/pico-emu-utils/src
)

foreach(target
  pulse_proc
  ay
  ulaplus
  nextreg
  mmu
  tape
  builtin
  fruitjam_pad
  keyboard
  stats
  send
)
  add_executable(${target}_tests
    ${PULSE_PROC_SRC}
    ${PICO_FOLDER}/pico-emu-utils/src/InputStream.cpp
    test_${target}.cpp
  )
  target_include_directories(${target}_tests PRIVATE ${HOST_TEST_INCLUDES})
  target_link_libraries(${target}_tests Unity)
  add_test(NAME ${target}_suite COMMAND ${target}_tests)
  set_tests_properties(${target}_suite PROPERTIES TIMEOUT 300)
endforeach()

target_sources(keyboard_tests PRIVATE ${PICO_PROJECT_FOLDER}/src/ZxSpectrumJoystick.cpp)

# Other USB sticks: the joystick code of pico-hid-host (with patches/pico-hid-host-fruitjam.patch) as
# the Fruit Jam images build it, with a stand-in for TinyUSB
target_sources(fruitjam_pad_tests PRIVATE
  ${PICO_FOLDER}/pico-hid-host/src/hid_host_joy.c
  ${PICO_FOLDER}/pico-hid-host/src/hid_host_common.c
  ${PICO_FOLDER}/pico-hid-host/src/hid_host_utils.c
  ${PICO_FOLDER}/pico-hid-host/src/hid_rip.c
  ${PICO_FOLDER}/pico-hid-host/src/hid_ri.c
  ${PICO_PROJECT_FOLDER}/src/ZxSpectrumHidJoystick.cpp
  ${PICO_PROJECT_FOLDER}/src/ZxSpectrumJoystick.cpp
)
target_include_directories(fruitjam_pad_tests PRIVATE ${PICO_FOLDER}/pico-hid-host/src)
target_compile_definitions(fruitjam_pad_tests PRIVATE HID_JOY_FIRST_XY=1 _UNITY_TEST_)
# (its printf formats are for the 32 bit ARM compiler)
target_compile_options(fruitjam_pad_tests PRIVATE -Wno-format)

# The settings file of the Next image (copied, so that they take their headers from stub_settings and not from
# the folder they are in)
foreach(f ZxSpectrumSettings.cpp ZxSpectrumSettings.h ZxSpectrumFileSettings.cpp ZxSpectrumFileSettings.h)
  configure_file(${PICO_PROJECT_FOLDER}/src/${f} ${CMAKE_CURRENT_BINARY_DIR}/settings/${f} COPYONLY)
endforeach()
add_executable(settings_tests test_settings.cpp ${CMAKE_CURRENT_BINARY_DIR}/settings/ZxSpectrumSettings.cpp
  ${CMAKE_CURRENT_BINARY_DIR}/settings/ZxSpectrumFileSettings.cpp ${PICO_PROJECT_FOLDER}/src/ZxSpectrumJoystick.cpp)
target_include_directories(settings_tests PRIVATE ${CMAKE_CURRENT_LIST_DIR}/stub_settings ${CMAKE_CURRENT_BINARY_DIR}/settings
  ${HOST_TEST_INCLUDES} ${PICO_PROJECT_FOLDER}/src/fruitjam)
target_compile_definitions(settings_tests PRIVATE ZX_SPECTRUM_NEXT=1)
# (enums of one byte, as the ARM compiler has them: the file is the struct)
target_compile_options(settings_tests PRIVATE -fshort-enums)
target_link_libraries(settings_tests Unity)
add_test(NAME settings_suite COMMAND settings_tests)

target_include_directories(send_tests PRIVATE ${PICO_PROJECT_FOLDER}/src/fruitjam)

target_sources(stats_tests PRIVATE ${PICO_PROJECT_FOLDER}/src/ZxStatsLine.cpp)
target_include_directories(stats_tests PRIVATE ${PICO_FOLDER}/pico-dvi-menu/src)

# The renderer for the HSTX as the Next image has it, with a display of the test: the statistics line on it.
# (copied, so that it takes its headers from stub_hstx and not from the folder it is in)
foreach(f ZxHstxRenderLoop.cpp ZxHstxRenderLoop.h)
  configure_file(${PICO_PROJECT_FOLDER}/src/${f} ${CMAKE_CURRENT_BINARY_DIR}/hstx/${f} COPYONLY)
endforeach()
add_executable(hstx_text_tests test_hstx_text.cpp ${CMAKE_CURRENT_BINARY_DIR}/hstx/ZxHstxRenderLoop.cpp ${PICO_PROJECT_FOLDER}/src/ZxStatsLine.cpp)
target_include_directories(hstx_text_tests PRIVATE ${CMAKE_CURRENT_LIST_DIR}/stub_hstx ${CMAKE_CURRENT_BINARY_DIR}/hstx ${HOST_TEST_INCLUDES}
  ${PICO_PROJECT_FOLDER}/src/fruitjam ${PICO_FOLDER}/pico-dvi-menu/src)
target_compile_definitions(hstx_text_tests PRIVATE ZX_SPECTRUM_NEXT=1 ZX_NEXT_RAM_PAGES=1 ZX_NEXT_OUT_RGB565=1 ZX_NEXT_OUT_PAD=20 ZX_HSTX_OVERLAY=1)
target_link_libraries(hstx_text_tests Unity)
add_test(NAME hstx_text_suite COMMAND hstx_text_tests)

# The built in tapes, made as the firmware build makes them
include(${PICO_PROJECT_FOLDER}/builtin_tapes.cmake)
zx_builtin_tapes_header(${CMAKE_CURRENT_BINARY_DIR}/builtin_tapes)
target_sources(builtin_tests PRIVATE ${PICO_PROJECT_FOLDER}/src/ZxSpectrumBuiltinTapes.cpp)
target_include_directories(builtin_tests PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/builtin_tapes)
target_compile_definitions(builtin_tests PRIVATE ZX_SPECTRUM_BUILTIN_TAPES)

target_sources(ulaplus_tests PRIVATE ${PICO_PROJECT_FOLDER}/src/ZxSpectrumPrepareScanvideoScanline.cpp)
target_sources(nextreg_tests PRIVATE ${PICO_PROJECT_FOLDER}/src/ZxSpectrumPrepareScanvideoScanline.cpp)

# The Jam tier (ZX Spectrum Next), built with ZX_SPECTRUM_NEXT=1 apart from the suites above
set(NEXT_SRC
  ${PICO_FOLDER}/Z80/sources/Z80.c
  ${PICO_PROJECT_FOLDER}/src/ZxSpectrum.cpp
  ${PICO_PROJECT_FOLDER}/src/ZxSpectrumJoystick.cpp
  ${PICO_PROJECT_FOLDER}/src/ZxSpectrumNext.cpp
  ${PICO_PROJECT_FOLDER}/src/ZxSpectrumNex.cpp
  ${PICO_PROJECT_FOLDER}/src/ZxNextLine.cpp
  ${PICO_PROJECT_FOLDER}/src/ZxNextLineRare.cpp
  ${PICO_PROJECT_FOLDER}/src/ZxNextSprites.cpp
  ${PICO_PROJECT_FOLDER}/src/ZxNextTilemap.cpp
  ${PICO_PROJECT_FOLDER}/src/ZxNextDma.cpp
  ${PULSE_PROC_SRC}
  ${PICO_FOLDER}/pico-emu-utils/src/InputStream.cpp
  ${PICO_FOLDER}/pico-emu-utils/src/OutputStream.cpp
  ${PICO_FOLDER}/pico-emu-utils/src/SizingOutputStream.cpp
)
add_executable(next_tests ${NEXT_SRC} test_next.cpp)
# The Jam tier finds the built in tapes as the Pico 1 tier does
target_sources(next_tests PRIVATE ${PICO_PROJECT_FOLDER}/src/ZxSpectrumBuiltinTapes.cpp)
target_include_directories(next_tests PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/builtin_tapes)
target_include_directories(next_tests PRIVATE ${HOST_TEST_INCLUDES} ${PICO_FOLDER}/Z80/API ${PICO_FOLDER}/Zeta/API)
target_compile_definitions(next_tests PRIVATE ZX_SPECTRUM_NEXT=1 ZX_SPECTRUM_BUILTIN_TAPES Z80_STATIC Z80_WITH_Q Z80_WITH_ZILOG_NMOS_LD_A_IR_BUG)
target_link_libraries(next_tests Unity)
add_test(NAME next_suite COMMAND next_tests)
set_tests_properties(next_suite PROPERTIES TIMEOUT 120)
