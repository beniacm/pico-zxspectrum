# SPDX-License-Identifier: MIT
# Copyright (c) 2026 pico-zxspectrum contributors
#
# The loader of nextlib, after the DEF FN lines of nextfn.bas: from line 9990, where it starts
# when it is loaded: CLEAR, LOAD "nextlib" CODE of the library and its set-up.
# @name@ is the address of name in nextlib.asm (tools/zxtap.py puts it in).
# Keep your own program below line 9900. See nextlib.txt.
9989 STOP
9990 CLEAR @nl_base@-1: LOAD "nextlib" CODE: RANDOMIZE USR @v_setup@
9991 PRINT "nextlib is ready: PRINT #4 and"'"FN m to FN x (lines 9900 on)."'"MERGE ""nextlib"" puts the lines"'"into your program."
9992 STOP
