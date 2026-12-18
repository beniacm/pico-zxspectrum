// Minimal host stand-in for the pico-extras header, enough to unit test the scanline code
#pragma once
#include <stdint.h>

struct scanvideo_scanline_buffer {
  uint32_t scanline_id;
  uint32_t *data;
  uint16_t data_used;
  uint16_t data_max;
  uint8_t status;
};

enum {
  SCANLINE_OK = 1
};
