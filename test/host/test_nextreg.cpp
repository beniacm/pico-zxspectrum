#include "unity.h"
#include <vector>
#include <pico/stdlib.h>
#include "pico/scanvideo/composable_scanline.h"
#include "ZxSpectrumNextReg.h"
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

// The 16 colours that the firmware of the Next sets, as RRRGGGBBB
static const uint16_t NEXT[16] = {
  0x000, 0x005, 0x140, 0x145, 0x028, 0x02d, 0x168, 0x16d,
  0x000, 0x007, 0x1c0, 0x1cf, 0x038, 0x03f, 0x1f8, 0x1ff
};

// The pixel of a colour of 9 bits: 3 bits are scaled to 5 by repeating the bits
static uint16_t px555(uint32_t rgb) {
  const uint32_t r = (rgb >> 6) & 7, g = (rgb >> 3) & 7, b = rgb & 7;
  return RGB_555((r << 2) | (r >> 1), (g << 2) | (g >> 1), (b << 2) | (b >> 1));
}

// RRRGGGBBB of RRRGGGBB, the lowest blue bit is the OR of the other two
static uint32_t rgb9(uint32_t rgb) {
  return (rgb << 1) | ((rgb | (rgb >> 1)) & 1);
}

static uint8_t ulaPlusSeen[64];
static uint16_t seen[257];      // The ULA colours that were given to the renderer, RRRGGGBBB
static uint16_t seenFlags[257]; // and their flags
static uint32_t seenCalls;
static uint32_t seenLast;
static uint16_t seenL2[256];    // The Layer 2 colours, with their flags
static uint32_t seenL2Calls;
// The control word of the layers after a reset: bank 8, transparent and fallback colour 0xE3
static const uint32_t layerControlReset = 8 | (0xE3 << 16) | (0xE3u << 24);

static void ulaPlusSpy(uint32_t index, uint8_t grb) {
  ulaPlusSeen[index] = grb;
}

static void nextSpy(uint32_t index, uint32_t rgb) {
  TEST_ASSERT_LESS_THAN(257 + 256, index);
  if (index >= ZX_SPECTRUM_NEXT_LAYER2_COLOURS) {
    TEST_ASSERT_LESS_THAN(0x800, rgb);
    // Transparent has no priority
    TEST_ASSERT_NOT_EQUAL(ZX_SPECTRUM_NEXT_COLOUR_TRANSPARENT | ZX_SPECTRUM_NEXT_COLOUR_PRIORITY,
      rgb & (ZX_SPECTRUM_NEXT_COLOUR_TRANSPARENT | ZX_SPECTRUM_NEXT_COLOUR_PRIORITY));
    seenL2[index - ZX_SPECTRUM_NEXT_LAYER2_COLOURS] = rgb;
    seenL2Calls++;
    return;
  }
  TEST_ASSERT_LESS_THAN(0x400, rgb);
  seen[index] = rgb & 0x1ff;
  seenFlags[index] = rgb >> 9;
  seenLast = index;
  seenCalls++;
}

static void spy(ZxSpectrumNextReg &n) {
  n.colourHandler(ulaPlusSpy);
  n.nextColourHandler(nextSpy);
  for (uint32_t i = 0; i < 257; ++i) seen[i] = seenFlags[i] = 0xffff;
  for (uint32_t i = 0; i < 256; ++i) seenL2[i] = 0xffff;
  seenCalls = 0;
  seenL2Calls = 0;
}

static void out(ZxSpectrumNextReg &n, uint8_t reg, uint8_t data) {
  n.writeSelect(reg);
  n.writeNextReg(data);
}

static uint8_t in(ZxSpectrumNextReg &n, uint8_t reg) {
  n.writeSelect(reg);
  return n.readNextReg();
}

static void ulaPlusOut(ZxSpectrumNextReg &n, uint8_t reg, uint8_t data) {
  n.writeReg(reg);
  n.writeData(data);
}

void test_ports_do_nothing_without_a_renderer(void) {
  ZxSpectrumNextReg n;
  TEST_ASSERT_FALSE(n.nextPresent());
  TEST_ASSERT_EQUAL_HEX8(0xff, n.readSelect());
  TEST_ASSERT_EQUAL_HEX8(0xff, n.readNextReg());
  out(n, 0x15, 0x80);
  out(n, 0x43, 0x01);
  out(n, 0x40, 0x10);
  out(n, 0x41, 0xff);
  TEST_ASSERT_EQUAL_HEX8(0xff, n.readSelect());
  TEST_ASSERT_EQUAL_HEX8(0xff, n.readNextReg());
  TEST_ASSERT_EQUAL_HEX16(0, n.video());
  TEST_ASSERT_EQUAL_HEX16(NEXT[0], n.nextColour(0, 16));
  // The handler of ULAplus alone is not enough
  n.colourHandler(ulaPlusSpy);
  TEST_ASSERT_FALSE(n.nextPresent());
  out(n, 0x15, 0x80);
  TEST_ASSERT_EQUAL_HEX8(0xff, n.readSelect());
  TEST_ASSERT_EQUAL_HEX8(0xff, n.readNextReg());
  TEST_ASSERT_EQUAL_HEX16(0, n.video());
  // and ULAplus is as it was
  ulaPlusOut(n, 5, 0x1c);
  TEST_ASSERT_EQUAL_HEX8(0x1c, n.readData());
  ulaPlusOut(n, 64, 1);
  TEST_ASSERT_EQUAL_HEX16(ZX_SPECTRUM_VIDEO_ULAPLUS, n.video());
  TEST_ASSERT_EQUAL_HEX16(NEXT[5], n.nextColour(0, 192 + 5));
}

void test_registers_after_reset(void) {
  ZxSpectrumNextReg n;
  spy(n);
  TEST_ASSERT_TRUE(n.nextPresent());
  for (uint32_t pass = 0; pass < 2; ++pass) {
    // The register that is selected protects the others from programs that do not know the ports
    TEST_ASSERT_EQUAL_HEX8(0x24, n.readSelect());
    TEST_ASSERT_EQUAL_HEX8(0x00, n.readNextReg());
    // An emulator, with the version of the core that it follows
    TEST_ASSERT_EQUAL_HEX8(0x08, in(n, 0x00));
    TEST_ASSERT_EQUAL_HEX8(0x32, in(n, 0x01));
    TEST_ASSERT_EQUAL_HEX8(0x03, in(n, 0x0e));
    for (uint32_t r = 0; r < 256; ++r) {
      uint8_t expected = 0;
      switch (r) {
        case 0x00: expected = 0x08; break;
        case 0x01: expected = 0x32; break;
        case 0x0e: expected = 0x03; break;
        case 0x12: expected = 0x08; break;
        case 0x13: expected = 0x0b; break;
        case 0x14: expected = 0xe3; break;
        case 0x42: expected = 0x07; break;
        case 0x4a: expected = 0xe3; break;
      }
      TEST_ASSERT_EQUAL_HEX8(expected, in(n, r));
      TEST_ASSERT_EQUAL_HEX8(r, n.readSelect());
    }
    // Reading shows nothing and starts nothing
    TEST_ASSERT_EQUAL(0, seenCalls);
    TEST_ASSERT_EQUAL_HEX16(0, n.video());
    TEST_ASSERT_EQUAL_HEX32(0x07, n.nextVideo());
    // and the same after everything was written and a reset
    for (uint32_t r = 0; r < 256; ++r) {
      out(n, r, 0xff);
      out(n, r, 0xa5);
    }
    ulaPlusOut(n, 3, 0x55);
    n.writeTimex(6);
    TEST_ASSERT_NOT_EQUAL(0, n.video() & ZX_SPECTRUM_VIDEO_NEXT);
    n.reset();
    seenCalls = 0;
    TEST_ASSERT_EQUAL_HEX16(0, n.video());
    for (uint32_t p = 0; p < 2; ++p) {
      for (uint32_t i = 0; i < 256; ++i) TEST_ASSERT_EQUAL_HEX16(NEXT[i & 15], n.nextColour(p, i));
      // Layer 2 has the colour of its index, as RRRGGGBB
      for (uint32_t i = 0; i < 256; ++i) TEST_ASSERT_EQUAL_HEX16((i << 1) | ((i | (i >> 1)) & 1), n.layer2Colour(p, i));
    }
    TEST_ASSERT_EQUAL_HEX32(layerControlReset, n.layerControl());
    TEST_ASSERT_EQUAL_HEX32(0, n.l2Scroll());
    TEST_ASSERT_EQUAL_HEX32(ZX_SPECTRUM_NEXT_CLIP_RESET, n.l2Clip());
    TEST_ASSERT_FALSE(n.layer2On());
  }
}

void test_other_registers_start_nothing(void) {
  ZxSpectrumNextReg n;
  spy(n);
  // Without selecting a register
  n.writeNextReg(0xff);
  for (uint32_t r = 0; r < 256; ++r) {
    switch (r) {
      case 0x14: case 0x15: case 0x1a: case 0x1c: case 0x26: case 0x27: case 0x32: case 0x33:
      case 0x40: case 0x41: case 0x42: case 0x43: case 0x44: case 0x4a: case 0x68: case 0x6a:
      case 0x12: case 0x13: case 0x16: case 0x17: case 0x18: case 0x70: case 0x71:
        break;
      default:
        out(n, r, 0xff);
        out(n, r, 0x00);
        TEST_ASSERT_EQUAL_HEX8(r == 0x00 ? 0x08 : r == 0x01 ? 0x32 : r == 0x0e ? 0x03 : 0x00, n.readNextReg());
        break;
    }
  }
  TEST_ASSERT_EQUAL(0, seenCalls);
  TEST_ASSERT_EQUAL_HEX16(0, n.video());
  TEST_ASSERT_EQUAL_HEX32(0x07, n.nextVideo());
  // ULAplus and the Timex port do not start it either
  ulaPlusOut(n, 3, 0x55);
  ulaPlusOut(n, 64, 1);
  n.writeTimex(2);
  TEST_ASSERT_EQUAL_HEX16(ZX_SPECTRUM_VIDEO_ULAPLUS | ZX_SPECTRUM_VIDEO_HICOLOUR, n.video());
  // Each of the registers that are here starts it, with all the colours
  for (uint32_t r = 0; r < 256; ++r) {
    switch (r) {
      case 0x14: case 0x15: case 0x1a: case 0x1c: case 0x26: case 0x27: case 0x32: case 0x33:
      case 0x40: case 0x41: case 0x42: case 0x43: case 0x44: case 0x4a: case 0x68: case 0x6a:
      case 0x12: case 0x13: case 0x16: case 0x17: case 0x18: case 0x70: case 0x71:
        n.reset();
        spy(n);
        out(n, r, 0x00);
        TEST_ASSERT_EQUAL_HEX16(ZX_SPECTRUM_VIDEO_NEXT, n.video());
        TEST_ASSERT_GREATER_OR_EQUAL(257, seenCalls);
        // Black is the transparent colour if that is 0, and is seen as the fallback colour then
        for (uint32_t i = 0; i < 256; ++i) {
          TEST_ASSERT_EQUAL_HEX16(r == 0x14 && NEXT[i & 15] == 0 ? 0x1c7 : NEXT[i & 15], seen[i]);
        }
        TEST_ASSERT_EQUAL_HEX16(r == 0x4a ? 0x000 : 0x1c7, seen[ZX_SPECTRUM_NEXT_FALLBACK]);
        // and the colours of Layer 2, which are transparent as the transparent colour
        TEST_ASSERT_EQUAL(256, seenL2Calls);
        for (uint32_t i = 0; i < 256; ++i) {
          TEST_ASSERT_EQUAL_HEX16(((i << 1) | ((i | (i >> 1)) & 1)) | (i == (r == 0x14 ? 0 : 0xe3) ? ZX_SPECTRUM_NEXT_COLOUR_TRANSPARENT : 0), seenL2[i]);
        }
        break;
      default:
        break;
    }
  }
}

void test_registers_read_back(void) {
  ZxSpectrumNextReg n;
  spy(n);
  for (uint32_t v = 0; v < 256; ++v) {
    out(n, 0x14, v);
    TEST_ASSERT_EQUAL_HEX8(v, n.readNextReg());
    out(n, 0x4a, v ^ 0x5a);
    TEST_ASSERT_EQUAL_HEX8(v ^ 0x5a, n.readNextReg());
    TEST_ASSERT_EQUAL_HEX8(v, in(n, 0x14));
    // LoRes and the order of the layers, not the sprites
    out(n, 0x15, v);
    TEST_ASSERT_EQUAL_HEX8(v & 0x9c, n.readNextReg());
    TEST_ASSERT_EQUAL((v >> 2) & 7, ZX_SPECTRUM_NEXT_PRIORITIES(n.layerControl()));
    TEST_ASSERT_EQUAL(v & 0x80 ? ZX_SPECTRUM_VIDEO_LORES : 0, n.video() & ZX_SPECTRUM_VIDEO_LORES);
    out(n, 0x32, v);
    out(n, 0x33, v ^ 0xff);
    out(n, 0x42, v ^ 0x0f);
    out(n, 0x6a, v);
    TEST_ASSERT_EQUAL_HEX8(v & 0x3f, n.readNextReg());
    TEST_ASSERT_EQUAL_HEX8(v, in(n, 0x32));
    TEST_ASSERT_EQUAL_HEX8(v ^ 0xff, in(n, 0x33));
    TEST_ASSERT_EQUAL_HEX8(v ^ 0x0f, in(n, 0x42));
    TEST_ASSERT_EQUAL(v, ZX_SPECTRUM_NEXT_VIDEO_SCROLL_X(n.nextVideo()));
    TEST_ASSERT_EQUAL(v ^ 0xff, ZX_SPECTRUM_NEXT_VIDEO_SCROLL_Y(n.nextVideo()));
    TEST_ASSERT_EQUAL(v ^ 0x0f, ZX_SPECTRUM_NEXT_VIDEO_FORMAT(n.nextVideo()));
    TEST_ASSERT_EQUAL(v & 0x0f, ZX_SPECTRUM_NEXT_VIDEO_OFFSET(n.nextVideo()));
    TEST_ASSERT_EQUAL(v & 0x20 ? ZX_SPECTRUM_VIDEO_RADASTAN : 0, n.video() & ZX_SPECTRUM_VIDEO_RADASTAN);
    TEST_ASSERT_EQUAL(v & 0x10 ? ZX_SPECTRUM_VIDEO_RADASTAN_XOR : 0, n.video() & ZX_SPECTRUM_VIDEO_RADASTAN_XOR);
    // The palettes of the sprites can not be shown
    out(n, 0x43, v);
    TEST_ASSERT_EQUAL_HEX8(v & 0xf7, n.readNextReg());
    TEST_ASSERT_EQUAL(v & 0x01 ? ZX_SPECTRUM_VIDEO_ULANEXT : 0, n.video() & ZX_SPECTRUM_VIDEO_ULANEXT);
    // Only ULAplus and the half pixel scroll of the ULA control register
    out(n, 0x68, v);
    TEST_ASSERT_EQUAL_HEX8(v & 0x0c, n.readNextReg());
    TEST_ASSERT_EQUAL((v >> 2) & 1, ZX_SPECTRUM_NEXT_ULA_FINE(n.ulaScroll()));
    TEST_ASSERT_EQUAL(v & 0x08 ? ZX_SPECTRUM_VIDEO_ULAPLUS : 0, n.video() & ZX_SPECTRUM_VIDEO_ULAPLUS);
    TEST_ASSERT_EQUAL((v & 0x08) != 0, n.on());
    // None of them changes the screen mode
    TEST_ASSERT_EQUAL_HEX16(0, n.video() & ZX_SPECTRUM_VIDEO_MODE);
  }
}

void test_default_palettes(void) {
  ZxSpectrumNextReg n;
  spy(n);
  for (uint32_t p = 0; p < 2; ++p) {
    out(n, 0x43, p << 6);
    for (uint32_t i = 0; i < 256; ++i) {
      out(n, 0x40, i);
      TEST_ASSERT_EQUAL_HEX8(NEXT[i & 15] >> 1, in(n, 0x41));
      TEST_ASSERT_EQUAL_HEX8(NEXT[i & 15] & 1, in(n, 0x44));
      // Reading does not increment the index
      TEST_ASSERT_EQUAL_HEX8(i, in(n, 0x40));
    }
  }
  // Bright magenta is not the transparent colour
  out(n, 0x40, 11);
  TEST_ASSERT_EQUAL_HEX8(0xe7, in(n, 0x41));
  TEST_ASSERT_EQUAL_HEX8(0x01, in(n, 0x44));
  // Blue has a lowest bit, as set with 8 bits
  out(n, 0x40, 1);
  TEST_ASSERT_EQUAL_HEX8(0x02, in(n, 0x41));
  TEST_ASSERT_EQUAL_HEX8(0x01, in(n, 0x44));
}

void test_palette_value_of_8_bits(void) {
  ZxSpectrumNextReg n;
  spy(n);
  out(n, 0x40, 254);
  n.writeSelect(0x41);
  // The lowest blue bit is the OR of the other two, the index increments and wraps around
  n.writeNextReg(0xa4);
  n.writeNextReg(0xa5);
  n.writeNextReg(0xa6);
  n.writeNextReg(0xa7);
  TEST_ASSERT_EQUAL_HEX8(2, in(n, 0x40));
  TEST_ASSERT_EQUAL_HEX16(0x148, n.nextColour(0, 254));
  TEST_ASSERT_EQUAL_HEX16(0x14b, n.nextColour(0, 255));
  TEST_ASSERT_EQUAL_HEX16(0x14d, n.nextColour(0, 0));
  TEST_ASSERT_EQUAL_HEX16(0x14f, n.nextColour(0, 1));
  TEST_ASSERT_EQUAL_HEX16(NEXT[2], n.nextColour(0, 2));
  TEST_ASSERT_EQUAL_HEX16(NEXT[13], n.nextColour(0, 253));
  // The second palette is as it was
  for (uint32_t i = 0; i < 256; ++i) TEST_ASSERT_EQUAL_HEX16(NEXT[i & 15], n.nextColour(1, i));
  out(n, 0x40, 255);
  TEST_ASSERT_EQUAL_HEX8(0xa5, in(n, 0x41));
  TEST_ASSERT_EQUAL_HEX8(0x01, in(n, 0x44));
  out(n, 0x40, 254);
  TEST_ASSERT_EQUAL_HEX8(0xa4, in(n, 0x41));
  TEST_ASSERT_EQUAL_HEX8(0x00, in(n, 0x44));
  // Without the increment
  out(n, 0x43, 0x80);
  out(n, 0x40, 7);
  n.writeSelect(0x41);
  n.writeNextReg(0x11);
  n.writeNextReg(0x1c);
  TEST_ASSERT_EQUAL_HEX8(7, in(n, 0x40));
  TEST_ASSERT_EQUAL_HEX16(0x038, n.nextColour(0, 7));
  TEST_ASSERT_EQUAL_HEX16(NEXT[8], n.nextColour(0, 8));
}

void test_palette_value_of_9_bits(void) {
  ZxSpectrumNextReg n;
  spy(n);
  out(n, 0x40, 255);
  n.writeSelect(0x44);
  // The first write alone does nothing
  n.writeNextReg(0xa4);
  TEST_ASSERT_EQUAL_HEX16(NEXT[15], n.nextColour(0, 255));
  TEST_ASSERT_EQUAL_HEX8(255, in(n, 0x40));
  // The second one has the lowest blue bit, only bit 0 counts. Reading did not change which write is next
  out(n, 0x44, 0x01);
  TEST_ASSERT_EQUAL_HEX16(0x149, n.nextColour(0, 255));
  TEST_ASSERT_EQUAL_HEX8(0, in(n, 0x40));
  n.writeSelect(0x44);
  n.writeNextReg(0xa5);
  n.writeNextReg(0xfe);
  n.writeNextReg(0xff);
  n.writeNextReg(0x81);
  // Bits 6 and 7 of the second write are kept too, as bits 14 and 15
  TEST_ASSERT_EQUAL_HEX16(0xc14a, n.nextColour(0, 0));
  TEST_ASSERT_EQUAL_HEX16(0x81ff, n.nextColour(0, 1));
  TEST_ASSERT_EQUAL_HEX8(2, in(n, 0x40));
  // It reads as the lowest blue bit and those two bits
  out(n, 0x40, 0);
  TEST_ASSERT_EQUAL_HEX8(0xc0, in(n, 0x44));
  TEST_ASSERT_EQUAL_HEX8(0xa5, in(n, 0x41));
  out(n, 0x40, 1);
  TEST_ASSERT_EQUAL_HEX8(0x81, in(n, 0x44));
  TEST_ASSERT_EQUAL_HEX8(0xff, in(n, 0x41));
  // They are not part of the colour that is shown
  TEST_ASSERT_EQUAL_HEX16(0x14a, seen[0]);
  TEST_ASSERT_EQUAL_HEX16(0x1ff, seen[1]);
  // 0x41 clears them
  out(n, 0x40, 0);
  out(n, 0x41, 0xa5);
  TEST_ASSERT_EQUAL_HEX16(0x14b, n.nextColour(0, 0));
  // A write to the index, to the value of 8 bits or to the control register makes the next write the first one
  for (uint32_t r = 0x40; r <= 0x43; ++r) {
    if (r == 0x42) continue;
    // The value of 8 bits increments the index
    out(n, 0x40, r == 0x41 ? 99 : 100);
    out(n, 0x44, 0x1c);
    out(n, r, r == 0x40 ? 100 : 0);
    n.writeSelect(0x44);
    n.writeNextReg(0xe0);
    n.writeNextReg(0x00);
    TEST_ASSERT_EQUAL_HEX16(0x1c0, n.nextColour(0, 100));
    TEST_ASSERT_EQUAL_HEX8(101, in(n, 0x40));
    out(n, 0x40, 100);
    out(n, 0x41, 0xff);
  }
  // The format register does not, and neither do the other registers
  out(n, 0x40, 100);
  out(n, 0x44, 0x1c);
  out(n, 0x42, 0x0f);
  out(n, 0x14, 0x00);
  out(n, 0x44, 0x01);
  TEST_ASSERT_EQUAL_HEX16(0x039, n.nextColour(0, 100));
  // Without the increment
  out(n, 0x43, 0x80);
  out(n, 0x40, 9);
  n.writeSelect(0x44);
  n.writeNextReg(0x11);
  n.writeNextReg(0x00);
  n.writeNextReg(0x12);
  n.writeNextReg(0x00);
  TEST_ASSERT_EQUAL_HEX8(9, in(n, 0x40));
  TEST_ASSERT_EQUAL_HEX16(0x024, n.nextColour(0, 9));
  TEST_ASSERT_EQUAL_HEX16(NEXT[10], n.nextColour(0, 10));
}

void test_palette_selection(void) {
  ZxSpectrumNextReg n;
  spy(n);
  // The second ULA palette
  out(n, 0x43, 0x40);
  out(n, 0x40, 20);
  out(n, 0x41, 0x1c);
  out(n, 0x44, 0xe0);
  out(n, 0x44, 0x01);
  TEST_ASSERT_EQUAL_HEX16(0x038, n.nextColour(1, 20));
  TEST_ASSERT_EQUAL_HEX16(0x1c1, n.nextColour(1, 21));
  TEST_ASSERT_EQUAL_HEX16(NEXT[4], n.nextColour(0, 20));
  TEST_ASSERT_EQUAL_HEX16(NEXT[5], n.nextColour(0, 21));
  out(n, 0x40, 20);
  TEST_ASSERT_EQUAL_HEX8(0x1c, in(n, 0x41));
  out(n, 0x43, 0x00);
  TEST_ASSERT_EQUAL_HEX8(NEXT[4] >> 1, in(n, 0x41));
  // The palettes of the sprites and the tilemap are not here:
  // nothing is written, the index increments all the same, and they read as 0
  for (uint32_t s = 1; s < 8; ++s) {
    if ((s & 3) == 0 || (s & 3) == 1) continue;
    out(n, 0x43, s << 4);
    TEST_ASSERT_EQUAL_HEX8(s << 4, n.readNextReg());
    out(n, 0x40, 30);
    out(n, 0x41, 0xff);
    out(n, 0x44, 0xff);
    out(n, 0x44, 0x01);
    TEST_ASSERT_EQUAL_HEX8(32, in(n, 0x40));
    out(n, 0x40, 30);
    TEST_ASSERT_EQUAL_HEX8(0, in(n, 0x41));
    TEST_ASSERT_EQUAL_HEX8(0, in(n, 0x44));
    for (uint32_t p = 0; p < 2; ++p) {
      TEST_ASSERT_EQUAL_HEX16(NEXT[14], n.nextColour(p, 30));
      TEST_ASSERT_EQUAL_HEX16(NEXT[15], n.nextColour(p, 31));
    }
  }
}

void test_colours_that_are_shown(void) {
  ZxSpectrumNextReg n;
  spy(n);
  // Nothing is shown before a register is written
  ulaPlusOut(n, 0, 0xff);
  n.writeSelect(0x41);
  n.readNextReg();
  TEST_ASSERT_EQUAL(0, seenCalls);
  for (uint32_t i = 0; i < 257; ++i) TEST_ASSERT_EQUAL_HEX16(0xffff, seen[i]);
  // The first write shows all the colours and the fallback colour
  seenCalls = 0;
  out(n, 0x40, 16);
  TEST_ASSERT_EQUAL(257, seenCalls);
  for (uint32_t i = 0; i < 256; ++i) TEST_ASSERT_EQUAL_HEX16(i == 192 ? 0x1ff : NEXT[i & 15], seen[i]);
  TEST_ASSERT_EQUAL_HEX16(0x1c7, seen[ZX_SPECTRUM_NEXT_FALLBACK]);
  // From then on only what changes
  seenCalls = 0;
  out(n, 0x41, 0x1c);
  TEST_ASSERT_EQUAL(1, seenCalls);
  TEST_ASSERT_EQUAL(16, seenLast);
  TEST_ASSERT_EQUAL_HEX16(0x038, seen[16]);
  out(n, 0x44, 0xe0);
  TEST_ASSERT_EQUAL(1, seenCalls);
  out(n, 0x44, 0x01);
  TEST_ASSERT_EQUAL(2, seenCalls);
  TEST_ASSERT_EQUAL(17, seenLast);
  TEST_ASSERT_EQUAL_HEX16(0x1c1, seen[17]);
  out(n, 0x42, 0x0f);
  out(n, 0x15, 0x80);
  out(n, 0x32, 1);
  out(n, 0x33, 1);
  out(n, 0x6a, 0x3f);
  out(n, 0x68, 0x08);
  out(n, 0x43, 0x01);
  TEST_ASSERT_EQUAL(2, seenCalls);
  // A colour of the palette that is not shown
  out(n, 0x43, 0x40);
  out(n, 0x40, 18);
  out(n, 0x41, 0x03);
  out(n, 0x40, 0);
  out(n, 0x41, 0xfc);
  TEST_ASSERT_EQUAL(2, seenCalls);
  TEST_ASSERT_EQUAL_HEX16(NEXT[2], seen[18]);
  // until it is shown
  out(n, 0x43, 0x42);
  TEST_ASSERT_EQUAL(2 + 257, seenCalls);
  for (uint32_t i = 0; i < 256; ++i) TEST_ASSERT_EQUAL_HEX16(i == 0 ? 0x1f8 : i == 18 ? 0x007 : NEXT[i & 15], seen[i]);
  // and writing the first one is not seen then
  out(n, 0x43, 0x02);
  out(n, 0x40, 19);
  out(n, 0x41, 0x00);
  TEST_ASSERT_EQUAL(2 + 257, seenCalls);
  TEST_ASSERT_EQUAL_HEX16(NEXT[3], seen[19]);
  out(n, 0x43, 0x00);
  TEST_ASSERT_EQUAL(2 + 257 + 257, seenCalls);
  for (uint32_t i = 0; i < 256; ++i) {
    TEST_ASSERT_EQUAL_HEX16(i == 16 ? 0x038 : i == 17 ? 0x1c1 : i == 19 ? 0 : i == 192 ? 0x1ff : NEXT[i & 15], seen[i]);
  }
}

void test_transparent_colour_is_seen_as_the_fallback_colour(void) {
  ZxSpectrumNextReg n;
  spy(n);
  // Both the colours with the upper 8 bits of the transparent colour
  out(n, 0x40, 1);
  out(n, 0x44, 0xe3);
  out(n, 0x44, 0x00);
  out(n, 0x44, 0xe3);
  out(n, 0x44, 0x01);
  out(n, 0x41, 0xe2);
  TEST_ASSERT_EQUAL_HEX16(0x1c6, n.nextColour(0, 1));
  TEST_ASSERT_EQUAL_HEX16(0x1c7, n.nextColour(0, 2));
  // The fallback colour is the same after a reset. Its lowest blue bit is the OR of the other two
  TEST_ASSERT_EQUAL_HEX16(0x1c7, seen[1]);
  TEST_ASSERT_EQUAL_HEX16(0x1c7, seen[2]);
  TEST_ASSERT_EQUAL_HEX16(0x1c5, seen[3]);
  seenCalls = 0;
  out(n, 0x4a, 0x1e);
  TEST_ASSERT_EQUAL(257, seenCalls);
  TEST_ASSERT_EQUAL_HEX16(0x03d, seen[1]);
  TEST_ASSERT_EQUAL_HEX16(0x03d, seen[2]);
  TEST_ASSERT_EQUAL_HEX16(0x1c5, seen[3]);
  TEST_ASSERT_EQUAL_HEX16(0x03d, seen[ZX_SPECTRUM_NEXT_FALLBACK]);
  for (uint32_t i = 4; i < 256; ++i) TEST_ASSERT_EQUAL_HEX16(NEXT[i & 15], seen[i]);
  // Another transparent colour: non-bright white, 16 times in the palette
  seenCalls = 0;
  out(n, 0x14, 0xb6);
  TEST_ASSERT_EQUAL(257, seenCalls);
  TEST_ASSERT_EQUAL_HEX16(0x1c6, seen[1]);
  TEST_ASSERT_EQUAL_HEX16(0x1c7, seen[2]);
  for (uint32_t i = 4; i < 256; ++i) TEST_ASSERT_EQUAL_HEX16((i & 15) == 7 ? 0x03d : NEXT[i & 15], seen[i]);
  // A colour that is written is seen as the fallback colour at once
  out(n, 0x40, 200);
  out(n, 0x41, 0xb6);
  TEST_ASSERT_EQUAL_HEX16(0x16d, n.nextColour(0, 200));
  TEST_ASSERT_EQUAL_HEX16(0x03d, seen[200]);
  // The fallback colour can be the transparent colour
  out(n, 0x4a, 0xb6);
  TEST_ASSERT_EQUAL_HEX16(0x16d, seen[200]);
  TEST_ASSERT_EQUAL_HEX16(0x16d, seen[ZX_SPECTRUM_NEXT_FALLBACK]);
  // The palette itself is as it was written
  out(n, 0x40, 1);
  TEST_ASSERT_EQUAL_HEX8(0xe3, in(n, 0x41));
  TEST_ASSERT_EQUAL_HEX8(0x00, in(n, 0x44));
}

void test_ulaplus_palette_is_in_the_ula_palette(void) {
  ZxSpectrumNextReg n;
  spy(n);
  // GGGRRRBB to RRRGGGBBB, before a register was written
  ulaPlusOut(n, 0, 0xe0);
  ulaPlusOut(n, 1, 0x1c);
  ulaPlusOut(n, 2, 0x03);
  ulaPlusOut(n, 3, 0x45);
  ulaPlusOut(n, 63, 0xba);
  TEST_ASSERT_EQUAL_HEX16(0x038, n.nextColour(0, 192));
  TEST_ASSERT_EQUAL_HEX16(0x1c0, n.nextColour(0, 193));
  TEST_ASSERT_EQUAL_HEX16(0x007, n.nextColour(0, 194));
  TEST_ASSERT_EQUAL_HEX16(0x053, n.nextColour(0, 195));
  TEST_ASSERT_EQUAL_HEX16(0x1ad, n.nextColour(0, 255));
  TEST_ASSERT_EQUAL_HEX16(NEXT[4], n.nextColour(0, 196));
  TEST_ASSERT_EQUAL_HEX16(NEXT[15], n.nextColour(0, 191));
  for (uint32_t i = 0; i < 256; ++i) TEST_ASSERT_EQUAL_HEX16(NEXT[i & 15], n.nextColour(1, i));
  // ULAplus itself is as it was: an entry that was not written is black
  n.writeReg(3);
  TEST_ASSERT_EQUAL_HEX8(0x45, n.readData());
  n.writeReg(4);
  TEST_ASSERT_EQUAL_HEX8(0x00, n.readData());
  TEST_ASSERT_EQUAL_HEX8(0x45, ulaPlusSeen[3]);
  n.writeReg(0x80);
  TEST_ASSERT_EQUAL_HEX8(0xff, n.readData());
  TEST_ASSERT_EQUAL_HEX16(0, n.video());
  // The mode group is not a colour
  ulaPlusOut(n, 64, 1);
  ulaPlusOut(n, 0x80 + 5, 0xff);
  ulaPlusOut(n, 0xc0 + 5, 0xff);
  TEST_ASSERT_EQUAL_HEX16(0x038, n.nextColour(0, 192 + 0));
  TEST_ASSERT_EQUAL_HEX16(NEXT[5], n.nextColour(0, 192 + 5));
  // ULAplus on is a bit of the ULA control register
  TEST_ASSERT_EQUAL_HEX8(0x08, in(n, 0x68));
  TEST_ASSERT_EQUAL_HEX16(ZX_SPECTRUM_VIDEO_ULAPLUS, n.video());
  ulaPlusOut(n, 64, 0);
  TEST_ASSERT_EQUAL_HEX8(0x00, in(n, 0x68));
  out(n, 0x68, 0x08);
  TEST_ASSERT_EQUAL_HEX16(ZX_SPECTRUM_VIDEO_ULAPLUS | ZX_SPECTRUM_VIDEO_NEXT, n.video());
  n.writeReg(64);
  TEST_ASSERT_EQUAL_HEX8(0x01, n.readData());
  // The other groups read as that too once a register was written
  n.writeReg(0x80);
  TEST_ASSERT_EQUAL_HEX8(0x01, n.readData());
  n.writeReg(0xc0);
  TEST_ASSERT_EQUAL_HEX8(0x01, n.readData());
  out(n, 0x68, 0xf3);
  TEST_ASSERT_EQUAL_HEX8(0x00, n.readData());
  TEST_ASSERT_EQUAL_HEX16(ZX_SPECTRUM_VIDEO_NEXT, n.video());
  // and the palette is read from the ULA palette: what was written, and what the Next has otherwise
  n.writeReg(3);
  TEST_ASSERT_EQUAL_HEX8(0x45, n.readData());
  n.writeReg(63);
  TEST_ASSERT_EQUAL_HEX8(0xba, n.readData());
  n.writeReg(4);
  TEST_ASSERT_EQUAL_HEX8(0xa0, n.readData());
  n.writeReg(11);
  TEST_ASSERT_EQUAL_HEX8(0x3f, n.readData());
  // Written through the registers
  n.writeReg(4);
  out(n, 0x40, 192 + 4);
  out(n, 0x44, 0x1c);
  out(n, 0x44, 0x01);
  TEST_ASSERT_EQUAL_HEX8(0xe0, n.readData());
  n.writeData(0x49);
  TEST_ASSERT_EQUAL_HEX8(0x49, n.readData());
  out(n, 0x40, 192 + 4);
  TEST_ASSERT_EQUAL_HEX8(0x49, in(n, 0x41));
  TEST_ASSERT_EQUAL_HEX8(0x01, in(n, 0x44));
  TEST_ASSERT_EQUAL_HEX16(0x093, seen[192 + 4]);
  // In the second palette if that is selected for writing, whatever else is selected
  out(n, 0x43, 0x50);
  n.writeReg(9);
  n.writeData(0xff);
  TEST_ASSERT_EQUAL_HEX16(0x1ff, n.nextColour(1, 192 + 9));
  TEST_ASSERT_EQUAL_HEX16(NEXT[9], n.nextColour(0, 192 + 9));
  TEST_ASSERT_EQUAL_HEX16(NEXT[9], seen[192 + 9]);
  TEST_ASSERT_EQUAL_HEX8(0xff, n.readData());
  out(n, 0x43, 0x10);
  TEST_ASSERT_EQUAL_HEX8(0x03, n.readData());
}

void test_screen_mode_and_ulaplus_keep_the_flags(void) {
  ZxSpectrumNextReg n;
  spy(n);
  out(n, 0x15, 0x80);
  out(n, 0x6a, 0x30);
  out(n, 0x43, 0x01);
  const uint32_t flags = ZX_SPECTRUM_VIDEO_NEXT | ZX_SPECTRUM_VIDEO_LORES | ZX_SPECTRUM_VIDEO_RADASTAN |
    ZX_SPECTRUM_VIDEO_RADASTAN_XOR | ZX_SPECTRUM_VIDEO_ULANEXT;
  TEST_ASSERT_EQUAL_HEX16(flags, n.video());
  n.writeTimex(1);
  TEST_ASSERT_EQUAL_HEX16(flags | ZX_SPECTRUM_VIDEO_SCREEN1, n.video());
  n.writeTimex((5 << 3) | 6);
  TEST_ASSERT_EQUAL_HEX16(flags | ZX_SPECTRUM_VIDEO_HIRES | ZX_SPECTRUM_VIDEO_EXT | (5 << 3), n.video());
  ulaPlusOut(n, 64, 1);
  TEST_ASSERT_EQUAL_HEX16(flags | ZX_SPECTRUM_VIDEO_ULAPLUS | ZX_SPECTRUM_VIDEO_HIRES | ZX_SPECTRUM_VIDEO_EXT | (5 << 3), n.video());
  n.writeTimex(0);
  ulaPlusOut(n, 64, 0);
  TEST_ASSERT_EQUAL_HEX16(flags, n.video());
  TEST_ASSERT_EQUAL_HEX8(0, n.readTimex());
  // and the other way around
  n.writeTimex(2);
  out(n, 0x15, 0x00);
  out(n, 0x6a, 0x00);
  out(n, 0x43, 0x00);
  TEST_ASSERT_EQUAL_HEX16(ZX_SPECTRUM_VIDEO_NEXT | ZX_SPECTRUM_VIDEO_HICOLOUR, n.video());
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

// RAM page 5 with both screens, and another page for the screen of 128K
static uint8_t page[1 << 14];
static uint8_t page7[1 << 14];
static uint8_t * const attrs = page + (32 * 24 * 8);
static uint8_t * const screen1 = page + 0x2000;
static uint32_t data[800];
static uint32_t dataUsed;
// The ULA scroll and clip window for a line with ZX_SPECTRUM_VIDEO_LAYERS
static uint32_t ulaScroll = 0;
static uint32_t ulaClip = ZX_SPECTRUM_NEXT_CLIP_RESET;
// and Layer 2, off and as after a reset, with RAM for it
static uint8_t ram[8][1 << 14];
static uint16_t ulaPalettes[2][256];
static zx_next_layer2_t layer2 = { layerControlReset, 0, ZX_SPECTRUM_NEXT_CLIP_RESET, ram[0], ulaPalettes[0] };
static const uint32_t left = DISPLAY_BORDER_PIXELS_LEFT << 1;

// The offset of line y in the pixels of a screen
static uint32_t lineOffset(uint32_t y) {
  return ((y & 0x7) << 8) + ((y & 0x38) << 2) + ((y & 0xc0) << 5);
}

// Render line y of the 192 as the render loop does, the screen is in the given page
static std::vector<uint16_t> scanline(uint32_t y, uint32_t frame, uint8_t border, uint32_t video, uint32_t nextVideo, uint8_t *p = page) {
  struct scanvideo_scanline_buffer b;
  memset(&b, 0, sizeof(b));
  b.data = data;
  b.data_max = sizeof(data) / sizeof(data[0]);
  if (video) {
    uint8_t *s = video & ZX_SPECTRUM_VIDEO_SCREEN1 ? p + 0x2000 : p;
    uint8_t *a = video & ZX_SPECTRUM_VIDEO_EXT ? p + 0x2000 : s + (32 * 24 * 8);
    if (video & ZX_SPECTRUM_VIDEO_LAYERS) {
      // Something in the scanline buffer from before is not seen
      for (uint32_t i = 0; i < b.data_max; ++i) data[i] = 0xdeadbeef + i;
      zx_prepare_scanvideo_scanline_layers(&b, y + 24, frame, s, a, border, video, nextVideo, page, ulaScroll, ulaClip, &layer2);
      // The scanline ends before the list of pixels at the end of the buffer
      TEST_ASSERT_LESS_OR_EQUAL(b.data_max - 256, b.data_used);
    }
    else if (video & ZX_SPECTRUM_VIDEO_NEXT) {
      zx_prepare_scanvideo_scanline_next(&b, y + 24, frame, s, a, border, video, nextVideo, page);
    }
    else {
      zx_prepare_scanvideo_scanline_ex(&b, y + 24, frame, s, a, border, video);
    }
  }
  else {
    zx_prepare_scanvideo_scanline(&b, y + 24, frame, p, p + (32 * 24 * 8), border);
  }
  TEST_ASSERT_EQUAL(SCANLINE_OK, b.status);
  TEST_ASSERT_LESS_OR_EQUAL(b.data_max, b.data_used);
  dataUsed = b.data_used;
  std::vector<uint16_t> px = pixels(&b);
  // Every Spectrum pixel is two wide and the line ends with a black pixel
  TEST_ASSERT_EQUAL(DISPLAY_WIDTH_PIXELS + 1, px.size());
  TEST_ASSERT_EQUAL_HEX16(0, px.back());
  return px;
}

static std::vector<uint16_t> scanline(uint32_t y, uint32_t frame, uint8_t border, ZxSpectrumNextReg &n, uint8_t *p = page) {
  ulaScroll = n.ulaScroll();
  ulaClip = n.ulaClip();
  layer2 = { n.layerControl(), n.l2Scroll(), n.l2Clip(), ram[0], n.ulaPalettes() };
  return scanline(y, frame, border, n.video(), n.nextVideo(), p);
}

// A palette with a different colour in every entry, and one more for the fallback colour
static uint32_t testRgb(uint32_t i) {
  return ((i * 0x1d) + 7) & 0x1ff;
}

static uint16_t testPixel(uint32_t i) {
  return px555(testRgb(i));
}

static void testPalette() {
  for (uint32_t i = 0; i < 257; ++i) {
    zx_scanvideo_next_colour(i, testRgb(i));
    for (uint32_t j = 0; j < i; ++j) TEST_ASSERT_NOT_EQUAL(testRgb(j), testRgb(i));
  }
}

// The first pixel of the screen with the given colour as paper 0
static uint16_t nextPixel(uint32_t rgb) {
  memset(page, 0, sizeof(page));
  zx_scanvideo_next_colour(16, rgb);
  return scanline(0, 0, 0, ZX_SPECTRUM_VIDEO_NEXT, 0x07)[left];
}

void test_rgb_to_rgb_555(void) {
  TEST_ASSERT_EQUAL_HEX16(RGB_555(0, 0, 0), nextPixel(0x000));
  TEST_ASSERT_EQUAL_HEX16(RGB_555(31, 31, 31), nextPixel(0x1ff));
  TEST_ASSERT_EQUAL_HEX16(0xffdf, nextPixel(0x1ff));
  // Red is bits 6-8, 3 bits are scaled to 5 by repeating the bits
  TEST_ASSERT_EQUAL_HEX16(RGB_555(31, 0, 0), nextPixel(0x1c0));
  TEST_ASSERT_EQUAL_HEX16(RGB_555(27, 0, 0), nextPixel(0x180));
  TEST_ASSERT_EQUAL_HEX16(RGB_555(22, 0, 0), nextPixel(0x140));
  TEST_ASSERT_EQUAL_HEX16(RGB_555(18, 0, 0), nextPixel(0x100));
  TEST_ASSERT_EQUAL_HEX16(RGB_555(13, 0, 0), nextPixel(0x0c0));
  TEST_ASSERT_EQUAL_HEX16(RGB_555(9, 0, 0), nextPixel(0x080));
  TEST_ASSERT_EQUAL_HEX16(RGB_555(4, 0, 0), nextPixel(0x040));
  // Green is bits 3-5
  TEST_ASSERT_EQUAL_HEX16(RGB_555(0, 31, 0), nextPixel(0x038));
  TEST_ASSERT_EQUAL_HEX16(RGB_555(0, 13, 0), nextPixel(0x018));
  TEST_ASSERT_EQUAL_HEX16(RGB_555(0, 4, 0), nextPixel(0x008));
  // Blue is bits 0-2, all three of them
  TEST_ASSERT_EQUAL_HEX16(RGB_555(0, 0, 31), nextPixel(0x007));
  TEST_ASSERT_EQUAL_HEX16(RGB_555(0, 0, 18), nextPixel(0x004));
  TEST_ASSERT_EQUAL_HEX16(RGB_555(0, 0, 9), nextPixel(0x002));
  TEST_ASSERT_EQUAL_HEX16(RGB_555(0, 0, 4), nextPixel(0x001));
  TEST_ASSERT_EQUAL_HEX16(RGB_555(22, 9, 27), nextPixel(0x156));
  // An index after the fallback colour is not written
  zx_scanvideo_next_colour(16, 0x1c0);
  zx_scanvideo_next_colour(257 + 16, 0x038);
  zx_scanvideo_next_colour(0x10000 + 16, 0x038);
  TEST_ASSERT_EQUAL_HEX16(RGB_555(31, 0, 0), scanline(0, 0, 0, ZX_SPECTRUM_VIDEO_NEXT, 0x07)[left]);
}

// What an attribute byte is on the Next, as indices of the palette
struct Colours {
  uint32_t ink;
  uint32_t paper;
  bool flash;
};

static uint32_t inkBits(uint32_t format) {
  switch (format) {
    case 0x01: return 1;
    case 0x03: return 2;
    case 0x07: return 3;
    case 0x0f: return 4;
    case 0x1f: return 5;
    case 0x3f: return 6;
    case 0x7f: return 7;
    default: return 0;
  }
}

static Colours colours(uint32_t video, uint32_t format, uint8_t c) {
  Colours r;
  if (video & ZX_SPECTRUM_VIDEO_ULANEXT) {
    r.ink = c & format;
    r.paper = inkBits(format) ? 128 + (c >> inkBits(format)) : ZX_SPECTRUM_NEXT_FALLBACK;
    r.flash = false;
  }
  else if (video & ZX_SPECTRUM_VIDEO_ULAPLUS) {
    r.ink = 192 + (16 * (c >> 6)) + (c & 7);
    r.paper = 192 + (16 * (c >> 6)) + 8 + ((c >> 3) & 7);
    r.flash = false;
  }
  else {
    const uint32_t bright = c & 0x40 ? 8 : 0;
    r.ink = bright + (c & 7);
    r.paper = 16 + bright + ((c >> 3) & 7);
    r.flash = (c & 0x80) != 0;
  }
  return r;
}

static uint32_t borderIndex(uint32_t video, uint32_t format, uint8_t border) {
  if (video & ZX_SPECTRUM_VIDEO_ULANEXT) return format == 0xff ? ZX_SPECTRUM_NEXT_FALLBACK : 128 + border;
  if (video & ZX_SPECTRUM_VIDEO_ULAPLUS) return 192 + 8 + border;
  return 16 + border;
}

static void checkBorder(const std::vector<uint16_t> &px, uint16_t colour) {
  for (uint32_t x = 0; x < px.size() - 1; ++x) {
    if (x < (DISPLAY_BORDER_PIXELS_LEFT_BLANK << 1) || x >= left + 512 + (DISPLAY_BORDER_PIXELS_RIGHT_COLORED << 1)) {
      TEST_ASSERT_EQUAL_HEX16(0, px[x]);
    }
    else if (x < left || x >= left + 512) {
      TEST_ASSERT_EQUAL_HEX16(colour, px[x]);
    }
  }
}

// Check line y of the 192 against the pixel bytes at s and the attribute bytes at a
static void checkLine(uint32_t y, uint32_t frame, uint8_t border, uint32_t video, uint32_t format, const uint8_t *s, const uint8_t *a) {
  const std::vector<uint16_t> px = scanline(y, frame, border, video, format);
  for (uint32_t x = 0; x < 32; ++x) {
    const Colours c = colours(video, format, a[x]);
    const bool invert = c.flash && (frame & 32);
    for (uint32_t bit = 0; bit < 8; ++bit) {
      const bool ink = (((s[x] << bit) & 0x80) != 0) != invert;
      const uint16_t expected = testPixel(ink ? c.ink : c.paper);
      TEST_ASSERT_EQUAL_HEX16(expected, px[left + (x * 16) + (bit * 2)]);
      TEST_ASSERT_EQUAL_HEX16(expected, px[left + (x * 16) + (bit * 2) + 1]);
    }
  }
  checkBorder(px, testPixel(borderIndex(video, format, border)));
}

// The three kinds of attributes that are checked with all values of an attribute byte
static const uint32_t KINDS[4] = {
  ZX_SPECTRUM_VIDEO_NEXT,
  ZX_SPECTRUM_VIDEO_NEXT | ZX_SPECTRUM_VIDEO_ULAPLUS,
  ZX_SPECTRUM_VIDEO_NEXT | ZX_SPECTRUM_VIDEO_ULANEXT,
  // ULANext comes first
  ZX_SPECTRUM_VIDEO_NEXT | ZX_SPECTRUM_VIDEO_ULANEXT | ZX_SPECTRUM_VIDEO_ULAPLUS
};

// All the formats with a paper, the one without, and some that are none
static const uint8_t FORMATS[] = {
  0x01, 0x03, 0x07, 0x0f, 0x1f, 0x3f, 0x7f, 0xff, 0x00, 0x05, 0x0e, 0x80, 0xfe, 0x17, 0xf0
};

static void fillScreens() {
  memset(page, 0x55, sizeof(page));
  for (uint32_t y = 0; y < 192; ++y) {
    for (uint32_t x = 0; x < 32; ++x) {
      page[lineOffset(y) + x] = 0x53 + (y * 7) + (x * 13);
      screen1[lineOffset(y) + x] = 0xa1 + (y * 37) + (x * 11);
    }
  }
  // All values of an attribute in every third of both screens
  for (uint32_t i = 0; i < 32 * 24; ++i) {
    attrs[i] = i;
    screen1[(32 * 24 * 8) + i] = 0xff - i;
  }
}

void test_attributes_select_colours(void) {
  testPalette();
  fillScreens();
  for (uint32_t k = 0; k < 4; ++k) {
    for (uint32_t f = 0; f < (KINDS[k] & ZX_SPECTRUM_VIDEO_ULANEXT ? sizeof(FORMATS) : 1); ++f) {
      for (uint32_t frame = 0; frame < 64; frame += 32) {
        for (uint32_t y = 0; y < 192; ++y) {
          checkLine(y, frame, y & 7, KINDS[k], FORMATS[f], page + lineOffset(y), attrs + ((y >> 3) * 32));
          // The second screen
          if (frame == 0) checkLine(
            y, frame, y & 7, KINDS[k] | ZX_SPECTRUM_VIDEO_SCREEN1, FORMATS[f],
            screen1 + lineOffset(y), screen1 + (32 * 24 * 8) + ((y >> 3) * 32)
          );
        }
      }
    }
  }
}

void test_hi_colour(void) {
  testPalette();
  fillScreens();
  for (uint32_t k = 0; k < 4; ++k) {
    for (uint32_t f = 0; f < (KINDS[k] & ZX_SPECTRUM_VIDEO_ULANEXT ? sizeof(FORMATS) : 1); ++f) {
      for (uint32_t frame = 0; frame < 64; frame += 32) {
        for (uint32_t y = 0; y < 192; ++y) {
          checkLine(
            y, frame, y & 7, KINDS[k] | ZX_SPECTRUM_VIDEO_HICOLOUR, FORMATS[f],
            page + lineOffset(y), screen1 + lineOffset(y)
          );
        }
      }
    }
  }
}

// Hi-res is the attribute 01 PPP III for the pixels and for the border, with the paper 7 - ink
void test_hi_res(void) {
  testPalette();
  fillScreens();
  for (uint32_t k = 0; k < 4; ++k) {
    for (uint32_t f = 0; f < (KINDS[k] & ZX_SPECTRUM_VIDEO_ULANEXT ? sizeof(FORMATS) : 1); ++f) {
      for (uint32_t i = 0; i < 8; ++i) {
        const uint32_t video = KINDS[k] | ZX_SPECTRUM_VIDEO_HIRES | ZX_SPECTRUM_VIDEO_EXT | (i << 3);
        const uint8_t c = 0x40 | ((7 - i) << 3) | i;
        Colours e;
        uint32_t b;
        if (video & ZX_SPECTRUM_VIDEO_ULANEXT) {
          const uint32_t n = inkBits(FORMATS[f]);
          e.ink = c & FORMATS[f];
          e.paper = n ? 128 + (c >> n) : 256;
          b = FORMATS[f] == 0xff ? 256 : 128 + (7 - i);
        }
        else if (video & ZX_SPECTRUM_VIDEO_ULAPLUS) {
          // ULAplus has the ink of hi-res with the paper colours, of its second CLUT
          e.ink = 192 + 24 + i;
          e.paper = b = 192 + 31 - i;
        }
        else {
          // Bright ink on bright paper
          e.ink = 8 + i;
          e.paper = b = 16 + 8 + (7 - i);
        }
        for (uint32_t frame = 0; frame < 64; frame += 32) {
          for (uint32_t y = 0; y < 192; y += (i == 2 ? 1 : 17)) {
            const std::vector<uint16_t> px = scanline(y, frame, y & 7, video, FORMATS[f]);
            for (uint32_t x = 0; x < 32; ++x) {
              const uint32_t p = (page[lineOffset(y) + x] << 8) | screen1[lineOffset(y) + x];
              for (uint32_t bit = 0; bit < 16; ++bit) {
                TEST_ASSERT_EQUAL_HEX16(testPixel((p << bit) & 0x8000 ? e.ink : e.paper), px[left + (x * 16) + bit]);
              }
            }
            checkBorder(px, testPixel(b));
          }
        }
      }
    }
  }
}

void test_ulanext_border_and_paper(void) {
  testPalette();
  memset(page, 0, sizeof(page));
  const uint32_t video = ZX_SPECTRUM_VIDEO_NEXT | ZX_SPECTRUM_VIDEO_ULANEXT;
  for (uint32_t border = 0; border < 8; ++border) {
    // The border is 128 + the border colour whatever the format is
    for (uint32_t f = 0; f < 256; ++f) {
      attrs[0] = 0xa5;
      const std::vector<uint16_t> px = scanline(0, 0, border, video, f);
      const uint32_t n = inkBits(f);
      // Only the full ink format has the fallback colour as the border
      TEST_ASSERT_EQUAL_HEX16(testPixel(f == 0xff ? 256 : 128 + border), px[left - 1]);
      TEST_ASSERT_EQUAL_HEX16(testPixel(f == 0xff ? 256 : 128 + border), px[left + 512]);
      // and every format that is not one of the seven has it as the paper
      TEST_ASSERT_EQUAL_HEX16(testPixel(n ? 128 + (0xa5 >> n) : 256), px[left]);
    }
  }
  // The examples of the format register: 15 has 16 inks and 16 papers
  attrs[0] = 0x9c;
  page[0] = 0x80;
  std::vector<uint16_t> px = scanline(0, 0, 0, video, 0x0f);
  TEST_ASSERT_EQUAL_HEX16(testPixel(12), px[left]);
  TEST_ASSERT_EQUAL_HEX16(testPixel(128 + 9), px[left + 2]);
  // 255 has 256 inks
  px = scanline(0, 0, 0, video, 0xff);
  TEST_ASSERT_EQUAL_HEX16(testPixel(0x9c), px[left]);
  TEST_ASSERT_EQUAL_HEX16(testPixel(256), px[left + 2]);
  // 7 is the one after a reset: 8 inks and 32 papers, FLASH and BRIGHT are paper bits
  px = scanline(0, 32, 0, video, 0x07);
  TEST_ASSERT_EQUAL_HEX16(testPixel(4), px[left]);
  TEST_ASSERT_EQUAL_HEX16(testPixel(128 + 0x13), px[left + 2]);
}

void test_border_lines(void) {
  testPalette();
  fillScreens();
  for (uint32_t border = 0; border < 8; ++border) {
    for (int32_t y = -24; y < 192 + 24; y = y == -1 ? 192 : y + 1) {
      for (uint32_t k = 0; k < 4; ++k) {
        const uint8_t format = k == 3 ? 0xff : 0x07;
        const uint16_t expected = testPixel(borderIndex(KINDS[k], format, border));
        // LoRes has the border of the ULA, hi-res the paper of its attribute
        const uint32_t hiRes = ZX_SPECTRUM_VIDEO_HIRES | ZX_SPECTRUM_VIDEO_EXT | (2 << 3);
        const uint32_t videos[6] = {
          KINDS[k],
          KINDS[k] | ZX_SPECTRUM_VIDEO_HICOLOUR,
          KINDS[k] | ZX_SPECTRUM_VIDEO_LORES,
          KINDS[k] | ZX_SPECTRUM_VIDEO_LORES | ZX_SPECTRUM_VIDEO_RADASTAN,
          KINDS[k] | hiRes,
          KINDS[k] | ZX_SPECTRUM_VIDEO_LORES | hiRes
        };
        const uint32_t hiResIndex[4] = { 16 + 8 + 5, 192 + 16 + 8 + 5, 128 + 5, 256 };
        for (uint32_t i = 0; i < 6; ++i) {
          const std::vector<uint16_t> px = scanline(y, 0, border, videos[i], format);
          const uint16_t e = i < 4 ? expected : testPixel(hiResIndex[k]);
          for (uint32_t x = left; x < left + (256 * 2); ++x) TEST_ASSERT_EQUAL_HEX16(e, px[x]);
          checkBorder(px, e);
        }
      }
    }
  }
}

// The byte of a LoRes pixel at pixel column hc (0 to 255) and line vc (0 to 191) of the screen,
// from the offset in RAM page 5 that the Next reads it at
static uint8_t loResByte(uint32_t hc, uint32_t vc, uint32_t nextVideo) {
  const uint32_t x = (hc + ZX_SPECTRUM_NEXT_VIDEO_SCROLL_X(nextVideo)) & 0xff;
  uint32_t y = vc + ZX_SPECTRUM_NEXT_VIDEO_SCROLL_Y(nextVideo);
  if (y >= 192) y = (y & 0x3f) | ((((y >> 6) + 1) & 3) << 6);
  uint32_t address = ((y >> 1) << 7) | (x >> 1);
  if (y >= 96) address = (address & 0x7ff) | ((((address >> 11) + 1) & 7) << 11);
  return page[address];
}

static uint8_t radastanNibble(uint32_t hc, uint32_t vc, uint32_t nextVideo, bool dfile) {
  const uint32_t x = (hc + ZX_SPECTRUM_NEXT_VIDEO_SCROLL_X(nextVideo)) & 0xff;
  uint32_t y = vc + ZX_SPECTRUM_NEXT_VIDEO_SCROLL_Y(nextVideo);
  if (y >= 192) y = (y & 0x3f) | ((((y >> 6) + 1) & 3) << 6);
  const uint8_t b = page[(dfile ? 0x2000 : 0) | ((y >> 1) << 6) | (x >> 2)];
  return x & 2 ? b & 0x0f : b >> 4;
}

static void fillLoRes() {
  // Every byte of the page is different from the ones around it
  for (uint32_t i = 0; i < sizeof(page); ++i) page[i] = (i * 0x4d) + (i >> 7) + (i >> 11);
}

static void checkLoResLine(uint32_t y, uint32_t border, uint32_t video, uint32_t nextVideo) {
  const std::vector<uint16_t> px = scanline(y, 0, border, video, nextVideo);
  const uint32_t offset = ZX_SPECTRUM_NEXT_VIDEO_OFFSET(nextVideo);
  for (uint32_t hc = 0; hc < 256; ++hc) {
    uint32_t index;
    if (video & ZX_SPECTRUM_VIDEO_RADASTAN) {
      const bool dfile = ((video & ZX_SPECTRUM_VIDEO_SCREEN1) != 0) != ((video & ZX_SPECTRUM_VIDEO_RADASTAN_XOR) != 0);
      const bool ulaPlus = (video & ZX_SPECTRUM_VIDEO_ULAPLUS) && !(video & ZX_SPECTRUM_VIDEO_ULANEXT);
      index = ((ulaPlus ? 0x0c | (offset & 3) : offset) << 4) | radastanNibble(hc, y, nextVideo, dfile);
    }
    else {
      const uint8_t b = loResByte(hc, y, nextVideo);
      index = ((((b >> 4) + offset) & 0x0f) << 4) | (b & 0x0f);
    }
    TEST_ASSERT_EQUAL_HEX16(testPixel(index), px[left + (hc * 2)]);
    TEST_ASSERT_EQUAL_HEX16(testPixel(index), px[left + (hc * 2) + 1]);
  }
  checkBorder(px, testPixel(borderIndex(video, ZX_SPECTRUM_NEXT_VIDEO_FORMAT(nextVideo), border)));
}

void test_lo_res(void) {
  testPalette();
  fillLoRes();
  const uint32_t video = ZX_SPECTRUM_VIDEO_NEXT | ZX_SPECTRUM_VIDEO_LORES;
  // A pixel is 2 lines high and 4 pixels of the display wide. The upper half is at 0x4000 and the lower half at 0x6000
  for (uint32_t y = 0; y < 192; ++y) {
    const std::vector<uint16_t> px = scanline(y, 0, 1, video, 0x07);
    for (uint32_t x = 0; x < 128; ++x) {
      const uint8_t b = y < 96 ? page[((y >> 1) * 128) + x] : page[0x2000 + (((y >> 1) - 48) * 128) + x];
      for (uint32_t i = 0; i < 4; ++i) TEST_ASSERT_EQUAL_HEX16(testPixel(b), px[left + (x * 4) + i]);
    }
    checkLoResLine(y, y & 7, video, 0x07);
  }
  // The palette offset is added to the high nibble
  for (uint32_t offset = 0; offset < 16; ++offset) {
    for (uint32_t y = 0; y < 192; y += 13) checkLoResLine(y, 2, video, 0x07 | (offset << 24));
    const uint16_t pixel = scanline(0, 0, 0, video, 0x07 | (offset << 24))[left];
    TEST_ASSERT_EQUAL_HEX16(testPixel((page[0] + (offset * 16)) & 0xff), pixel);
  }
  // The screen mode, the attributes and their colours make no difference to the pixels
  for (uint32_t k = 0; k < 4; ++k) {
    for (uint32_t mode = 0; mode < 8; ++mode) {
      for (uint32_t y = 0; y < 192; y += 11) {
        const std::vector<uint16_t> px = scanline(y, 32, 1, video | KINDS[k] | mode | (mode & 4 ? 3 << 3 : 0), 0x0f);
        for (uint32_t x = 0; x < 128; ++x) {
          const uint8_t b = y < 96 ? page[((y >> 1) * 128) + x] : page[0x2000 + (((y >> 1) - 48) * 128) + x];
          for (uint32_t i = 0; i < 4; ++i) TEST_ASSERT_EQUAL_HEX16(testPixel(b), px[left + (x * 4) + i]);
        }
      }
    }
  }
}

void test_lo_res_is_in_page_5(void) {
  testPalette();
  fillLoRes();
  memset(page7, 0, sizeof(page7));
  const uint32_t video = ZX_SPECTRUM_VIDEO_NEXT | ZX_SPECTRUM_VIDEO_LORES;
  for (uint32_t radastan = 0; radastan <= ZX_SPECTRUM_VIDEO_RADASTAN; radastan += ZX_SPECTRUM_VIDEO_RADASTAN) {
    for (uint32_t y = 0; y < 192; y += 5) {
      const std::vector<uint16_t> a = scanline(y, 0, 1, video | radastan, 0x07, page);
      const std::vector<uint16_t> b = scanline(y, 0, 1, video | radastan, 0x07, page7);
      TEST_ASSERT_TRUE(a == b);
    }
  }
}

void test_lo_res_scroll(void) {
  testPalette();
  fillLoRes();
  const uint32_t video = ZX_SPECTRUM_VIDEO_NEXT | ZX_SPECTRUM_VIDEO_LORES;
  // X in halves of a pixel, wraps around at 256
  for (uint32_t sx = 0; sx < 256; ++sx) {
    for (uint32_t y = 0; y < 192; y += 61) checkLoResLine(y, 3, video, 0x07 | (sx << 8));
    checkLoResLine(sx % 192, 3, video | ZX_SPECTRUM_VIDEO_RADASTAN, 0x07 | (sx << 8));
  }
  // An odd value has half a pixel at both ends of the line, the same one
  std::vector<uint16_t> px = scanline(0, 0, 0, video, 0x07 | (5 << 8));
  TEST_ASSERT_EQUAL_HEX16(testPixel(page[2]), px[left]);
  TEST_ASSERT_EQUAL_HEX16(testPixel(page[2]), px[left + 1]);
  TEST_ASSERT_EQUAL_HEX16(testPixel(page[3]), px[left + 2]);
  TEST_ASSERT_EQUAL_HEX16(testPixel(page[3]), px[left + 5]);
  TEST_ASSERT_EQUAL_HEX16(testPixel(page[4]), px[left + 6]);
  TEST_ASSERT_EQUAL_HEX16(testPixel(page[1]), px[left + 509]);
  TEST_ASSERT_EQUAL_HEX16(testPixel(page[2]), px[left + 510]);
  TEST_ASSERT_EQUAL_HEX16(testPixel(page[2]), px[left + 511]);
  // Y in lines of the screen, wraps around at 192
  for (uint32_t sy = 0; sy < 192; ++sy) {
    for (uint32_t y = 0; y < 192; y += (sy % 16 ? 67 : 1)) {
      checkLoResLine(y, 3, video, 0x07 | (sy << 16));
      checkLoResLine(y, 3, video | ZX_SPECTRUM_VIDEO_RADASTAN, 0x07 | (sy << 16));
    }
  }
  px = scanline(190, 0, 0, video, 0x07 | (3 << 16));
  TEST_ASSERT_EQUAL_HEX16(testPixel(page[0]), px[left]);
  px = scanline(0, 0, 0, video, 0x07 | (97 << 16));
  TEST_ASSERT_EQUAL_HEX16(testPixel(page[0x2000]), px[left]);
  // More than the 191 that there should be, as the Next does it
  for (uint32_t sy = 192; sy < 256; ++sy) {
    for (uint32_t y = 0; y < 192; y += (sy % 16 ? 31 : 1)) {
      checkLoResLine(y, 3, video, 0x07 | (sy << 16));
      checkLoResLine(y, 3, video | ZX_SPECTRUM_VIDEO_RADASTAN, 0x07 | (sy << 16));
    }
  }
  // Both, with an offset
  for (uint32_t i = 0; i < 400; ++i) {
    const uint32_t nextVideo = 0x07 | (((i * 37) & 0xff) << 8) | (((i * 101) & 0xff) << 16) | ((i & 0x0f) << 24);
    checkLoResLine((i * 7) % 192, 3, video, nextVideo);
    checkLoResLine((i * 7) % 192, 3, video | ZX_SPECTRUM_VIDEO_RADASTAN, nextVideo);
  }
}

void test_radastan(void) {
  testPalette();
  fillLoRes();
  const uint32_t video = ZX_SPECTRUM_VIDEO_NEXT | ZX_SPECTRUM_VIDEO_LORES | ZX_SPECTRUM_VIDEO_RADASTAN;
  // 64 bytes for a line from 0x4000, the left pixel is the high nibble
  for (uint32_t y = 0; y < 192; ++y) {
    const std::vector<uint16_t> px = scanline(y, 0, 1, video, 0x07);
    for (uint32_t x = 0; x < 64; ++x) {
      const uint8_t b = page[((y >> 1) * 64) + x];
      for (uint32_t i = 0; i < 4; ++i) {
        TEST_ASSERT_EQUAL_HEX16(testPixel(b >> 4), px[left + (x * 8) + i]);
        TEST_ASSERT_EQUAL_HEX16(testPixel(b & 0x0f), px[left + (x * 8) + 4 + i]);
      }
    }
    checkLoResLine(y, y & 7, video, 0x07);
  }
  // From 0x6000 with either bit 0 of the Timex port or the bit of the LoRes register
  for (uint32_t i = 0; i < 4; ++i) {
    const uint32_t v = video | (i & 1 ? ZX_SPECTRUM_VIDEO_SCREEN1 : 0) | (i & 2 ? ZX_SPECTRUM_VIDEO_RADASTAN_XOR : 0);
    for (uint32_t y = 0; y < 192; y += 7) {
      const std::vector<uint16_t> px = scanline(y, 0, 1, v, 0x07);
      const uint8_t *l = page + (i == 1 || i == 2 ? 0x2000 : 0) + ((y >> 1) * 64);
      for (uint32_t x = 0; x < 64; ++x) {
        TEST_ASSERT_EQUAL_HEX16(testPixel(l[x] >> 4), px[left + (x * 8)]);
        TEST_ASSERT_EQUAL_HEX16(testPixel(l[x] & 0x0f), px[left + (x * 8) + 4]);
      }
      checkLoResLine(y, 1, v, 0x07);
    }
  }
  // The palette offset is the high nibble of the index
  for (uint32_t offset = 0; offset < 16; ++offset) {
    const uint32_t nextVideo = 0x07 | (offset << 24);
    for (uint32_t y = 0; y < 192; y += 13) checkLoResLine(y, 2, video, nextVideo);
    TEST_ASSERT_EQUAL_HEX16(testPixel((offset * 16) + (page[0] >> 4)), scanline(0, 0, 0, video, nextVideo)[left]);
    // With ULAplus it is in the ULAplus palette, with two bits of the offset
    const uint16_t ulaPlus = scanline(0, 0, 0, video | ZX_SPECTRUM_VIDEO_ULAPLUS, nextVideo)[left];
    TEST_ASSERT_EQUAL_HEX16(testPixel(192 + ((offset & 3) * 16) + (page[0] >> 4)), ulaPlus);
    for (uint32_t y = 0; y < 192; y += 13) checkLoResLine(y, 2, video | ZX_SPECTRUM_VIDEO_ULAPLUS, nextVideo);
    // but not with ULANext
    const uint16_t ulaNext = scanline(0, 0, 0, video | ZX_SPECTRUM_VIDEO_ULAPLUS | ZX_SPECTRUM_VIDEO_ULANEXT, nextVideo)[left];
    TEST_ASSERT_EQUAL_HEX16(testPixel((offset * 16) + (page[0] >> 4)), ulaNext);
    for (uint32_t y = 0; y < 192; y += 13) {
      checkLoResLine(y, 2, video | ZX_SPECTRUM_VIDEO_ULAPLUS | ZX_SPECTRUM_VIDEO_ULANEXT, nextVideo);
      checkLoResLine(y, 2, video | ZX_SPECTRUM_VIDEO_ULANEXT, nextVideo);
    }
  }
  // An odd scroll has half a pixel at both ends of the line, the same one
  const std::vector<uint16_t> px = scanline(0, 0, 0, video, 0x07 | (3 << 8));
  TEST_ASSERT_EQUAL_HEX16(testPixel(page[0] & 0x0f), px[left]);
  TEST_ASSERT_EQUAL_HEX16(testPixel(page[0] & 0x0f), px[left + 1]);
  TEST_ASSERT_EQUAL_HEX16(testPixel(page[1] >> 4), px[left + 2]);
  TEST_ASSERT_EQUAL_HEX16(testPixel(page[0] >> 4), px[left + 509]);
  TEST_ASSERT_EQUAL_HEX16(testPixel(page[0] & 0x0f), px[left + 510]);
  TEST_ASSERT_EQUAL_HEX16(testPixel(page[0] & 0x0f), px[left + 511]);
  // The bits of Radastan mode do nothing while LoRes is off
  for (uint32_t k = 0; k < 4; ++k) {
    for (uint32_t y = 0; y < 192; y += 5) {
      const uint32_t v = ZX_SPECTRUM_VIDEO_NEXT | KINDS[k];
      const std::vector<uint16_t> expected = scanline(y, 32, 1, v, 0x07);
      const uint32_t used = dataUsed;
      const std::vector<uint16_t> radastan = scanline(y, 32, 1, v | ZX_SPECTRUM_VIDEO_RADASTAN | ZX_SPECTRUM_VIDEO_RADASTAN_XOR, 0x07 | (5 << 24));
      TEST_ASSERT_EQUAL(used, dataUsed);
      TEST_ASSERT_TRUE(expected == radastan);
    }
  }
}

// LoRes is one run of pixels, the other lines have the same number of words as the standard screen
void test_line_lengths(void) {
  testPalette();
  fillLoRes();
  for (int32_t y = -24; y < 192 + 24; ++y) {
    scanline(y, 0, 1, 0, 0);
    const uint32_t used = dataUsed;
    for (uint32_t k = 0; k < 4; ++k) {
      for (uint32_t mode = 0; mode < 8; ++mode) {
        scanline(y, 0, 1, KINDS[k] | mode, 0x07);
        TEST_ASSERT_EQUAL(used, dataUsed);
        for (uint32_t sx = 0; sx < 4; ++sx) {
          const uint32_t expected = y < 0 || y >= 192 ? used : used - (32 * 9) + 257;
          scanline(y, 0, 1, KINDS[k] | mode | ZX_SPECTRUM_VIDEO_LORES, 0x07 | (sx << 8));
          TEST_ASSERT_EQUAL(expected, dataUsed);
          scanline(y, 0, 1, KINDS[k] | mode | ZX_SPECTRUM_VIDEO_LORES | ZX_SPECTRUM_VIDEO_RADASTAN, 0x07 | (sx << 8));
          TEST_ASSERT_EQUAL(expected, dataUsed);
        }
      }
    }
  }
  // 640 pixels have 3 runs and the end around the screen, 720 pixels have 5 of them
  scanline(0, 0, 1, ZX_SPECTRUM_VIDEO_NEXT | ZX_SPECTRUM_VIDEO_LORES, 0x07);
  TEST_ASSERT_EQUAL(DISPLAY_WIDTH_PIXELS == 640 ? 265 : 271, dataUsed);
}

// The ports as a program uses them, with the scanline code as the renderer
void test_ports_to_pixels(void) {
  ZxSpectrumNextReg n;
  n.colourHandler(zx_scanvideo_ulaplus_colour);
  n.nextColourHandler(zx_scanvideo_next_colour);
  n.reset();
  // What an earlier test left behind is not seen
  for (uint32_t i = 0; i < 257; ++i) zx_scanvideo_next_colour(i, 0x1ff - i);
  memset(page, 0, sizeof(page));
  // BRIGHT 0, PAPER 2, INK 5
  attrs[0] = (2 << 3) | 5;
  page[0] = 0x80;
  // The standard colours until a register is written, reading it is not enough
  TEST_ASSERT_EQUAL_HEX8(0x08, in(n, 0x00));
  TEST_ASSERT_EQUAL_HEX8(0x00, in(n, 0x40));
  std::vector<uint16_t> px = scanline(0, 0, 1, n);
  TEST_ASSERT_EQUAL_HEX16(STD[5], px[left]);
  TEST_ASSERT_EQUAL_HEX16(STD[2], px[left + 2]);
  TEST_ASSERT_EQUAL_HEX16(STD[1], px[left - 1]);
  // Then the colours that the Next has: non-bright is 5 of 7
  out(n, 0x40, 0);
  px = scanline(0, 0, 1, n);
  TEST_ASSERT_EQUAL_HEX16(RGB_555(0, 22, 22), px[left]);
  TEST_ASSERT_EQUAL_HEX16(RGB_555(22, 0, 0), px[left + 2]);
  TEST_ASSERT_EQUAL_HEX16(RGB_555(0, 0, 22), px[left - 1]);
  // The ink is entry 5, the paper entry 16 + 2 and the border entry 16 + 1
  out(n, 0x40, 5);
  out(n, 0x41, 0xfc);
  out(n, 0x40, 16 + 1);
  out(n, 0x41, 0x1c);
  out(n, 0x44, 0x03);
  out(n, 0x44, 0x00);
  px = scanline(0, 0, 1, n);
  TEST_ASSERT_EQUAL_HEX16(RGB_555(31, 31, 0), px[left]);
  TEST_ASSERT_EQUAL_HEX16(RGB_555(0, 0, 27), px[left + 2]);
  TEST_ASSERT_EQUAL_HEX16(RGB_555(0, 31, 0), px[left - 1]);
  // The transparent colour is seen as the fallback colour
  out(n, 0x14, 0xfc);
  px = scanline(0, 0, 1, n);
  TEST_ASSERT_EQUAL_HEX16(RGB_555(31, 0, 31), px[left]);
  out(n, 0x4a, 0x49);
  px = scanline(0, 0, 1, n);
  TEST_ASSERT_EQUAL_HEX16(RGB_555(9, 9, 13), px[left]);
  TEST_ASSERT_EQUAL_HEX16(RGB_555(0, 0, 27), px[left + 2]);
  out(n, 0x14, 0xe3);
  // The second palette is the one of the Next until it is written
  out(n, 0x43, 0x42);
  px = scanline(0, 0, 1, n);
  TEST_ASSERT_EQUAL_HEX16(RGB_555(0, 22, 22), px[left]);
  out(n, 0x40, 5);
  out(n, 0x41, 0xe0);
  px = scanline(0, 0, 1, n);
  TEST_ASSERT_EQUAL_HEX16(RGB_555(31, 0, 0), px[left]);
  out(n, 0x43, 0x00);
  px = scanline(0, 0, 1, n);
  TEST_ASSERT_EQUAL_HEX16(RGB_555(31, 31, 0), px[left]);
  // ULANext with 16 inks: ink 5 is entry 5, paper 1 is entry 129 and so is border 1
  out(n, 0x42, 0x0f);
  out(n, 0x43, 0x01);
  out(n, 0x40, 128);
  out(n, 0x41, 0xff);
  out(n, 0x41, 0x80);
  px = scanline(0, 0, 1, n);
  TEST_ASSERT_EQUAL_HEX16(RGB_555(31, 31, 0), px[left]);
  TEST_ASSERT_EQUAL_HEX16(RGB_555(18, 0, 0), px[left + 2]);
  TEST_ASSERT_EQUAL_HEX16(RGB_555(18, 0, 0), px[left - 1]);
  TEST_ASSERT_EQUAL_HEX16(RGB_555(31, 31, 31), scanline(0, 0, 0, n)[left - 1]);
  // All inks: the ink is entry 21, the paper and the border are the fallback colour
  out(n, 0x42, 0xff);
  px = scanline(0, 0, 1, n);
  TEST_ASSERT_EQUAL_HEX16(RGB_555(0, 22, 22), px[left]);
  TEST_ASSERT_EQUAL_HEX16(RGB_555(9, 9, 13), px[left + 2]);
  TEST_ASSERT_EQUAL_HEX16(RGB_555(9, 9, 13), px[left - 1]);
  out(n, 0x43, 0x00);
  // ULAplus: ink 5 of CLUT 0 is entry 192 + 5, set through its own ports
  ulaPlusOut(n, 5, 0xe3);
  ulaPlusOut(n, 64, 1);
  px = scanline(0, 0, 1, n);
  TEST_ASSERT_EQUAL_HEX16(RGB_555(0, 31, 31), px[left]);
  // The paper is entry 192 + 8 + 2 and the border entry 192 + 8 + 1, with what the Next has there
  TEST_ASSERT_EQUAL_HEX16(RGB_555(31, 0, 0), px[left + 2]);
  TEST_ASSERT_EQUAL_HEX16(RGB_555(0, 0, 31), px[left - 1]);
  out(n, 0x68, 0x00);
  // LoRes: the first byte is the first pixel
  page[0] = 5;
  out(n, 0x15, 0x80);
  px = scanline(0, 0, 1, n);
  for (uint32_t x = 0; x < 4; ++x) TEST_ASSERT_EQUAL_HEX16(RGB_555(31, 31, 0), px[left + x]);
  TEST_ASSERT_EQUAL_HEX16(RGB_555(0, 0, 0), px[left + 4]);
  TEST_ASSERT_EQUAL_HEX16(RGB_555(0, 31, 0), px[left - 1]);
  // Radastan: the high nibble is the first pixel
  out(n, 0x6a, 0x20);
  px = scanline(0, 0, 1, n);
  for (uint32_t x = 0; x < 4; ++x) TEST_ASSERT_EQUAL_HEX16(RGB_555(0, 0, 0), px[left + x]);
  for (uint32_t x = 4; x < 8; ++x) TEST_ASSERT_EQUAL_HEX16(RGB_555(31, 31, 0), px[left + x]);
  // with a palette offset
  out(n, 0x6a, 0x21);
  px = scanline(0, 0, 1, n);
  TEST_ASSERT_EQUAL_HEX16(RGB_555(0, 0, 0), px[left]);
  TEST_ASSERT_EQUAL_HEX16(RGB_555(0, 22, 22), px[left + 4]);
  // and from the second screen
  screen1[0] = 0x65;
  n.writeTimex(1);
  px = scanline(0, 0, 1, n);
  TEST_ASSERT_EQUAL_HEX16(RGB_555(22, 22, 0), px[left]);
  n.writeTimex(0);
  out(n, 0x6a, 0x30);
  px = scanline(0, 0, 1, n);
  TEST_ASSERT_EQUAL_HEX16(RGB_555(22, 22, 0), px[left]);
  // LoRes scrolled by a pixel
  out(n, 0x6a, 0x00);
  out(n, 0x32, 2);
  px = scanline(0, 0, 1, n);
  TEST_ASSERT_EQUAL_HEX16(RGB_555(0, 0, 0), px[left]);
  TEST_ASSERT_EQUAL_HEX16(RGB_555(31, 31, 0), px[left + 508]);
  // After a reset the standard screen is back
  n.reset();
  page[0] = 0x80;
  TEST_ASSERT_EQUAL_HEX16(0, n.video());
  px = scanline(0, 0, 1, n);
  TEST_ASSERT_EQUAL_HEX16(STD[5], px[left]);
  TEST_ASSERT_EQUAL_HEX16(STD[2], px[left + 2]);
  TEST_ASSERT_EQUAL_HEX16(STD[1], px[left - 1]);
  // and with it the colours that the Next has
  out(n, 0x40, 0);
  px = scanline(0, 0, 1, n);
  TEST_ASSERT_EQUAL_HEX16(RGB_555(0, 22, 22), px[left]);
  TEST_ASSERT_EQUAL_HEX16(RGB_555(22, 0, 0), px[left + 2]);
  TEST_ASSERT_EQUAL_HEX16(RGB_555(0, 0, 22), px[left - 1]);
  // ULAplus is black again where it was not written, until a register is written
  n.reset();
  ulaPlusOut(n, 64, 1);
  px = scanline(0, 0, 1, n);
  TEST_ASSERT_EQUAL_HEX16(0, px[left]);
  TEST_ASSERT_EQUAL_HEX16(0, px[left + 2]);
  TEST_ASSERT_EQUAL_HEX16(0, px[left - 1]);
}


// ---- ULA scroll and clip window

static uint32_t clipWord(uint32_t x1, uint32_t x2, uint32_t y1, uint32_t y2) {
  return x1 | (x2 << 8) | (y1 << 16) | (y2 << 24);
}

void test_ula_scroll_and_clip_registers(void) {
  ZxSpectrumNextReg n;
  spy(n);
  TEST_ASSERT_EQUAL_HEX32(0, n.ulaScroll());
  TEST_ASSERT_EQUAL_HEX32(clipWord(0, 255, 0, 191), n.ulaClip());
  for (uint32_t v = 0; v < 256; ++v) {
    out(n, 0x26, v);
    out(n, 0x27, v ^ 0x3c);
    TEST_ASSERT_EQUAL_HEX8(v, in(n, 0x26));
    TEST_ASSERT_EQUAL_HEX8(v ^ 0x3c, in(n, 0x27));
    TEST_ASSERT_EQUAL(v, ZX_SPECTRUM_NEXT_ULA_SCROLL_X(n.ulaScroll()));
    TEST_ASSERT_EQUAL(v ^ 0x3c, ZX_SPECTRUM_NEXT_ULA_SCROLL_Y(n.ulaScroll()));
    TEST_ASSERT_EQUAL(0, ZX_SPECTRUM_NEXT_ULA_FINE(n.ulaScroll()));
    // Any scroll needs the layers, none does not
    TEST_ASSERT_EQUAL(ZX_SPECTRUM_VIDEO_LAYERS, n.video() & ZX_SPECTRUM_VIDEO_LAYERS);
  }
  out(n, 0x26, 0);
  out(n, 0x27, 0);
  TEST_ASSERT_EQUAL(0, n.video() & ZX_SPECTRUM_VIDEO_LAYERS);
  out(n, 0x68, 0x04);
  TEST_ASSERT_EQUAL(ZX_SPECTRUM_VIDEO_LAYERS, n.video() & ZX_SPECTRUM_VIDEO_LAYERS);
  out(n, 0x68, 0xfb);
  TEST_ASSERT_EQUAL(0, n.video() & ZX_SPECTRUM_VIDEO_LAYERS);
  TEST_ASSERT_EQUAL_HEX8(0x08, in(n, 0x68));
  // The clip window: four writes, the index goes around
  TEST_ASSERT_EQUAL_HEX8(0x00, in(n, 0x1c));
  const uint8_t w[9] = { 10, 20, 30, 40, 11, 21, 31, 41, 12 };
  uint8_t model[4] = { 0, 255, 0, 191 };
  for (uint32_t i = 0; i < 9; ++i) {
    out(n, 0x1a, w[i]);
    model[i & 3] = w[i];
    TEST_ASSERT_EQUAL_HEX8(((i + 1) & 3) << 4, in(n, 0x1c));
    // A read gives the coordinate of the next write and does not go on
    TEST_ASSERT_EQUAL_HEX8(model[(i + 1) & 3], in(n, 0x1a));
    TEST_ASSERT_EQUAL_HEX8(model[(i + 1) & 3], in(n, 0x1a));
    TEST_ASSERT_EQUAL_HEX8(((i + 1) & 3) << 4, in(n, 0x1c));
  }
  TEST_ASSERT_EQUAL_HEX32(clipWord(12, 21, 31, 41), n.ulaClip());
  TEST_ASSERT_EQUAL(ZX_SPECTRUM_VIDEO_LAYERS, n.video() & ZX_SPECTRUM_VIDEO_LAYERS);
  // Bit 2 of 0x1C resets the index, the other bits do not
  out(n, 0x1c, 0xfb);
  TEST_ASSERT_EQUAL_HEX8(0x10, in(n, 0x1c));
  out(n, 0x1c, 0x04);
  TEST_ASSERT_EQUAL_HEX8(0x00, in(n, 0x1c));
  TEST_ASSERT_EQUAL_HEX8(12, in(n, 0x1a));
  // The window that clips nothing does not need the layers, with Y2 of 191 or more
  const uint32_t none[4][4] = { { 0, 255, 0, 191 }, { 0, 255, 0, 192 }, { 0, 255, 0, 255 }, { 0, 255, 0, 200 } };
  for (uint32_t i = 0; i < 4; ++i) {
    out(n, 0x1c, 0x04);
    for (uint32_t j = 0; j < 4; ++j) out(n, 0x1a, none[i][j]);
    TEST_ASSERT_EQUAL(0, n.video() & ZX_SPECTRUM_VIDEO_LAYERS);
  }
  const uint32_t some[5][4] = { { 1, 255, 0, 191 }, { 0, 254, 0, 191 }, { 0, 255, 1, 191 }, { 0, 255, 0, 190 }, { 200, 100, 0, 191 } };
  for (uint32_t i = 0; i < 5; ++i) {
    out(n, 0x1c, 0x04);
    for (uint32_t j = 0; j < 4; ++j) out(n, 0x1a, some[i][j]);
    TEST_ASSERT_EQUAL(ZX_SPECTRUM_VIDEO_LAYERS, n.video() & ZX_SPECTRUM_VIDEO_LAYERS);
    TEST_ASSERT_EQUAL_HEX32(clipWord(some[i][0], some[i][1], some[i][2], some[i][3]), n.ulaClip());
  }
  // and the screen mode is not changed by any of them
  TEST_ASSERT_EQUAL_HEX16(0, n.video() & ZX_SPECTRUM_VIDEO_MODE);
  // A reset puts all of it back, the index of the clip window too
  out(n, 0x26, 5);
  out(n, 0x68, 4);
  out(n, 0x1a, 7);
  TEST_ASSERT_EQUAL_HEX8(0x10, in(n, 0x1c));
  n.reset();
  TEST_ASSERT_EQUAL_HEX32(0, n.ulaScroll());
  TEST_ASSERT_EQUAL_HEX32(clipWord(0, 255, 0, 191), n.ulaClip());
  TEST_ASSERT_EQUAL_HEX8(0x00, in(n, 0x1c));
  TEST_ASSERT_EQUAL_HEX16(0, n.video());
}

// The layers with what the Next path renders as the reference: the pixels of line
// (y + scroll Y) mod 192, moved left by 2 * scroll X + fine halves, the fallback colour outside
// the clip window, and the border as it is.
static void checkLayers(uint32_t y, uint32_t frame, uint8_t border, uint32_t video, uint32_t nextVideo, uint32_t scroll, uint32_t clip) {
  const bool lores = video & ZX_SPECTRUM_VIDEO_LORES;
  const uint32_t sy = lores ? 0 : ZX_SPECTRUM_NEXT_ULA_SCROLL_Y(scroll);
  const uint32_t sh = lores ? 0 : (2 * ZX_SPECTRUM_NEXT_ULA_SCROLL_X(scroll)) + ZX_SPECTRUM_NEXT_ULA_FINE(scroll);
  const std::vector<uint16_t> ref = scanline((y + sy) % 192, frame, border, video & ~ZX_SPECTRUM_VIDEO_LAYERS, nextVideo);
  const std::vector<uint16_t> border0 = scanline(y, frame, border, video & ~ZX_SPECTRUM_VIDEO_LAYERS, nextVideo);
  ulaScroll = scroll;
  ulaClip = clip;
  const std::vector<uint16_t> px = scanline(y, frame, border, video | ZX_SPECTRUM_VIDEO_LAYERS, nextVideo);
  for (uint32_t h = 0; h < 512; ++h) {
    const uint32_t x = h >> 1;
    const bool shown = x >= ZX_SPECTRUM_NEXT_CLIP_X1(clip) && x <= ZX_SPECTRUM_NEXT_CLIP_X2(clip) &&
      y >= ZX_SPECTRUM_NEXT_CLIP_Y1(clip) && y <= ZX_SPECTRUM_NEXT_CLIP_Y2(clip);
    const uint16_t e = shown ? ref[left + ((h + sh) % 512)] : testPixel(ZX_SPECTRUM_NEXT_FALLBACK);
    if (e != px[left + h]) {
      char m[120];
      snprintf(m, sizeof(m), "y %u h %u video %x scroll %x clip %x", y, h, video, scroll, clip);
      TEST_ASSERT_EQUAL_HEX16_MESSAGE(e, px[left + h], m);
    }
  }
  for (uint32_t h = 0; h < left; ++h) TEST_ASSERT_EQUAL_HEX16(border0[h], px[h]);
  for (uint32_t h = left + 512; h < px.size(); ++h) TEST_ASSERT_EQUAL_HEX16(border0[h], px[h]);
  ulaScroll = 0;
  ulaClip = ZX_SPECTRUM_NEXT_CLIP_RESET;
}


void test_layers_are_the_next_path_without_scroll_and_clip(void) {
  testPalette();
  fillScreens();
  const uint32_t hiRes = ZX_SPECTRUM_VIDEO_HIRES | ZX_SPECTRUM_VIDEO_EXT;
  for (uint32_t k = 0; k < 4; ++k) {
    for (uint32_t f = 0; f < (KINDS[k] & ZX_SPECTRUM_VIDEO_ULANEXT ? sizeof(FORMATS) : 1); ++f) {
      const uint32_t videos[6] = {
        KINDS[k], KINDS[k] | ZX_SPECTRUM_VIDEO_SCREEN1, KINDS[k] | ZX_SPECTRUM_VIDEO_HICOLOUR,
        KINDS[k] | hiRes | (2 << 3), KINDS[k] | hiRes | (7 << 3), KINDS[k] | hiRes
      };
      for (uint32_t i = 0; i < 6; ++i) {
        for (uint32_t frame = 0; frame < 64; frame += 32) {
          for (int32_t y = -24; y < 192 + 24; ++y) {
            if (y < 0 || y >= 192) {
              // Lines of the border
              ulaScroll = 0x10305;
              const std::vector<uint16_t> a = scanline(y, frame, y & 7, videos[i] | ZX_SPECTRUM_VIDEO_LAYERS, FORMATS[f]);
              const std::vector<uint16_t> b = scanline(y, frame, y & 7, videos[i], FORMATS[f]);
              ulaScroll = 0;
              TEST_ASSERT_EQUAL_HEX16_ARRAY(b.data(), a.data(), b.size());
            }
            else checkLayers(y, frame, y & 7, videos[i], FORMATS[f], 0, ZX_SPECTRUM_NEXT_CLIP_RESET);
          }
        }
      }
    }
  }
  fillLoRes();
  for (uint32_t i = 0; i < 64; ++i) {
    const uint32_t nextVideo = 0x07 | (((i * 37) & 0xff) << 8) | (((i * 101) & 0xff) << 16) | ((i & 0x0f) << 24);
    for (uint32_t y = 0; y < 192; y += 5) {
      checkLayers(y, 0, 3, ZX_SPECTRUM_VIDEO_NEXT | ZX_SPECTRUM_VIDEO_LORES, nextVideo, 0, ZX_SPECTRUM_NEXT_CLIP_RESET);
      checkLayers(y, 0, 3, ZX_SPECTRUM_VIDEO_NEXT | ZX_SPECTRUM_VIDEO_LORES | ZX_SPECTRUM_VIDEO_RADASTAN, nextVideo, 0, ZX_SPECTRUM_NEXT_CLIP_RESET);
    }
  }
}

void test_layers_scroll(void) {
  testPalette();
  fillScreens();
  const uint32_t hiRes = ZX_SPECTRUM_VIDEO_HIRES | ZX_SPECTRUM_VIDEO_EXT | (5 << 3);
  const uint32_t videos[5] = {
    KINDS[0], KINDS[1], KINDS[2], KINDS[0] | ZX_SPECTRUM_VIDEO_HICOLOUR, KINDS[0] | hiRes
  };
  // All of X with and without the half pixel, on some lines
  for (uint32_t i = 0; i < 5; ++i) {
    for (uint32_t sx = 0; sx < 256; ++sx) {
      for (uint32_t fine = 0; fine < 2; ++fine) {
        checkLayers((sx * 7) % 192, sx & 32, 2, videos[i], 0x0f, sx | (fine << 16), ZX_SPECTRUM_NEXT_CLIP_RESET);
      }
    }
    // All of Y, beyond 191 too, on all lines
    for (uint32_t sy = 0; sy < 256; sy += (i == 0 ? 1 : 7)) {
      for (uint32_t y = 0; y < 192; ++y) checkLayers(y, 0, 5, videos[i], 0x07, (sy << 8) | ((sy * 3) & 0xff) | ((sy & 1) << 16), ZX_SPECTRUM_NEXT_CLIP_RESET);
    }
  }
  // LoRes has its own scroll: the one of the ULA does nothing to it
  fillLoRes();
  for (uint32_t sy = 0; sy < 256; sy += 17) {
    for (uint32_t y = 0; y < 192; y += 3) {
      checkLayers(y, 0, 1, ZX_SPECTRUM_VIDEO_NEXT | ZX_SPECTRUM_VIDEO_LORES, 0x07 | (3 << 8) | (5 << 16), (sy << 8) | sy | 0x10000, ZX_SPECTRUM_NEXT_CLIP_RESET);
    }
  }
}

void test_layers_clip(void) {
  testPalette();
  fillScreens();
  const uint32_t hiRes = ZX_SPECTRUM_VIDEO_HIRES | ZX_SPECTRUM_VIDEO_EXT | (1 << 3);
  const uint32_t videos[4] = { KINDS[0], KINDS[2], KINDS[0] | hiRes, ZX_SPECTRUM_VIDEO_NEXT | ZX_SPECTRUM_VIDEO_LORES };
  // Edges of the window: one pixel, the first and the last, empty, upside down
  const uint32_t clips[12][4] = {
    { 0, 255, 0, 191 }, { 0, 0, 0, 0 }, { 255, 255, 191, 191 }, { 1, 254, 1, 190 }, { 100, 100, 50, 50 },
    { 200, 100, 0, 191 }, { 0, 255, 100, 50 }, { 17, 200, 33, 255 }, { 0, 7, 0, 191 }, { 8, 15, 8, 15 },
    { 128, 255, 0, 95 }, { 0, 127, 96, 191 }
  };
  for (uint32_t i = 0; i < 4; ++i) {
    if (i == 3) fillLoRes();
    for (uint32_t c = 0; c < 12; ++c) {
      const uint32_t clip = clipWord(clips[c][0], clips[c][1], clips[c][2], clips[c][3]);
      for (uint32_t y = 0; y < 192; ++y) {
        checkLayers(y, 0, 6, videos[i], 0x07, 0, clip);
        if (y % 9 == 0) checkLayers(y, 0, 6, videos[i], 0x07, 0x10000 | (y << 8) | y, clip);
      }
    }
  }
  // Many windows with many scrolls
  for (uint32_t i = 0; i < 2000; ++i) {
    const uint32_t clip = clipWord((i * 37) & 0xff, (i * 101 + 50) & 0xff, (i * 13) % 200, (i * 71 + 90) % 256);
    const uint32_t scroll = ((i * 29) & 0xff) | (((i * 53) & 0xff) << 8) | ((i & 4) << 14);
    checkLayers((i * 11) % 192, 0, i & 7, videos[i & 1], 0x07, scroll, clip);
  }
}

// The ports as a program uses them
void test_layers_from_ports(void) {
  ZxSpectrumNextReg n;
  n.colourHandler(zx_scanvideo_ulaplus_colour);
  n.nextColourHandler(zx_scanvideo_next_colour);
  n.reset();
  memset(page, 0, sizeof(page));
  for (uint32_t i = 0; i < 32 * 24; ++i) attrs[i] = 0x38;
  page[0] = 0xff;
  page[31] = 0x01;
  // Scroll X 3: pixel 0 is shown at 253 and pixel 255 at 252
  out(n, 0x26, 3);
  TEST_ASSERT_EQUAL(ZX_SPECTRUM_VIDEO_NEXT | ZX_SPECTRUM_VIDEO_LAYERS, n.video());
  std::vector<uint16_t> px = scanline(0, 0, 7, n);
  const uint16_t ink = RGB_555(0, 0, 0), paper = RGB_555(22, 22, 22);
  for (uint32_t h = 0; h < 512; ++h) {
    const uint32_t x = h >> 1;
    TEST_ASSERT_EQUAL_HEX16(x <= 4 || x >= 252 ? ink : paper, px[left + h]);
  }
  // and half a pixel more
  out(n, 0x68, 0x04);
  px = scanline(0, 0, 7, n);
  for (uint32_t h = 0; h < 512; ++h) TEST_ASSERT_EQUAL_HEX16(h <= 8 || h >= 503 ? ink : paper, px[left + h]);
  // Scroll Y 1: line 0 is shown at the bottom
  out(n, 0x26, 0);
  out(n, 0x68, 0x00);
  out(n, 0x27, 1);
  TEST_ASSERT_EQUAL_HEX16(paper, scanline(0, 0, 7, n)[left]);
  TEST_ASSERT_EQUAL_HEX16(ink, scanline(191, 0, 7, n)[left]);
  out(n, 0x27, 0);
  TEST_ASSERT_EQUAL(ZX_SPECTRUM_VIDEO_NEXT, n.video());
  // The clip window shows the fallback colour, the border stays
  out(n, 0x1a, 4);
  px = scanline(0, 0, 7, n);
  const uint16_t fallback = RGB_555(31, 0, 31);
  for (uint32_t h = 0; h < 8; ++h) TEST_ASSERT_EQUAL_HEX16(fallback, px[left + h]);
  for (uint32_t h = 8; h < 16; ++h) TEST_ASSERT_EQUAL_HEX16(ink, px[left + h]);
  TEST_ASSERT_EQUAL_HEX16(paper, px[left - 1]);
  TEST_ASSERT_EQUAL_HEX16(paper, px[left + 512]);
  out(n, 0x1c, 0x04);
  out(n, 0x1a, 0);
  TEST_ASSERT_EQUAL(ZX_SPECTRUM_VIDEO_NEXT, n.video());
}



void test_layer2_registers(void) {
  ZxSpectrumNextReg n;
  spy(n);
  // The banks have 7 bits
  out(n, 0x12, 0xff);
  out(n, 0x13, 0x85);
  TEST_ASSERT_EQUAL_HEX8(0x7f, in(n, 0x12));
  TEST_ASSERT_EQUAL_HEX8(0x05, in(n, 0x13));
  TEST_ASSERT_EQUAL(0x7f, n.layer2Bank(false));
  TEST_ASSERT_EQUAL(0x05, n.layer2Bank(true));
  TEST_ASSERT_EQUAL(0x7f, ZX_SPECTRUM_NEXT_L2_BANK(n.layerControl()));
  out(n, 0x12, 3);
  TEST_ASSERT_EQUAL(3, ZX_SPECTRUM_NEXT_L2_BANK(n.layerControl()));
  // The scroll: X of 9 bits in two registers, Y of 8
  out(n, 0x16, 0xa7);
  out(n, 0x17, 0xbe);
  out(n, 0x71, 0xff);
  TEST_ASSERT_EQUAL_HEX8(0xa7, in(n, 0x16));
  TEST_ASSERT_EQUAL_HEX8(0xbe, in(n, 0x17));
  TEST_ASSERT_EQUAL_HEX8(0x01, in(n, 0x71));
  TEST_ASSERT_EQUAL(0x1a7, ZX_SPECTRUM_NEXT_L2_SCROLL_X(n.l2Scroll()));
  TEST_ASSERT_EQUAL(0xbe, ZX_SPECTRUM_NEXT_L2_SCROLL_Y(n.l2Scroll()));
  out(n, 0x71, 0xfe);
  TEST_ASSERT_EQUAL(0xa7, ZX_SPECTRUM_NEXT_L2_SCROLL_X(n.l2Scroll()));
  // The clip window, as the one of the ULA, with its own index in bits 0 and 1 of 0x1C
  out(n, 0x1a, 1);
  const uint8_t w[6] = { 10, 20, 30, 40, 11, 21 };
  uint8_t model[4] = { 0, 255, 0, 191 };
  for (uint32_t i = 0; i < 6; ++i) {
    out(n, 0x18, w[i]);
    model[i & 3] = w[i];
    TEST_ASSERT_EQUAL_HEX8(0x10 | ((i + 1) & 3), in(n, 0x1c));
    TEST_ASSERT_EQUAL_HEX8(model[(i + 1) & 3], in(n, 0x18));
    TEST_ASSERT_EQUAL_HEX8(model[(i + 1) & 3], in(n, 0x18));
  }
  TEST_ASSERT_EQUAL_HEX32(clipWord(11, 21, 30, 40), n.l2Clip());
  // Bit 0 of 0x1C resets this index, bit 2 the one of the ULA, the others do nothing
  out(n, 0x1c, 0xfa);
  TEST_ASSERT_EQUAL_HEX8(0x12, in(n, 0x1c));
  out(n, 0x1c, 0x01);
  TEST_ASSERT_EQUAL_HEX8(0x10, in(n, 0x1c));
  out(n, 0x1c, 0x04);
  TEST_ASSERT_EQUAL_HEX8(0x00, in(n, 0x1c));
  TEST_ASSERT_EQUAL_HEX8(11, in(n, 0x18));
  out(n, 0x1a, 0);
  // The order of the layers, with LoRes in bit 7
  for (uint32_t v = 0; v < 256; ++v) {
    out(n, 0x15, v);
    TEST_ASSERT_EQUAL_HEX8(v & 0x9c, in(n, 0x15));
    TEST_ASSERT_EQUAL((v >> 2) & 7, ZX_SPECTRUM_NEXT_PRIORITIES(n.layerControl()));
    // The orders that add up need the layers, also without Layer 2
    TEST_ASSERT_EQUAL(((v >> 2) & 7) >= 6 ? ZX_SPECTRUM_VIDEO_LAYERS : 0, n.video() & ZX_SPECTRUM_VIDEO_LAYERS);
  }
  out(n, 0x15, 0);
  // The control register: the size and the palette offset
  out(n, 0x70, 0xff);
  TEST_ASSERT_EQUAL_HEX8(0x3f, in(n, 0x70));
  TEST_ASSERT_EQUAL(15, ZX_SPECTRUM_NEXT_L2_OFFSET(n.layerControl()));
  out(n, 0x70, 0x05);
  TEST_ASSERT_EQUAL(5, ZX_SPECTRUM_NEXT_L2_OFFSET(n.layerControl()));
  // Layer 2 on is shown, only at 256x192
  TEST_ASSERT_EQUAL(0, n.video() & ZX_SPECTRUM_VIDEO_LAYERS);
  n.layer2On(true);
  TEST_ASSERT_TRUE(n.layer2On());
  TEST_ASSERT_EQUAL_HEX32(ZX_SPECTRUM_NEXT_L2_ON, n.layerControl() & ZX_SPECTRUM_NEXT_L2_ON);
  TEST_ASSERT_EQUAL(ZX_SPECTRUM_VIDEO_LAYERS, n.video() & ZX_SPECTRUM_VIDEO_LAYERS);
  for (uint32_t size = 1; size < 4; ++size) {
    out(n, 0x70, size << 4);
    TEST_ASSERT_TRUE(n.layer2On());
    TEST_ASSERT_EQUAL(0, n.layerControl() & ZX_SPECTRUM_NEXT_L2_ON);
    TEST_ASSERT_EQUAL(0, n.video() & ZX_SPECTRUM_VIDEO_LAYERS);
  }
  out(n, 0x70, 0);
  TEST_ASSERT_EQUAL_HEX32(ZX_SPECTRUM_NEXT_L2_ON, n.layerControl() & ZX_SPECTRUM_NEXT_L2_ON);
  n.layer2On(false);
  TEST_ASSERT_EQUAL(0, n.layerControl() & ZX_SPECTRUM_NEXT_L2_ON);
  TEST_ASSERT_EQUAL(0, n.video() & ZX_SPECTRUM_VIDEO_LAYERS);
  // The transparent colour, the fallback colour and the ULA palette that is shown are in the word too
  out(n, 0x14, 0x12);
  out(n, 0x4a, 0x34);
  out(n, 0x43, 0x02);
  TEST_ASSERT_EQUAL(0x12, ZX_SPECTRUM_NEXT_TRANSPARENT(n.layerControl()));
  TEST_ASSERT_EQUAL(0x34, ZX_SPECTRUM_NEXT_FALLBACK_RGB(n.layerControl()));
  TEST_ASSERT_EQUAL(1, ZX_SPECTRUM_NEXT_ULA_PALETTE(n.layerControl()));
  // A reset puts it all back
  out(n, 0x18, 7);
  n.layer2On(true);
  n.reset();
  TEST_ASSERT_EQUAL_HEX32(layerControlReset, n.layerControl());
  TEST_ASSERT_EQUAL_HEX32(0, n.l2Scroll());
  TEST_ASSERT_EQUAL_HEX32(ZX_SPECTRUM_NEXT_CLIP_RESET, n.l2Clip());
  TEST_ASSERT_EQUAL_HEX8(0x00, in(n, 0x1c));
  TEST_ASSERT_FALSE(n.layer2On());
  TEST_ASSERT_EQUAL_HEX8(0x08, in(n, 0x12));
  TEST_ASSERT_EQUAL_HEX8(0x0b, in(n, 0x13));
}

void test_layer2_palettes(void) {
  ZxSpectrumNextReg n;
  spy(n);
  out(n, 0x14, 0x00);
  seenL2Calls = 0;
  // The first Layer 2 palette: the ULA palettes stay as they are
  out(n, 0x43, 0x10);
  TEST_ASSERT_EQUAL_HEX8(0x10, in(n, 0x43));
  out(n, 0x40, 7);
  out(n, 0x41, 0xe0);
  out(n, 0x44, 0x1c);
  out(n, 0x44, 0x81);
  out(n, 0x44, 0x03);
  out(n, 0x44, 0x40);
  TEST_ASSERT_EQUAL_HEX16(0x1c0, n.layer2Colour(0, 7));
  TEST_ASSERT_EQUAL_HEX16(0x8039, n.layer2Colour(0, 8));
  TEST_ASSERT_EQUAL_HEX16(0x4006, n.layer2Colour(0, 9));
  TEST_ASSERT_EQUAL_HEX16(rgb9(10), n.layer2Colour(0, 10));
  for (uint32_t i = 7; i < 10; ++i) {
    TEST_ASSERT_EQUAL_HEX16(rgb9(i), n.layer2Colour(1, i));
    TEST_ASSERT_EQUAL_HEX16(NEXT[i & 15], n.nextColour(0, i));
    TEST_ASSERT_EQUAL_HEX16(NEXT[i & 15], n.nextColour(1, i));
  }
  // The renderer has them, the priority as a flag
  TEST_ASSERT_EQUAL(3, seenL2Calls);
  TEST_ASSERT_EQUAL_HEX16(0x1c0, seenL2[7]);
  TEST_ASSERT_EQUAL_HEX16(0x039 | ZX_SPECTRUM_NEXT_COLOUR_PRIORITY, seenL2[8]);
  TEST_ASSERT_EQUAL_HEX16(0x006, seenL2[9]);
  // A read gives them back
  out(n, 0x40, 8);
  TEST_ASSERT_EQUAL_HEX8(0x1c, in(n, 0x41));
  TEST_ASSERT_EQUAL_HEX8(0x81, in(n, 0x44));
  out(n, 0x40, 9);
  TEST_ASSERT_EQUAL_HEX8(0x40, in(n, 0x44));
  // The transparent colour has no priority
  out(n, 0x40, 20);
  out(n, 0x44, 0x00);
  out(n, 0x44, 0x80);
  TEST_ASSERT_EQUAL_HEX16(0x8000, n.layer2Colour(0, 20));
  TEST_ASSERT_EQUAL_HEX16(ZX_SPECTRUM_NEXT_COLOUR_TRANSPARENT, seenL2[20]);
  out(n, 0x14, 0x01);
  TEST_ASSERT_EQUAL_HEX16(ZX_SPECTRUM_NEXT_COLOUR_PRIORITY, seenL2[20]);
  TEST_ASSERT_EQUAL_HEX16(rgb9(1) | ZX_SPECTRUM_NEXT_COLOUR_TRANSPARENT, seenL2[1]);
  TEST_ASSERT_EQUAL_HEX16(rgb9(0), seenL2[0]);
  out(n, 0x14, 0x00);
  // 0x41 clears the priority
  out(n, 0x40, 8);
  out(n, 0x41, 0x1c);
  TEST_ASSERT_EQUAL_HEX16(0x038, n.layer2Colour(0, 8));
  TEST_ASSERT_EQUAL_HEX16(0x038, seenL2[8]);
  // The second Layer 2 palette is written, but not shown
  seenL2Calls = 0;
  out(n, 0x43, 0x50);
  out(n, 0x40, 7);
  out(n, 0x41, 0x03);
  TEST_ASSERT_EQUAL_HEX16(0x007, n.layer2Colour(1, 7));
  TEST_ASSERT_EQUAL_HEX16(0x1c0, n.layer2Colour(0, 7));
  TEST_ASSERT_EQUAL(0, seenL2Calls);
  // Bit 2 shows it: all colours are given again
  out(n, 0x43, 0x54);
  TEST_ASSERT_EQUAL_HEX8(0x54, in(n, 0x43));
  TEST_ASSERT_EQUAL(256, seenL2Calls);
  TEST_ASSERT_EQUAL_HEX16(0x007, seenL2[7]);
  TEST_ASSERT_EQUAL_HEX16(rgb9(8), seenL2[8]);
  // and now a write to it is shown
  out(n, 0x41, 0xff);
  TEST_ASSERT_EQUAL_HEX16(0x1ff, seenL2[8]);
  // The ULA palette that is shown does not change with the one of Layer 2
  TEST_ASSERT_EQUAL(0, ZX_SPECTRUM_NEXT_ULA_PALETTE(n.layerControl()));
  out(n, 0x43, 0x00);
  TEST_ASSERT_EQUAL_HEX16(0x1c0, seenL2[7]);
}

// ---- Layer 2

// The two palettes for the tests of Layer 2: some colours are transparent, some of Layer 2 have
// the priority bit
static uint16_t l2Palette[256];

static void fillLayer2(uint32_t t, uint32_t seed) {
  uint32_t r = seed * 2654435761u + 1;
  for (uint32_t i = 0; i < 256; ++i) {
    r = r * 1103515245u + 12345;
    uint32_t u = (r >> 8) & 0x1ff;
    if (i % 4 == 1) u = (t << 1) | ((r >> 20) & 1);
    ulaPalettes[0][i] = u;
    ulaPalettes[1][i] = (u * 5 + 3) & 0x1ff;
    r = r * 1103515245u + 12345;
    uint32_t l = (r >> 8) & 0x1ff;
    if (i % 3 == 0) l = (t << 1) | ((r >> 21) & 1);
    if (i % 5 == 0) l |= ZX_SPECTRUM_NEXT_PRIORITY;
    if (i % 7 == 0) l |= 0x4000;
    l2Palette[i] = l;
  }
  for (uint32_t b = 0; b < 8; ++b) {
    for (uint32_t i = 0; i < (1 << 14); ++i) {
      r = r * 1103515245u + 12345;
      // Many pixels are the same as the next one, so that the runs of the renderer are not all short
      ram[b][i] = (i & 3) == 3 ? ram[b][i - 1] : (r >> 16) & 0xff;
    }
  }
}

// The colours as ZxSpectrumNextReg gives them to the colour handler
static void layer2Colours(uint32_t control) {
  const uint32_t t = ZX_SPECTRUM_NEXT_TRANSPARENT(control);
  const uint32_t fb = ZX_SPECTRUM_NEXT_FALLBACK_RGB(control);
  const uint16_t *u = ulaPalettes[ZX_SPECTRUM_NEXT_ULA_PALETTE(control)];
  for (uint32_t i = 0; i < 256; ++i) {
    const uint32_t rgb = u[i] & 0x1ff;
    zx_scanvideo_next_colour(i, (rgb >> 1) == t ? rgb9(fb) | ZX_SPECTRUM_NEXT_COLOUR_TRANSPARENT : rgb);
  }
  zx_scanvideo_next_colour(ZX_SPECTRUM_NEXT_FALLBACK, rgb9(fb) | (fb == t ? ZX_SPECTRUM_NEXT_COLOUR_TRANSPARENT : 0));
  for (uint32_t i = 0; i < 256; ++i) {
    const uint32_t c = l2Palette[i];
    const uint32_t rgb = c & 0x1ff;
    zx_scanvideo_next_colour(ZX_SPECTRUM_NEXT_LAYER2_COLOURS + i, rgb |
      ((rgb >> 1) == t ? ZX_SPECTRUM_NEXT_COLOUR_TRANSPARENT : c & ZX_SPECTRUM_NEXT_PRIORITY ? ZX_SPECTRUM_NEXT_COLOUR_PRIORITY : 0));
  }
}

// The colour of a half pixel as the Next makes it of the ULA colour (index 256 the fallback colour)
// and Layer 2, written from the description of the Next and not from the renderer
static uint32_t nextModel(uint32_t control, uint32_t l2Scroll, uint32_t l2Clip, int32_t y, uint32_t x, bool ulaIn, uint32_t uIdx) {
  const uint32_t t = ZX_SPECTRUM_NEXT_TRANSPARENT(control);
  const uint32_t fb = rgb9(ZX_SPECTRUM_NEXT_FALLBACK_RGB(control));
  const uint32_t order = ZX_SPECTRUM_NEXT_PRIORITIES(control);
  const uint16_t *up = ulaPalettes[ZX_SPECTRUM_NEXT_ULA_PALETTE(control)];
  const uint32_t u = uIdx < 256 ? up[uIdx] & 0x1ff : fb;
  const bool uClear = !ulaIn || (u >> 1) == t;
  bool lClear = true;
  bool lPrio = false;
  uint32_t l = 0;
  const bool inScreen = y >= 0 && y < 192 && x < 256;
  if ((control & ZX_SPECTRUM_NEXT_L2_ON) && inScreen &&
      x >= ZX_SPECTRUM_NEXT_CLIP_X1(l2Clip) && x <= ZX_SPECTRUM_NEXT_CLIP_X2(l2Clip) &&
      (uint32_t)y >= ZX_SPECTRUM_NEXT_CLIP_Y1(l2Clip) && (uint32_t)y <= ZX_SPECTRUM_NEXT_CLIP_Y2(l2Clip)) {
    uint32_t ly = y + ZX_SPECTRUM_NEXT_L2_SCROLL_Y(l2Scroll);
    if (ly >= 192) ly -= 192;
    const uint32_t bank = ZX_SPECTRUM_NEXT_L2_BANK(control) + ly / 64;
    if (bank < 8) {
      const uint32_t b = ram[bank][(ly % 64) * 256 + ((x + ZX_SPECTRUM_NEXT_L2_SCROLL_X(l2Scroll)) % 256)];
      const uint32_t c = l2Palette[(b + 16 * ZX_SPECTRUM_NEXT_L2_OFFSET(control)) % 256];
      l = c & 0x1ff;
      lClear = (l >> 1) == t;
      lPrio = !lClear && (c & 0x8000);
    }
  }
  switch (order) {
    case 0: case 1: case 3:
      return !lClear ? l : !uClear ? u : fb;
    case 2: case 4: case 5:
      return lPrio ? l : !uClear ? u : !lClear ? l : fb;
    default: {
      if (lClear) return fb;
      if (uClear) return l;
      uint32_t rgb = 0;
      for (uint32_t sh = 0; sh < 9; sh += 3) {
        int32_t sum = ((l >> sh) & 7) + ((u >> sh) & 7);
        if (order == 7) sum = sum <= 4 ? 0 : sum >= 12 ? 7 : sum - 5;
        if (sum > 7) sum = 7;
        rgb |= sum << sh;
      }
      return rgb;
    }
  }
}

// Line y (from -24 to 215) with Layer 2 against the model. The ULA colour of each half pixel comes
// from the Next path, with a palette where every index has its own colour.
static void checkLayer2(int32_t y, uint32_t frame, uint8_t border, uint32_t video, uint32_t nextVideo,
  uint32_t scroll, uint32_t clip, uint32_t control, uint32_t l2Scroll, uint32_t l2Clip) {
  const bool lores = video & ZX_SPECTRUM_VIDEO_LORES;
  const bool screen = y >= 0 && y < 192;
  const uint32_t sy = lores ? 0 : ZX_SPECTRUM_NEXT_ULA_SCROLL_Y(scroll);
  const uint32_t sh = lores ? 0 : (2 * ZX_SPECTRUM_NEXT_ULA_SCROLL_X(scroll)) + ZX_SPECTRUM_NEXT_ULA_FINE(scroll);
  testPalette();
  std::vector<uint16_t> idx(DISPLAY_WIDTH_PIXELS);
  {
    const std::vector<uint16_t> ref = scanline(screen ? (y + sy) % 192 : y, frame, border, video, nextVideo);
    const std::vector<uint16_t> ref0 = scanline(y, frame, border, video, nextVideo);
    for (uint32_t h = 0; h < DISPLAY_WIDTH_PIXELS; ++h) {
      const bool inside = screen && h >= left && h < left + 512;
      const uint16_t p = inside ? ref[left + ((h - left + sh) % 512)] : ref0[h];
      uint32_t i = 0;
      while (i < 257 && testPixel(i) != p) ++i;
      if (h < DISPLAY_BORDER_PIXELS_LEFT_BLANK * 2 || h >= DISPLAY_WIDTH_PIXELS - DISPLAY_BORDER_PIXELS_RIGHT_BLANK * 2) i = 0x8000;
      else TEST_ASSERT_LESS_THAN(257, i);
      idx[h] = i;
    }
  }
  layer2Colours(control);
  ulaScroll = scroll;
  ulaClip = clip;
  layer2 = { control, l2Scroll, l2Clip, ram[0], ulaPalettes[0] };
  const std::vector<uint16_t> px = scanline(y, frame, border, video | ZX_SPECTRUM_VIDEO_LAYERS, nextVideo);
  for (uint32_t h = 0; h < DISPLAY_WIDTH_PIXELS; ++h) {
    uint16_t e = 0;
    if (idx[h] != 0x8000) {
      const bool inside = screen && h >= left && h < left + 512;
      const uint32_t x = inside ? (h - left) >> 1 : 256;
      const bool ulaIn = !inside || (x >= ZX_SPECTRUM_NEXT_CLIP_X1(clip) && x <= ZX_SPECTRUM_NEXT_CLIP_X2(clip) &&
        (uint32_t)y >= ZX_SPECTRUM_NEXT_CLIP_Y1(clip) && (uint32_t)y <= ZX_SPECTRUM_NEXT_CLIP_Y2(clip));
      e = px555(nextModel(control, l2Scroll, l2Clip, inside ? y : -1, x, ulaIn, idx[h]));
    }
    if (e != px[h]) {
      char m[160];
      snprintf(m, sizeof(m), "y %d h %u video %x scroll %x clip %x control %x l2Scroll %x l2Clip %x",
        y, h, video, scroll, clip, control, l2Scroll, l2Clip);
      TEST_ASSERT_EQUAL_HEX16_MESSAGE(e, px[h], m);
    }
  }
  ulaScroll = 0;
  ulaClip = ZX_SPECTRUM_NEXT_CLIP_RESET;
  layer2 = { layerControlReset, 0, ZX_SPECTRUM_NEXT_CLIP_RESET, ram[0], ulaPalettes[0] };
}

static uint32_t l2Control(uint32_t bank, uint32_t ulaPalette, uint32_t offset, uint32_t order, bool on, uint32_t t, uint32_t fb) {
  return bank | (ulaPalette << 7) | (offset << 8) | (order << 12) | (on ? ZX_SPECTRUM_NEXT_L2_ON : 0) | (t << 16) | (fb << 24);
}

// The kinds of ULA pictures under Layer 2
static const uint32_t L2_VIDEOS[6] = {
  ZX_SPECTRUM_VIDEO_NEXT,
  ZX_SPECTRUM_VIDEO_NEXT | ZX_SPECTRUM_VIDEO_ULANEXT,
  ZX_SPECTRUM_VIDEO_NEXT | ZX_SPECTRUM_VIDEO_HIRES | ZX_SPECTRUM_VIDEO_EXT | (3 << 3),
  ZX_SPECTRUM_VIDEO_NEXT | ZX_SPECTRUM_VIDEO_HICOLOUR,
  ZX_SPECTRUM_VIDEO_NEXT | ZX_SPECTRUM_VIDEO_LORES,
  ZX_SPECTRUM_VIDEO_NEXT | ZX_SPECTRUM_VIDEO_LORES | ZX_SPECTRUM_VIDEO_RADASTAN
};
// and their ULANext formats: 0xff has the fallback colour as paper and border
static const uint32_t L2_FORMATS[6] = { 0x07, 0x0f, 0x07, 0x07, 0x07, 0x07 };

static void layer2Screens() {
  fillScreens();
  fillLoRes();
}

void test_layer2_orders(void) {
  layer2Screens();
  const uint32_t t = 0x5a;
  fillLayer2(t, 1);
  for (uint32_t order = 0; order < 8; ++order) {
    for (uint32_t v = 0; v < 6; ++v) {
      for (int32_t y = -24; y < 192 + 24; y += (v == 0 ? 1 : 5)) {
        // Layer 2 in banks 0 to 2, and 5 to 7 with the fallback colour as transparent
        checkLayer2(y, 0, y & 7, L2_VIDEOS[v], L2_FORMATS[v], 0, ZX_SPECTRUM_NEXT_CLIP_RESET,
          l2Control(0, 0, 0, order, true, t, 0x33), 0, ZX_SPECTRUM_NEXT_CLIP_RESET);
        checkLayer2(y, 32, (y >> 3) & 7, L2_VIDEOS[v], v == 1 ? 0xff : L2_FORMATS[v], 0, ZX_SPECTRUM_NEXT_CLIP_RESET,
          l2Control(5, 1, 3, order, true, t, t), 0, ZX_SPECTRUM_NEXT_CLIP_RESET);
      }
    }
  }
}

void test_layer2_off_with_the_orders_that_add_up(void) {
  layer2Screens();
  fillLayer2(0xE3, 2);
  for (uint32_t order = 6; order < 8; ++order) {
    for (uint32_t v = 0; v < 6; ++v) {
      for (int32_t y = -24; y < 192 + 24; y += 7) {
        checkLayer2(y, 0, 2, L2_VIDEOS[v], L2_FORMATS[v], 0, ZX_SPECTRUM_NEXT_CLIP_RESET,
          l2Control(0, 0, 0, order, false, 0xE3, 0xE3), 0, ZX_SPECTRUM_NEXT_CLIP_RESET);
      }
    }
  }
}

void test_layer2_scroll(void) {
  layer2Screens();
  const uint32_t t = 0x24;
  fillLayer2(t, 3);
  // All of X, the ninth bit does nothing
  for (uint32_t sx = 0; sx < 512; sx += 3) {
    checkLayer2((sx * 7) % 192, 0, 1, L2_VIDEOS[0], 0x07, 0, ZX_SPECTRUM_NEXT_CLIP_RESET,
      l2Control(0, 0, sx & 15, sx & 7, true, t, 0x80), sx, ZX_SPECTRUM_NEXT_CLIP_RESET);
  }
  // All of Y, from 192 on too: the lines from 192 on are in a fourth bank, which has no RAM from 8 on
  for (uint32_t sy = 0; sy < 256; ++sy) {
    for (uint32_t y = 0; y < 192; y += (sy % 16 == 0 ? 1 : 13)) {
      checkLayer2(y, 0, 1, L2_VIDEOS[0], 0x07, 0, ZX_SPECTRUM_NEXT_CLIP_RESET,
        l2Control(sy % 6, 0, 0, 0, true, t, 0x80), (sy << 16) | ((sy * 5) & 0x1ff), ZX_SPECTRUM_NEXT_CLIP_RESET);
    }
  }
}

void test_layer2_clip(void) {
  layer2Screens();
  const uint32_t t = 0x24;
  fillLayer2(t, 4);
  const uint32_t clips[12][4] = {
    { 0, 255, 0, 191 }, { 0, 0, 0, 0 }, { 255, 255, 191, 191 }, { 1, 254, 1, 190 }, { 100, 100, 50, 50 },
    { 200, 100, 0, 191 }, { 0, 255, 100, 50 }, { 17, 200, 33, 255 }, { 0, 7, 0, 191 }, { 8, 15, 8, 15 },
    { 128, 255, 0, 95 }, { 0, 127, 96, 191 }
  };
  for (uint32_t c = 0; c < 12; ++c) {
    const uint32_t l2Clip = clipWord(clips[c][0], clips[c][1], clips[c][2], clips[c][3]);
    for (uint32_t order = 0; order < 8; ++order) {
      for (uint32_t y = 0; y < 192; y += (order == 0 ? 1 : 11)) {
        checkLayer2(y, 0, 3, L2_VIDEOS[order % 3], L2_FORMATS[order % 3], 0, ZX_SPECTRUM_NEXT_CLIP_RESET,
          l2Control(1, 0, 0, order, true, t, 0x1c), 0, l2Clip);
      }
    }
  }
  // Both clip windows with many scrolls of both layers, all orders and kinds
  for (uint32_t i = 0; i < 3000; ++i) {
    const uint32_t clip = clipWord((i * 37) & 0xff, (i * 101 + 50) & 0xff, (i * 13) % 200, (i * 71 + 90) % 256);
    const uint32_t l2Clip = clipWord((i * 59 + 3) & 0xff, (i * 23 + 140) & 0xff, (i * 17) % 180, (i * 43 + 100) % 256);
    const uint32_t scroll = ((i * 29) & 0xff) | (((i * 53) & 0xff) << 8) | ((i & 4) << 14);
    const uint32_t l2Scroll = ((i * 31) & 0x1ff) | (((i * 19) & 0xff) << 16);
    const uint32_t control = l2Control(i % 7, (i >> 3) & 1, (i * 3) & 15, i & 7, (i % 11) != 0, t, i % 5 == 0 ? t : 0x1c);
    checkLayer2((i * 11) % 192, i & 32, i & 7, L2_VIDEOS[i % 6], i % 6 == 1 ? FORMATS[i % sizeof(FORMATS)] : 0x07,
      scroll, clip, control, l2Scroll, l2Clip);
  }
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_ports_do_nothing_without_a_renderer);
  RUN_TEST(test_registers_after_reset);
  RUN_TEST(test_other_registers_start_nothing);
  RUN_TEST(test_registers_read_back);
  RUN_TEST(test_default_palettes);
  RUN_TEST(test_palette_value_of_8_bits);
  RUN_TEST(test_palette_value_of_9_bits);
  RUN_TEST(test_palette_selection);
  RUN_TEST(test_colours_that_are_shown);
  RUN_TEST(test_transparent_colour_is_seen_as_the_fallback_colour);
  RUN_TEST(test_ulaplus_palette_is_in_the_ula_palette);
  RUN_TEST(test_screen_mode_and_ulaplus_keep_the_flags);
  RUN_TEST(test_rgb_to_rgb_555);
  RUN_TEST(test_attributes_select_colours);
  RUN_TEST(test_hi_colour);
  RUN_TEST(test_hi_res);
  RUN_TEST(test_ulanext_border_and_paper);
  RUN_TEST(test_border_lines);
  RUN_TEST(test_lo_res);
  RUN_TEST(test_lo_res_is_in_page_5);
  RUN_TEST(test_lo_res_scroll);
  RUN_TEST(test_radastan);
  RUN_TEST(test_line_lengths);
  RUN_TEST(test_ports_to_pixels);
  RUN_TEST(test_ula_scroll_and_clip_registers);
  RUN_TEST(test_layers_are_the_next_path_without_scroll_and_clip);
  RUN_TEST(test_layers_scroll);
  RUN_TEST(test_layers_clip);
  RUN_TEST(test_layers_from_ports);
  RUN_TEST(test_layer2_registers);
  RUN_TEST(test_layer2_palettes);
  RUN_TEST(test_layer2_orders);
  RUN_TEST(test_layer2_off_with_the_orders_that_add_up);
  RUN_TEST(test_layer2_scroll);
  RUN_TEST(test_layer2_clip);
  return UNITY_END();
}
