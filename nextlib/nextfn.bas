# SPDX-License-Identifier: MIT
# Copyright (c) 2026 pico-zxspectrum contributors
#
# The DEF FN lines of the calls of nextlib, in the tapes nextlib and nextdemo.
# @name@ is the address of name in nextlib.asm (tools/zxtap.py puts it in). See nextlib.txt.
9900 REM nextlib: the calls
9901 DEF FN m(n,i)=USR @v_mode@
9902 DEF FN c(c)=USR @v_cls@
9903 DEF FN p(x,y,c)=USR @v_plot@
9904 DEF FN l(a,b,x,y,c)=USR @v_line@
9905 DEF FN r(x,y,w,h,c)=USR @v_rect@
9906 DEF FN k(i,c)=USR @v_pal8@
9907 DEF FN j(i,c)=USR @v_pal9@
9908 DEF FN q(w,s)=USR @v_palsel@
9909 DEF FN u(n)=USR @v_ulap@
9910 DEF FN o(n)=USR @v_order@
9911 DEF FN s(x,y)=USR @v_scroll@
9912 DEF FN w(a,b,c,d)=USR @v_clip@
9913 DEF FN g(n)=USR @v_window@
9914 DEF FN n(r)=USR @v_rdreg@
9915 DEF FN x(r,v)=USR @v_wrreg@
