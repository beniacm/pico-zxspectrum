#include "unity.h"
#include <vector>
#include <pico/stdlib.h>
#include "pico/scanvideo/composable_scanline.h"
#include "ZxSpectrumUlaPlus.h"
#include "ZxSpectrumPrepareScanvideoScanline.h"
#include "ZxSpectrumDisplay.h"

// The scanline code sets it for the menu, which has it in ZxSpectrum.cpp
volatile uint32_t zxSpectrumLayersLineCycles = 0;

void setUp(void) {}
void tearDown(void) {}

#define RGB_555(r, g, b) ((r) | ((g) << 6) | ((b) << 11))

// The standard colours, as in the table of the scanline code
static const uint16_t STD[16] = {
  RGB_555(0, 0, 0), RGB_555(0, 0, 20), RGB_555(20, 0, 0), RGB_555(20, 0, 20),
  RGB_555(0, 20, 0), RGB_555(0, 20, 20), RGB_555(20, 20, 0), RGB_555(20, 20, 20),
  RGB_555(0, 0, 0), RGB_555(0, 0, 31), RGB_555(31, 0, 0), RGB_555(31, 0, 31),
  RGB_555(0, 31, 0), RGB_555(0, 31, 31), RGB_555(31, 31, 0), RGB_555(31, 31, 31)
};

static uint8_t lastColour[64];
static uint32_t colourCalls;

static void colourSpy(uint32_t index, uint8_t grb) {
  lastColour[index] = grb;
  colourCalls++;
}

static void out(ZxSpectrumUlaPlus &u, uint8_t reg, uint8_t data) {
  u.writeReg(reg);
  u.writeData(data);
}

void test_ports_do_nothing_without_a_renderer(void) {
  ZxSpectrumUlaPlus u;
  TEST_ASSERT_FALSE(u.present());
  out(u, 64, 1);
  TEST_ASSERT_FALSE(u.on());
  TEST_ASSERT_EQUAL_HEX8(0xff, u.readData());
  out(u, 5, 0x1c);
  TEST_ASSERT_EQUAL_HEX8(0xff, u.readData());
  TEST_ASSERT_EQUAL_HEX8(0, u.colour(5));
  u.writeTimex(2);
  TEST_ASSERT_EQUAL_HEX8(0xff, u.readTimex());
  u.writeReg(64 + 2);
  TEST_ASSERT_EQUAL_HEX16(0, u.video());
  u.reset();
  TEST_ASSERT_EQUAL_HEX16(0, u.video());
}

void test_mode_group_switches_on_and_off(void) {
  ZxSpectrumUlaPlus u;
  u.colourHandler(colourSpy);
  TEST_ASSERT_TRUE(u.present());
  TEST_ASSERT_FALSE(u.on());
  out(u, 64, 1);
  TEST_ASSERT_TRUE(u.on());
  TEST_ASSERT_EQUAL_HEX16(ZX_SPECTRUM_VIDEO_ULAPLUS, u.video());
  TEST_ASSERT_EQUAL_HEX8(1, u.readData());
  out(u, 64, 0);
  TEST_ASSERT_FALSE(u.on());
  TEST_ASSERT_EQUAL_HEX16(0, u.video());
  TEST_ASSERT_EQUAL_HEX8(0, u.readData());
  // Only bit 0 counts, the grayscale bit is not implemented and reads back as 0
  out(u, 64, 0xfe);
  TEST_ASSERT_FALSE(u.on());
  out(u, 64, 0x03);
  TEST_ASSERT_TRUE(u.on());
  TEST_ASSERT_EQUAL_HEX8(1, u.readData());
  // A palette write does not change the mode
  out(u, 0, 0);
  TEST_ASSERT_TRUE(u.on());
}

void test_palette_group_writes_and_reads_entries(void) {
  ZxSpectrumUlaPlus u;
  u.colourHandler(colourSpy);
  for (uint32_t i = 0; i < 64; ++i) out(u, i, 0xff - (i * 3));
  for (uint32_t i = 0; i < 64; ++i) {
    u.writeReg(i);
    TEST_ASSERT_EQUAL_HEX8(0xff - (i * 3), u.readData());
    TEST_ASSERT_EQUAL_HEX8(0xff - (i * 3), u.colour(i));
    TEST_ASSERT_EQUAL_HEX8(0xff - (i * 3), lastColour[i]);
  }
  TEST_ASSERT_EQUAL_HEX16(0, u.video());
  // Several writes to the data port go to the same entry
  u.writeReg(63);
  u.writeData(0x12);
  u.writeData(0x34);
  TEST_ASSERT_EQUAL_HEX8(0x34, u.colour(63));
  TEST_ASSERT_EQUAL_HEX8(0x34, lastColour[63]);
  TEST_ASSERT_EQUAL_HEX8(0xff - (62 * 3), u.colour(62));
  // Groups 2 and 3 are not defined
  colourCalls = 0;
  out(u, 0x80 + 7, 0x55);
  out(u, 0xc0 + 7, 0x55);
  TEST_ASSERT_EQUAL(0, colourCalls);
  TEST_ASSERT_EQUAL_HEX8(0xff, u.readData());
  TEST_ASSERT_EQUAL_HEX8(0xff - (7 * 3), u.colour(7));
  TEST_ASSERT_EQUAL_HEX16(0, u.video());
}

void test_reset_switches_off_and_clears(void) {
  ZxSpectrumUlaPlus u;
  u.colourHandler(colourSpy);
  for (uint32_t i = 0; i < 64; ++i) out(u, i, 0xff);
  out(u, 64, 1);
  u.writeTimex(2);
  TEST_ASSERT_EQUAL_HEX16(ZX_SPECTRUM_VIDEO_ULAPLUS | ZX_SPECTRUM_VIDEO_HICOLOUR, u.video());
  u.reset();
  TEST_ASSERT_EQUAL_HEX16(0, u.video());
  TEST_ASSERT_FALSE(u.on());
  TEST_ASSERT_EQUAL_HEX8(0xff, u.readTimex());
  for (uint32_t i = 0; i < 64; ++i) {
    TEST_ASSERT_EQUAL_HEX8(0, u.colour(i));
    TEST_ASSERT_EQUAL_HEX8(0, lastColour[i]);
  }
  // The register is back at palette entry 0
  TEST_ASSERT_EQUAL_HEX8(0, u.readData());
  u.writeData(0x1c);
  TEST_ASSERT_EQUAL_HEX8(0x1c, u.colour(0));
  // and the mode group selects the screen mode again
  u.writeReg(64 + 2);
  TEST_ASSERT_EQUAL_HEX16(ZX_SPECTRUM_VIDEO_HICOLOUR | ZX_SPECTRUM_VIDEO_PAGE, u.video());
}

void test_timex_port_selects_the_screen_mode(void) {
  ZxSpectrumUlaPlus u;
  u.colourHandler(colourSpy);
  // Reads as before until it is written
  TEST_ASSERT_EQUAL_HEX8(0xff, u.readTimex());
  u.writeTimex(1);
  TEST_ASSERT_EQUAL_HEX16(ZX_SPECTRUM_VIDEO_SCREEN1, u.video());
  TEST_ASSERT_EQUAL_HEX8(1, u.readTimex());
  u.writeTimex(2);
  TEST_ASSERT_EQUAL_HEX16(ZX_SPECTRUM_VIDEO_HICOLOUR, u.video());
  u.writeTimex(0);
  TEST_ASSERT_EQUAL_HEX16(0, u.video());
  TEST_ASSERT_EQUAL_HEX8(0, u.readTimex());
  // Only bits 0-2 are the screen mode, all of the byte reads back
  u.writeTimex(0xf8 | 2);
  TEST_ASSERT_EQUAL_HEX16(ZX_SPECTRUM_VIDEO_HICOLOUR, u.video());
  TEST_ASSERT_EQUAL_HEX8(0xfa, u.readTimex());
  // Hi-res, with its ink colour in bits 3-5
  u.writeTimex(6);
  TEST_ASSERT_EQUAL_HEX16(ZX_SPECTRUM_VIDEO_HIRES | ZX_SPECTRUM_VIDEO_EXT, u.video());
  TEST_ASSERT_EQUAL(0, ZX_SPECTRUM_VIDEO_HIRES_INK(u.video()));
  u.writeTimex(0xc0 | (5 << 3) | 6);
  TEST_ASSERT_EQUAL_HEX16(ZX_SPECTRUM_VIDEO_HIRES | ZX_SPECTRUM_VIDEO_EXT | (5 << 3), u.video());
  TEST_ASSERT_EQUAL(5, ZX_SPECTRUM_VIDEO_HIRES_INK(u.video()));
  TEST_ASSERT_EQUAL_HEX8(0xee, u.readTimex());
  // The three bits of the screen mode each have their meaning, also where the mode has no name
  for (uint8_t m = 0; m < 8; ++m) {
    u.writeTimex((7 << 3) | m);
    // The ink colour is only there in hi-res, so that the standard screen is always 0
    TEST_ASSERT_EQUAL_HEX16(m & 4 ? (7 << 3) | m : m, u.video());
    TEST_ASSERT_EQUAL_HEX8((7 << 3) | m, u.readTimex());
  }
  TEST_ASSERT_EQUAL(1, ZX_SPECTRUM_VIDEO_SCREEN1);
  TEST_ASSERT_EQUAL(2, ZX_SPECTRUM_VIDEO_EXT);
  TEST_ASSERT_EQUAL(4, ZX_SPECTRUM_VIDEO_HIRES);
  // The palette is switched on and off without a change of the screen mode
  u.writeTimex(2);
  out(u, 64, 1);
  TEST_ASSERT_EQUAL_HEX16(ZX_SPECTRUM_VIDEO_ULAPLUS | ZX_SPECTRUM_VIDEO_HICOLOUR, u.video());
  TEST_ASSERT_TRUE(u.on());
  u.writeTimex(1);
  TEST_ASSERT_EQUAL_HEX16(ZX_SPECTRUM_VIDEO_ULAPLUS | ZX_SPECTRUM_VIDEO_SCREEN1, u.video());
  out(u, 64, 0);
  TEST_ASSERT_EQUAL_HEX16(ZX_SPECTRUM_VIDEO_SCREEN1, u.video());
  // Once port 0xFF is written the mode group does not select the screen mode
  u.writeReg(64 + 2);
  TEST_ASSERT_EQUAL_HEX16(ZX_SPECTRUM_VIDEO_SCREEN1, u.video());
}

void test_mode_group_selects_the_screen_mode(void) {
  ZxSpectrumUlaPlus u;
  u.colourHandler(colourSpy);
  const uint32_t P5 = ZX_SPECTRUM_VIDEO_PAGE;
  const uint32_t P7 = ZX_SPECTRUM_VIDEO_PAGE | ZX_SPECTRUM_VIDEO_PAGE7;
  // The hi-res ink colour in bits 3-5 is only there in hi-res
  const uint32_t expected[8] = {
    0,
    ZX_SPECTRUM_VIDEO_SCREEN1 | P5,
    ZX_SPECTRUM_VIDEO_HICOLOUR | P5,
    ZX_SPECTRUM_VIDEO_HICOLOUR | P7,
    P7,
    ZX_SPECTRUM_VIDEO_SCREEN1 | P7,
    ZX_SPECTRUM_VIDEO_HIRES | ZX_SPECTRUM_VIDEO_EXT | (3 << 3) | P5,
    ZX_SPECTRUM_VIDEO_HIRES | ZX_SPECTRUM_VIDEO_EXT | (3 << 3) | P7
  };
  for (uint8_t on = 0; on < 2; ++on) {
    for (uint8_t m = 0; m < 8; ++m) {
      out(u, 64 + (3 << 3) + m, on);
      TEST_ASSERT_EQUAL_HEX16(expected[m] | (on ? ZX_SPECTRUM_VIDEO_ULAPLUS : 0), u.video());
      TEST_ASSERT_EQUAL_HEX8(on, u.readData());
      // The palette group leaves it alone
      out(u, m, 0x12);
      TEST_ASSERT_EQUAL_HEX16(expected[m] | (on ? ZX_SPECTRUM_VIDEO_ULAPLUS : 0), u.video());
    }
  }
  out(u, 64 + (6 << 3) + 6, 0);
  TEST_ASSERT_EQUAL(6, ZX_SPECTRUM_VIDEO_HIRES_INK(u.video()));
  // Port 0xFF was not written
  TEST_ASSERT_EQUAL_HEX8(0xff, u.readTimex());
}

// Turn the composable scanline back into pixels
static std::vector<uint16_t> pixels(struct scanvideo_scanline_buffer *b) {
  const uint16_t *w = (const uint16_t *)b->data;
  const uint32_t l = b->data_used * 2;
  std::vector<uint16_t> px;
  uint32_t i = 0;
  while (i < l) {
    const uint16_t t = w[i++];
    if (t == COMPOSABLE_COLOR_RUN) {
      const uint16_t c = w[i++];
      const uint32_t n = w[i++] + 3;
      px.insert(px.end(), n, c);
    }
    else if (t == COMPOSABLE_RAW_RUN) {
      px.push_back(w[i++]);
      const uint32_t n = w[i++] + 3;
      for (uint32_t j = 1; j < n; ++j) px.push_back(w[i++]);
    }
    else if (t == COMPOSABLE_RAW_2P) {
      px.push_back(w[i++]);
      px.push_back(w[i++]);
    }
    else if (t == COMPOSABLE_RAW_1P) {
      px.push_back(w[i++]);
    }
    else if (t == COMPOSABLE_EOL_SKIP_ALIGN) {
      i++;
      TEST_ASSERT_EQUAL(l, i);
      return px;
    }
    else {
      TEST_FAIL_MESSAGE("Unknown token in the scanline");
    }
  }
  TEST_FAIL_MESSAGE("No end of line in the scanline");
  return px;
}

// A RAM page with both screens
static uint8_t page[1 << 14];
static uint8_t * const attrs = page + (32 * 24 * 8);
static uint8_t * const screen1 = page + 0x2000;
static uint32_t data[800];
static const uint32_t left = DISPLAY_BORDER_PIXELS_LEFT << 1;

// The offset of line y in the pixels of a screen
static uint32_t lineOffset(uint32_t y) {
  return ((y & 0x7) << 8) + ((y & 0x38) << 2) + ((y & 0xc0) << 5);
}

// Render line y of the 192 as the render loop does for the video flags of ZxSpectrumUlaPlus
static std::vector<uint16_t> scanline(uint32_t y, uint32_t frame, uint8_t border, uint32_t video) {
  struct scanvideo_scanline_buffer b;
  memset(&b, 0, sizeof(b));
  b.data = data;
  b.data_max = sizeof(data) / sizeof(data[0]);
  if (video) {
    uint8_t *s = video & ZX_SPECTRUM_VIDEO_SCREEN1 ? page + 0x2000 : page;
    zx_prepare_scanvideo_scanline_ex(
      &b, y + 24, frame, s, video & ZX_SPECTRUM_VIDEO_EXT ? page + 0x2000 : s + (32 * 24 * 8), border, video
    );
  }
  else {
    zx_prepare_scanvideo_scanline(&b, y + 24, frame, page, attrs, border);
  }
  TEST_ASSERT_EQUAL(SCANLINE_OK, b.status);
  TEST_ASSERT_LESS_OR_EQUAL(b.data_max, b.data_used);
  std::vector<uint16_t> px = pixels(&b);
  // Every Spectrum pixel is two wide and the line ends with a black pixel
  TEST_ASSERT_EQUAL(DISPLAY_WIDTH_PIXELS + 1, px.size());
  TEST_ASSERT_EQUAL_HEX16(0, px.back());
  return px;
}

// The first pixel of the screen with the given colour in ULAplus palette entry 8
static uint16_t ulaPlusPixel(uint8_t grb) {
  memset(page, 0, sizeof(page)); // CLUT 0, paper 0 is palette entry 8
  zx_scanvideo_ulaplus_colour(8, grb);
  return scanline(0, 0, 0, ZX_SPECTRUM_VIDEO_ULAPLUS)[left];
}

void test_grb_to_rgb_555(void) {
  TEST_ASSERT_EQUAL_HEX16(RGB_555(0, 0, 0), ulaPlusPixel(0x00));
  TEST_ASSERT_EQUAL_HEX16(RGB_555(31, 31, 31), ulaPlusPixel(0xff));
  TEST_ASSERT_EQUAL_HEX16(0xffdf, ulaPlusPixel(0xff));
  // Red is bits 2-4, 3 bits are scaled to 5 by repeating the bits
  TEST_ASSERT_EQUAL_HEX16(RGB_555(31, 0, 0), ulaPlusPixel(0x1c));
  TEST_ASSERT_EQUAL_HEX16(RGB_555(27, 0, 0), ulaPlusPixel(0x18));
  TEST_ASSERT_EQUAL_HEX16(RGB_555(18, 0, 0), ulaPlusPixel(0x10));
  TEST_ASSERT_EQUAL_HEX16(RGB_555(4, 0, 0), ulaPlusPixel(0x04));
  // Green is bits 5-7
  TEST_ASSERT_EQUAL_HEX16(RGB_555(0, 31, 0), ulaPlusPixel(0xe0));
  TEST_ASSERT_EQUAL_HEX16(RGB_555(0, 13, 0), ulaPlusPixel(0x60));
  TEST_ASSERT_EQUAL_HEX16(RGB_555(0, 4, 0), ulaPlusPixel(0x20));
  // Blue is bits 0-1, the third bit is the OR of the two: 000, 011, 101, 111
  TEST_ASSERT_EQUAL_HEX16(RGB_555(0, 0, 13), ulaPlusPixel(0x01));
  TEST_ASSERT_EQUAL_HEX16(RGB_555(0, 0, 22), ulaPlusPixel(0x02));
  TEST_ASSERT_EQUAL_HEX16(RGB_555(0, 0, 31), ulaPlusPixel(0x03));
  TEST_ASSERT_EQUAL_HEX16(RGB_555(9, 22, 13), ulaPlusPixel(0xa9));
  // The index wraps and does not write outside of the table
  zx_scanvideo_ulaplus_colour(64 + 8, 0x1c);
  TEST_ASSERT_EQUAL_HEX16(RGB_555(31, 0, 0), scanline(0, 0, 0, ZX_SPECTRUM_VIDEO_ULAPLUS)[left]);
}

// Every palette entry gets its own colour
static uint8_t testGrb(uint32_t i) {
  return ((i >> 4) << 6) | (((i >> 3) & 1) << 5) | ((i & 7) << 2) | (i & 3);
}

static uint16_t testPixel(uint32_t i) {
  const uint8_t grb = testGrb(i);
  const uint32_t g = grb >> 5, r = (grb >> 2) & 7, b = ((grb & 3) << 1) | ((grb & 3) ? 1 : 0);
  return RGB_555((r << 2) | (r >> 1), (g << 2) | (g >> 1), (b << 2) | (b >> 1));
}

static void testPalette() {
  for (uint32_t i = 0; i < 64; ++i) {
    zx_scanvideo_ulaplus_colour(i, testGrb(i));
    for (uint32_t j = 0; j < i; ++j) TEST_ASSERT_NOT_EQUAL(testPixel(j), testPixel(i));
  }
}

// The two colours of an attribute
static void colours(uint8_t attr, uint32_t frame, bool ulaPlus, uint16_t *ink, uint16_t *paper) {
  if (ulaPlus) {
    const uint32_t clut = ((attr >> 7) * 2) + ((attr >> 6) & 1);
    *ink = testPixel((clut * 16) + (attr & 7));
    *paper = testPixel((clut * 16) + 8 + ((attr >> 3) & 7));
  }
  else {
    const uint32_t bright = (attr >> 3) & 8;
    const bool flash = (attr & 0x80) && (frame & 32);
    *(flash ? paper : ink) = STD[bright + (attr & 7)];
    *(flash ? ink : paper) = STD[bright + ((attr >> 3) & 7)];
  }
}

// Check line y of the 192 against the pixel and attribute bytes it should have been made from
static void checkLine(uint32_t y, uint32_t frame, uint8_t border, uint32_t video, const uint8_t *s, const uint8_t *a) {
  const bool ulaPlus = video & ZX_SPECTRUM_VIDEO_ULAPLUS;
  const std::vector<uint16_t> px = scanline(y, frame, border, video);
  for (uint32_t x = 0; x < 32; ++x) {
    uint16_t ink, paper;
    colours(a[x], frame, ulaPlus, &ink, &paper);
    for (uint32_t bit = 0; bit < 8; ++bit) {
      const uint16_t expected = (s[x] << bit) & 0x80 ? ink : paper;
      TEST_ASSERT_EQUAL_HEX16(expected, px[left + (x * 16) + (bit * 2)]);
      TEST_ASSERT_EQUAL_HEX16(expected, px[left + (x * 16) + (bit * 2) + 1]);
    }
  }
  // With ULAplus the border is the paper colour of CLUT 0
  const uint16_t b = ulaPlus ? testPixel(8 + border) : STD[border];
  TEST_ASSERT_EQUAL_HEX16(b, px[left - 1]);
  TEST_ASSERT_EQUAL_HEX16(b, px[left + (256 * 2)]);
}

// All 256 attributes in the first 8 rows of a standard screen at s, and pixels that are different on every line
static void testScreen(uint8_t *s) {
  for (uint32_t y = 0; y < 192; ++y) {
    for (uint32_t x = 0; x < 32; ++x) s[lineOffset(y) + x] = 0x53 + (y * 7) + (x * 13);
  }
  for (uint32_t i = 0; i < 32 * 24; ++i) s[(32 * 24 * 8) + i] = i;
}

void test_attributes_select_colours(void) {
  testPalette();
  memset(page, 0, sizeof(page));
  testScreen(page);
  for (uint32_t video = 0; video <= ZX_SPECTRUM_VIDEO_ULAPLUS; video += ZX_SPECTRUM_VIDEO_ULAPLUS) {
    // Both phases of the flash, which ULAplus does not have
    for (uint32_t frame = 0; frame < 64; frame += 32) {
      for (uint32_t y = 0; y < 192; ++y) {
        checkLine(y, frame, y & 7, video, page + lineOffset(y), attrs + ((y >> 3) * 32));
      }
    }
  }
}

void test_second_screen(void) {
  testPalette();
  memset(page, 0, sizeof(page));
  testScreen(screen1);
  for (uint32_t video = 0; video <= ZX_SPECTRUM_VIDEO_ULAPLUS; video += ZX_SPECTRUM_VIDEO_ULAPLUS) {
    for (uint32_t frame = 0; frame < 64; frame += 32) {
      for (uint32_t y = 0; y < 192; ++y) {
        checkLine(
          y, frame, y & 7, video | ZX_SPECTRUM_VIDEO_SCREEN1,
          screen1 + lineOffset(y), screen1 + (32 * 24 * 8) + ((y >> 3) * 32)
        );
      }
    }
  }
}

void test_hi_colour(void) {
  testPalette();
  // The attributes of the first screen are not used, and neither are the ones of the second
  memset(page, 0x55, sizeof(page));
  for (uint32_t y = 0; y < 192; ++y) {
    for (uint32_t x = 0; x < 32; ++x) {
      page[lineOffset(y) + x] = 0x53 + (y * 7) + (x * 13);
      // A different attribute on every line of a character
      screen1[lineOffset(y) + x] = (y * 37) + (x * 11);
    }
  }
  for (uint32_t video = 0; video <= ZX_SPECTRUM_VIDEO_ULAPLUS; video += ZX_SPECTRUM_VIDEO_ULAPLUS) {
    for (uint32_t frame = 0; frame < 64; frame += 32) {
      for (uint32_t y = 0; y < 192; ++y) {
        checkLine(
          y, frame, y & 7, video | ZX_SPECTRUM_VIDEO_HICOLOUR,
          page + lineOffset(y), screen1 + lineOffset(y)
        );
      }
    }
  }
}

// Hi-colour with the pixels from the second screen: the same bytes are pixels and attributes
void test_hi_colour_of_the_second_screen(void) {
  testPalette();
  memset(page, 0x55, sizeof(page));
  for (uint32_t y = 0; y < 192; ++y) {
    for (uint32_t x = 0; x < 32; ++x) screen1[lineOffset(y) + x] = (y * 37) + (x * 11);
  }
  for (uint32_t video = 0; video <= ZX_SPECTRUM_VIDEO_ULAPLUS; video += ZX_SPECTRUM_VIDEO_ULAPLUS) {
    for (uint32_t y = 0; y < 192; ++y) {
      checkLine(
        y, 0, y & 7, video | ZX_SPECTRUM_VIDEO_HICOLOUR | ZX_SPECTRUM_VIDEO_SCREEN1,
        screen1 + lineOffset(y), screen1 + lineOffset(y)
      );
    }
  }
}

// Check line y of the 192 in hi-res against the bytes of the left and right half of each character
static void checkHiResLine(uint32_t y, uint32_t frame, uint8_t border, uint32_t video, const uint8_t *s, const uint8_t *a) {
  const uint32_t i = ZX_SPECTRUM_VIDEO_HIRES_INK(video);
  // Bright ink on its complement, with ULAplus they are both from the paper colours of CLUT 1
  const uint16_t ink = video & ZX_SPECTRUM_VIDEO_ULAPLUS ? testPixel(16 + 8 + i) : STD[8 + i];
  const uint16_t paper = video & ZX_SPECTRUM_VIDEO_ULAPLUS ? testPixel(16 + 8 + (7 - i)) : STD[8 + (7 - i)];
  const std::vector<uint16_t> px = scanline(y, frame, border, video);
  for (uint32_t x = 0; x < 32; ++x) {
    const uint32_t p = (s[x] << 8) | a[x];
    for (uint32_t bit = 0; bit < 16; ++bit) {
      TEST_ASSERT_EQUAL_HEX16((p << bit) & 0x8000 ? ink : paper, px[left + (x * 16) + bit]);
    }
  }
  // The border is the paper, not the border colour
  for (uint32_t x = 0; x < px.size() - 1; ++x) {
    if ((x < left && x >= (DISPLAY_BORDER_PIXELS_LEFT_BLANK << 1)) ||
        (x >= left + 512 && x < left + 512 + (DISPLAY_BORDER_PIXELS_RIGHT_COLORED << 1))) {
      TEST_ASSERT_EQUAL_HEX16(paper, px[x]);
    }
  }
}

void test_hi_res(void) {
  testPalette();
  // Pixels that are different on every line and in every character, the flash and bright bits make no difference
  memset(page, 0, sizeof(page));
  for (uint32_t y = 0; y < 192; ++y) {
    for (uint32_t x = 0; x < 32; ++x) {
      page[lineOffset(y) + x] = 0x53 + (y * 7) + (x * 13);
      screen1[lineOffset(y) + x] = 0xa1 + (y * 37) + (x * 11);
    }
  }
  for (uint32_t i = 0; i < 32 * 24; ++i) {
    attrs[i] = 0x17 + (i * 5);
    screen1[(32 * 24 * 8) + i] = 0x91 + (i * 3);
  }
  for (uint32_t video = 0; video <= ZX_SPECTRUM_VIDEO_ULAPLUS; video += ZX_SPECTRUM_VIDEO_ULAPLUS) {
    for (uint32_t ink = 0; ink < 8; ++ink) {
      const uint32_t v = video | (ink << 3) | ZX_SPECTRUM_VIDEO_HIRES;
      for (uint32_t frame = 0; frame < 64; frame += 32) {
        for (uint32_t y = 0; y < 192; ++y) {
          // 6, the one with a name: a byte of the first screen is followed by the byte of the second screen
          checkHiResLine(y, frame, y & 7, v | 2, page + lineOffset(y), screen1 + lineOffset(y));
          // 7: both from the second screen
          checkHiResLine(y, frame, y & 7, v | 3, screen1 + lineOffset(y), screen1 + lineOffset(y));
          // 4 and 5: the second byte is the attribute of the character
          checkHiResLine(y, frame, y & 7, v, page + lineOffset(y), attrs + ((y >> 3) * 32));
          checkHiResLine(y, frame, y & 7, v | 1, screen1 + lineOffset(y), screen1 + (32 * 24 * 8) + ((y >> 3) * 32));
        }
      }
    }
  }
}

// Hi-res has the same number of words in a scanline as the standard screen
void test_hi_res_line_length(void) {
  memset(page, 0x5a, sizeof(page));
  struct scanvideo_scanline_buffer b;
  memset(&b, 0, sizeof(b));
  b.data = data;
  b.data_max = sizeof(data) / sizeof(data[0]);
  for (uint32_t y = 0; y < 240; ++y) {
    zx_prepare_scanvideo_scanline(&b, y, 0, page, attrs, 1);
    const uint32_t used = b.data_used;
    zx_prepare_scanvideo_scanline_ex(&b, y, 0, page, screen1, 1, ZX_SPECTRUM_VIDEO_HIRES | ZX_SPECTRUM_VIDEO_EXT);
    TEST_ASSERT_EQUAL(used, b.data_used);
    zx_prepare_scanvideo_scanline_ex(&b, y, 0, page, screen1, 1, ZX_SPECTRUM_VIDEO_HIRES | ZX_SPECTRUM_VIDEO_EXT | ZX_SPECTRUM_VIDEO_ULAPLUS);
    TEST_ASSERT_EQUAL(used, b.data_used);
  }
}

void test_border_lines(void) {
  testPalette();
  for (uint32_t border = 0; border < 8; ++border) {
    for (int32_t y = -24; y < 192 + 24; y = y == -1 ? 192 : y + 1) {
      const std::vector<uint16_t> std = scanline(y, 0, border, 0);
      const std::vector<uint16_t> hc = scanline(y, 0, border, ZX_SPECTRUM_VIDEO_HICOLOUR);
      const std::vector<uint16_t> up = scanline(y, 0, border, ZX_SPECTRUM_VIDEO_ULAPLUS | ZX_SPECTRUM_VIDEO_HICOLOUR);
      // In hi-res the border is the paper: bright cyan for red ink, entry 24 + 5 with ULAplus
      const std::vector<uint16_t> hr = scanline(y, 0, border, ZX_SPECTRUM_VIDEO_HIRES | ZX_SPECTRUM_VIDEO_EXT | (2 << 3));
      const std::vector<uint16_t> hu = scanline(y, 0, border, ZX_SPECTRUM_VIDEO_ULAPLUS | ZX_SPECTRUM_VIDEO_HIRES | ZX_SPECTRUM_VIDEO_EXT | (2 << 3));
      for (uint32_t x = left; x < left + (256 * 2); ++x) {
        TEST_ASSERT_EQUAL_HEX16(STD[border], std[x]);
        TEST_ASSERT_EQUAL_HEX16(STD[border], hc[x]);
        TEST_ASSERT_EQUAL_HEX16(testPixel(8 + border), up[x]);
        TEST_ASSERT_EQUAL_HEX16(STD[8 + 5], hr[x]);
        TEST_ASSERT_EQUAL_HEX16(testPixel(24 + 5), hu[x]);
      }
    }
  }
}

// The ports as a program uses them, with the scanline code as the renderer
void test_ports_to_pixels(void) {
  ZxSpectrumUlaPlus u;
  u.colourHandler(zx_scanvideo_ulaplus_colour);
  u.reset();
  memset(page, 0, sizeof(page));
  // FLASH 1, BRIGHT 0, PAPER 2, INK 5: CLUT 2, ink is entry 37 and paper is entry 42
  attrs[0] = 0x80 | (2 << 3) | 5;
  page[0] = 0x80;
  // Hi-colour attribute of the first line: FLASH 0, BRIGHT 1, PAPER 6, INK 1: CLUT 1, entries 17 and 30
  screen1[0] = 0x40 | (6 << 3) | 1;
  out(u, 37, 0xe0); // Green
  out(u, 42, 0x03); // Blue
  out(u, 17, 0xfc); // Yellow
  out(u, 30, 0x1f); // Magenta
  out(u, 25, 0xe3); // Cyan
  out(u, 8 + 1, 0x1c); // Border 1 is red
  // Nothing to see until it is switched on
  TEST_ASSERT_EQUAL_HEX16(0, u.video());
  std::vector<uint16_t> px = scanline(0, 0, 1, u.video());
  TEST_ASSERT_EQUAL_HEX16(STD[5], px[left]);
  TEST_ASSERT_EQUAL_HEX16(STD[2], px[left + 2]);
  TEST_ASSERT_EQUAL_HEX16(STD[1], px[left - 1]);
  out(u, 64, 1);
  px = scanline(0, 0, 1, u.video());
  TEST_ASSERT_EQUAL_HEX16(RGB_555(0, 31, 0), px[left]);
  TEST_ASSERT_EQUAL_HEX16(RGB_555(0, 0, 31), px[left + 2]);
  TEST_ASSERT_EQUAL_HEX16(RGB_555(31, 0, 0), px[left - 1]);
  // Hi-colour with the palette
  u.writeTimex(2);
  px = scanline(0, 0, 1, u.video());
  TEST_ASSERT_EQUAL_HEX16(RGB_555(31, 31, 0), px[left]);
  TEST_ASSERT_EQUAL_HEX16(RGB_555(31, 0, 31), px[left + 2]);
  TEST_ASSERT_EQUAL_HEX16(RGB_555(31, 0, 0), px[left - 1]);
  // and with the standard colours
  out(u, 64, 0);
  px = scanline(0, 0, 1, u.video());
  TEST_ASSERT_EQUAL_HEX16(STD[8 + 1], px[left]);
  TEST_ASSERT_EQUAL_HEX16(STD[8 + 6], px[left + 2]);
  TEST_ASSERT_EQUAL_HEX16(STD[1], px[left - 1]);
  // Hi-res: 16 pixels from the two screens, blue ink on yellow paper and border
  page[0] = 0xa0;
  screen1[0] = 0x05;
  u.writeTimex((1 << 3) | 6);
  px = scanline(0, 0, 1, u.video());
  for (uint32_t x = 0; x < 16; ++x) {
    TEST_ASSERT_EQUAL_HEX16(STD[8 + (0xa005 & (0x8000 >> x) ? 1 : 6)], px[left + x]);
  }
  TEST_ASSERT_EQUAL_HEX16(STD[8 + 6], px[left - 1]);
  // and with the palette: ink is entry 24 + 1, paper and border are entry 24 + 6
  out(u, 64, 1);
  px = scanline(0, 0, 1, u.video());
  for (uint32_t x = 0; x < 16; ++x) {
    TEST_ASSERT_EQUAL_HEX16(0xa005 & (0x8000 >> x) ? RGB_555(0, 31, 31) : RGB_555(31, 0, 31), px[left + x]);
  }
  TEST_ASSERT_EQUAL_HEX16(RGB_555(31, 0, 31), px[left - 1]);
  // After a reset the standard screen is back and the palette is black
  u.reset();
  TEST_ASSERT_EQUAL_HEX16(0, u.video());
  px = scanline(0, 0, 1, u.video());
  TEST_ASSERT_EQUAL_HEX16(STD[5], px[left]);
  out(u, 64, 1);
  px = scanline(0, 0, 1, u.video());
  TEST_ASSERT_EQUAL_HEX16(0, px[left]);
  TEST_ASSERT_EQUAL_HEX16(0, px[left + 2]);
  TEST_ASSERT_EQUAL_HEX16(0, px[left - 1]);
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_ports_do_nothing_without_a_renderer);
  RUN_TEST(test_mode_group_switches_on_and_off);
  RUN_TEST(test_palette_group_writes_and_reads_entries);
  RUN_TEST(test_reset_switches_off_and_clears);
  RUN_TEST(test_timex_port_selects_the_screen_mode);
  RUN_TEST(test_mode_group_selects_the_screen_mode);
  RUN_TEST(test_grb_to_rgb_555);
  RUN_TEST(test_attributes_select_colours);
  RUN_TEST(test_second_screen);
  RUN_TEST(test_hi_colour);
  RUN_TEST(test_hi_colour_of_the_second_screen);
  RUN_TEST(test_hi_res);
  RUN_TEST(test_hi_res_line_length);
  RUN_TEST(test_border_lines);
  RUN_TEST(test_ports_to_pixels);
  return UNITY_END();
}
