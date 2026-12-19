# SPDX-License-Identifier: MIT
# Copyright (c) 2026 pico-zxspectrum contributors
#
# nextdemo: shows what nextlib does. Every picture is drawn here, by the program.
# The tape has this program, then the library (CODE "nextlib").
# Lines 9900 on are the DEF FN lines of nextlib.bas. @name@ is an address of the library.
1 REM nextdemo - the screen modes of the ZX Spectrum Next from BASIC with nextlib
2 CLEAR @nl_base@-1: LOAD "nextlib" CODE : RANDOMIZE USR @v_setup@
3 REM fast: 28 MHz on a Next, as fast as it goes here
4 LET v=FN n(7): LET v=v-4*INT (v/4): RANDOMIZE FN x(7,3)
10 REM ---- the standard screen
20 BORDER 0: LET z=FN m(0,0): RANDOMIZE FN c(7)
30 FOR i=0 TO 7: RANDOMIZE FN r(i*32,176,32,16,i): NEXT i
40 FOR i=0 TO 120 STEP 8: RANDOMIZE FN l(0,i,i*2,168,1): RANDOMIZE FN l(255,i,255-i*2,168,2): NEXT i
50 PRINT #4; AT 2,8; INK 0; PAPER 6;" n e x t d e m o "; AT 4,6; PAPER 7;"FN p, FN l, FN r and"; AT 5,6;"PRINT #4 in every mode"
60 GO SUB 9000
100 REM ---- Timex hi-colour: a colour for every 8 x 1 pixels
110 RANDOMIZE FN m(1,0)
120 FOR y=0 TO 191: RANDOMIZE FN r(0,y,256,1,1+y-7*INT (y/7)): NEXT y
130 FOR y=48 TO 143 STEP 2: RANDOMIZE FN r(64,y,128,2,8): NEXT y
140 PRINT #4; AT 9,9; INK 7; PAPER 0;" Hi-colour "; AT 11,9;"8x1 colour cells"; AT 13,9; INK 6; PAPER 2;" no attribute "; AT 14,9;" clash here!  "
150 GO SUB 9000
200 REM ---- Timex hi-res: 512 x 192 in two colours
210 RANDOMIZE FN m(2,5)
220 FOR i=0 TO 511 STEP 8: RANDOMIZE FN l(256,191,i,16,1): NEXT i
230 PRINT #4; AT 0,0;"Hi-res: 512 x 192 pixels and 64 columns of text, ink 5 (paper 2)"
240 GO SUB 9000
300 REM ---- LoRes: 128 x 96, 256 colours
310 RANDOMIZE FN m(3,0)
320 FOR y=0 TO 95 STEP 4: FOR x=16 TO 127 STEP 8: RANDOMIZE FN r(x,y,8,4,32*INT (x/16)+4*INT (y/12)+2): NEXT x: NEXT y
330 PRINT #4; AT 5,3; INK 255; PAPER 0;"LoRes"; AT 6,1;"256 colours"
340 GO SUB 9000
400 REM ---- Radastan: 128 x 96, 16 colours, then palette changes
410 RANDOMIZE FN m(4,0)
420 FOR i=0 TO 15: RANDOMIZE FN r(i*4,i*3,128-i*8,96-i*6,i): NEXT i
430 PRINT #4; AT 0,0; INK 15; PAPER 0;"Radastan"
440 RANDOMIZE FN q(0,0): FOR t=0 TO 15: FOR i=1 TO 15: LET m=i+t-8*INT ((i+t)/8): RANDOMIZE FN k(i,32*m+4*(7-m)+2): NEXT i: NEXT t
450 GO SUB 9000
460 RANDOMIZE USR @v_setup@: REM the set-up again: the palettes as they were
500 REM ---- Layer 2: 256 x 192, 256 colours, a scene
510 RANDOMIZE FN m(5,0): RANDOMIZE FN q(1,0)
520 FOR b=0 TO 17: RANDOMIZE FN k(16+b,2+4*INT (b/3)): RANDOMIZE FN r(0,b*8,256,8,16+b): NEXT b
530 FOR d=-20 TO 20: LET w=SQR (400-d*d): RANDOMIZE FN r(180-w,60+d,2*w+1,1,252): NEXT d
540 FOR x=0 TO 255 STEP 2: LET h=104+12*SIN (x/20)+8*SIN (x/7): RANDOMIZE FN r(x,h,2,140-h,20+32*INT (h/40)): NEXT x
550 RANDOMIZE FN r(0,140,256,52,104): FOR y=144 TO 188 STEP 8: RANDOMIZE FN l(0,y,255,y,136): NEXT y
560 PRINT #4; AT 22,1; INK 255; PAPER 227;"Layer 2: 256 colours, scroll"
570 FOR x=0 TO 255 STEP 4: RANDOMIZE FN s(x,0): NEXT x: RANDOMIZE FN s(0,0)
580 REM the sunset: only the palette changes
590 FOR t=1 TO 7: FOR b=0 TO 17: LET g=INT (b/3)-t: IF g<0 THEN LET g=0
600 RANDOMIZE FN k(16+b,32*INT (t*b/17)+4*g+(3-INT (t/3))): NEXT b: NEXT t
610 RANDOMIZE FN w(32,223,24,167): PRINT #4; AT 4,5; INK 255; PAPER 0;" a clip window ": PAUSE 100: RANDOMIZE FN w(0,255,0,191)
620 GO SUB 9000
700 REM ---- ULAplus: 64 colours for the attributes
710 RANDOMIZE FN m(0,0): RANDOMIZE FN c(0): RANDOMIZE FN u(1): RANDOMIZE FN q(0,0)
720 FOR c=0 TO 3: FOR p=0 TO 7: RANDOMIZE FN k(200+16*c+p,32*p+8*c+1): NEXT p: NEXT c: RANDOMIZE FN k(192,255)
730 FOR c=0 TO 3: FOR r=0 TO 3: FOR p=0 TO 7: PRINT #4; AT 4+c*5+r,p*4; FLASH INT (c/2); BRIGHT c-2*INT (c/2); PAPER p;"    ": NEXT p: NEXT r: NEXT c
740 PRINT #4; AT 1,4; INK 0; PAPER 7; FLASH 0; BRIGHT 0;"ULAplus: 32 papers here"
750 GO SUB 9000
800 REM ---- what this machine has
810 RANDOMIZE FN m(0,0): RANDOMIZE FN c(56): RANDOMIZE FN x(7,v)
820 LET i=FN n(0): LET r=FN n(1)
830 PRINT #4; AT 0,0; INK 1; PAPER 5;"  What this machine has         "
840 PRINT #4; AT 2,0; INK 0; PAPER 7;"Machine id ";i;: IF i=8 THEN PRINT #4;" (an emulator)";
850 IF i=10 THEN PRINT #4;" (a ZX Spectrum Next)";
860 PRINT #4'"Core ";INT (r/16);".";r-16*INT (r/16);".";FN n(14)
870 PRINT #4'"BASIC ";: IF PEEK 23611-32*INT (PEEK 23611/32)>=16 THEN PRINT #4;"128": GO TO 890
880 PRINT #4;"48"
890 PRINT #4'"Free for BASIC ";PEEK 23730+256*PEEK 23731-PEEK 23653-256*PEEK 23654;" bytes"
900 PRINT #4'"Speed register 7: ";FN n(7)
910 PRINT #4''"Modes: standard, Timex hi-colour"'"and hi-res, LoRes, Radastan,"'"Layer 2, ULAplus, Next palettes"
920 PRINT #4''"Layer 2 is in the 16K banks ";FN n(18);" to ";FN n(18)+2
930 PRINT #4''"LIST to see how it is done."'"nextlib.txt tells every call."
940 GO SUB 9000
950 RANDOMIZE FN m(0,0): RANDOMIZE USR @v_finish@: BORDER 7: CLS : PRINT "nextdemo has ended."'"The memory is as it was. For the"'"calls again: RANDOMIZE USR @v_setup@": STOP
9000 REM ---- wait 5 seconds or for a key
9010 IF INKEY$<>"" THEN GO TO 9010
9020 PAUSE 250: RETURN
