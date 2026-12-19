# SPDX-License-Identifier: MIT
# Copyright (c) 2026 pico-zxspectrum contributors
#
# The tapes that are built into the firmware (see src/ZxSpectrumBuiltinTapes.h): their bytes and
# their table go into zx_builtin_tapes.h in the build folder.
#
#   nextlib.tap   the machine code library of nextlib/nextlib.asm, after its BASIC loader: the
#                 DEF FN lines nextlib/nextfn.bas and the lines of nextlib/nextlib.bas
#   nextdemo.tap  the demo nextlib/nextdemo.bas with nextfn.bas, then the library
#
# They are made from the source here with tools/zxasm.py (a Z80 assembler) and tools/zxtap.py
# (BASIC and .tap files), which need Python 3. CMake makes them when it runs, and runs again
# when one of these files has changed.
#
# More tapes: ZX_BUILTIN_TAPES_EXTRA is a list of .tap files to build in as well. The name of a
# file is what LOAD finds it by: LOAD "game" finds game.tap. 1 to 10 small letters, digits or _.
# With -DZX_BUILTIN_TAPES=OFF no tapes are built in.

set(ZX_BUILTIN_TAPES_ROOT "${CMAKE_CURRENT_LIST_DIR}")

function(zx_builtin_tapes_header dir)
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
  set(src "${ZX_BUILTIN_TAPES_ROOT}/nextlib")
  set(tools "${ZX_BUILTIN_TAPES_ROOT}/tools")
  set(deps
    "${src}/nextlib.asm" "${src}/nextfn.bas" "${src}/nextlib.bas" "${src}/nextdemo.bas"
    "${tools}/zxasm.py" "${tools}/zxtap.py")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${deps} ${ZX_BUILTIN_TAPES_EXTRA})
  file(MAKE_DIRECTORY "${dir}")
  # The library, at the address of its ORG
  execute_process(
    COMMAND "${Python3_EXECUTABLE}" "${tools}/zxasm.py" "${src}/nextlib.asm"
      -o "${dir}/nextlib.bin" -l "${dir}/nextlib.lst" -s "${dir}/nextlib.sym"
    RESULT_VARIABLE r)
  if (NOT r EQUAL 0)
    message(FATAL_ERROR "nextlib.asm does not assemble")
  endif()
  # The loader starts at its line 9990, the demo at line 1
  execute_process(
    COMMAND "${Python3_EXECUTABLE}" "${tools}/zxtap.py" tap -o "${dir}/nextlib.tap" -s "${dir}/nextlib.sym"
      "basic:${src}/nextfn.bas+${src}/nextlib.bas:nextlib:9990" "code:${dir}/nextlib.bin:nextlib:nl_base"
    RESULT_VARIABLE r)
  if (NOT r EQUAL 0)
    message(FATAL_ERROR "nextlib.tap cannot be made")
  endif()
  execute_process(
    COMMAND "${Python3_EXECUTABLE}" "${tools}/zxtap.py" tap -o "${dir}/nextdemo.tap" -s "${dir}/nextlib.sym"
      "basic:${src}/nextdemo.bas+${src}/nextfn.bas:nextdemo:1" "code:${dir}/nextlib.bin:nextlib:nl_base"
    RESULT_VARIABLE r)
  if (NOT r EQUAL 0)
    message(FATAL_ERROR "nextdemo.tap cannot be made")
  endif()
  execute_process(
    COMMAND "${Python3_EXECUTABLE}" "${tools}/zxtap.py" header -o "${dir}/zx_builtin_tapes.h"
      "${dir}/nextlib.tap" "${dir}/nextdemo.tap" ${ZX_BUILTIN_TAPES_EXTRA}
    RESULT_VARIABLE r)
  if (NOT r EQUAL 0)
    message(FATAL_ERROR "zx_builtin_tapes.h cannot be made")
  endif()
  file(SIZE "${dir}/nextlib.bin" size)
  message("Built in tapes: nextlib (${size} bytes of code), nextdemo ${ZX_BUILTIN_TAPES_EXTRA}")
endfunction()
