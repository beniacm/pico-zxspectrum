// Minimal host stand-in for the Pico SDK header, enough to unit test portable code
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/types.h>

#define __not_in_flash_func(f) f
#define __noinline __attribute__((noinline))
#define __mul_instruction(a, b) ((a) * (b))
#ifndef MAX
#define MAX(a, b) ((a)>(b)?(a):(b))
#endif
#ifndef MIN
#define MIN(a, b) ((b)>(a)?(a):(b))
#endif
