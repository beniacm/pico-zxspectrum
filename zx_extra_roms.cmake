# SPDX-License-Identifier: MIT
# Copyright (c) 2026 pico-zxspectrum contributors
#
# More ROMs of 16K for the reset menu, built into the firmware from files that are not part of
# this project. ZX_EXTRA_ROMS is a list of entries "file|name|machine":
#   file     the path of a ROM file of exactly 16384 bytes, a ROM that runs on a 48K
#   name     the name in the menu, 1 to 18 characters without " and \
#   machine  48 for the 48K, 128 for the 128K with this ROM in place of its two ROMs
# for example
#   cmake -DZX_EXTRA_ROMS="/roms/a.rom|My ROM|48;/roms/a.rom|My ROM 128K|128" ...
# The same file can be in more than one entry, its bytes are there only once.
# The bytes and the table go into zx_extra_roms.h in the folder given, which is the build folder.
# Without ZX_EXTRA_ROMS nothing is made and the firmware has only the two machines.
#
# It is included by CMakeLists.txt and can be run on its own too:
#   cmake -DZX_EXTRA_ROMS=... -DZX_EXTRA_ROMS_DIR=folder -P zx_extra_roms.cmake

function(zx_extra_roms_header entries dir)
  set(files "")
  set(names "")
  set(bytes "")
  set(table "")
  set(count 0)
  foreach(entry IN LISTS entries)
    string(REPLACE "|" ";" fields "${entry}")
    list(LENGTH fields n)
    if (NOT n EQUAL 3)
      message(FATAL_ERROR "ZX_EXTRA_ROMS: '${entry}' is not file|name|machine")
    endif()
    list(GET fields 0 file)
    list(GET fields 1 name)
    list(GET fields 2 machine)
    if (NOT EXISTS "${file}" OR IS_DIRECTORY "${file}")
      message(FATAL_ERROR "ZX_EXTRA_ROMS: there is no file ${file}")
    endif()
    string(LENGTH "${name}" l)
    if (l LESS 1 OR l GREATER 18 OR name MATCHES "[\"\\\\]" OR NOT name MATCHES "^[ -~]+$")
      message(FATAL_ERROR "ZX_EXTRA_ROMS: the name '${name}' is not 1 to 18 characters of ASCII without \" and \\")
    endif()
    # A snapshot finds its ROM by the name
    list(FIND names "${name}" r)
    if (r GREATER_EQUAL 0)
      message(FATAL_ERROR "ZX_EXTRA_ROMS: the name '${name}' is there twice")
    endif()
    list(APPEND names "${name}")
    if (machine STREQUAL "48")
      set(type ZxSpectrumRom48k)
    elseif (machine STREQUAL "128")
      set(type ZxSpectrumRom128k)
    else()
      message(FATAL_ERROR "ZX_EXTRA_ROMS: the machine of '${name}' is '${machine}', not 48 or 128")
    endif()
    list(FIND files "${file}" r)
    if (r LESS 0)
      list(LENGTH files r)
      list(APPEND files "${file}")
      file(READ "${file}" hex HEX)
      string(LENGTH "${hex}" hl)
      if (NOT hl EQUAL 32768)
        message(FATAL_ERROR "ZX_EXTRA_ROMS: ${file} is not 16384 bytes long")
      endif()
      # 16 bytes to a line
      string(REGEX REPLACE "(................................)" "\\1\n" hex "${hex}")
      string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," hex "${hex}")
      string(APPEND bytes "static const uint8_t zx_extra_rom_${r}[16384] = {\n${hex}};\n")
    endif()
    string(APPEND table "  { \"${name}\", zx_extra_rom_${r}, ${type} },\n")
    math(EXPR count "${count} + 1")
  endforeach()
  if (count EQUAL 0)
    message(FATAL_ERROR "ZX_EXTRA_ROMS has no entries")
  endif()
  file(WRITE "${dir}/zx_extra_roms.h.new"
    "// Made by zx_extra_roms.cmake from ZX_EXTRA_ROMS. The ROMs are not part of this project.\n"
    "#pragma once\n"
    "#define ZX_SPECTRUM_EXTRA_ROM_COUNT ${count}\n"
    "${bytes}"
    "static const ZxSpectrumExtraRom zx_spectrum_extra_roms[ZX_SPECTRUM_EXTRA_ROM_COUNT] = {\n${table}};\n")
  # Only a change makes the code that includes it build again
  configure_file("${dir}/zx_extra_roms.h.new" "${dir}/zx_extra_roms.h" COPYONLY)
  file(REMOVE "${dir}/zx_extra_roms.h.new")
  message("Built in ROMs: ${count}")
endfunction()

if (CMAKE_SCRIPT_MODE_FILE)
  zx_extra_roms_header("${ZX_EXTRA_ROMS}" "${ZX_EXTRA_ROMS_DIR}")
endif()
