// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
//
// The USB device of the Fruit Jam on its USB-C port: a serial port (CDC) for the control port,
// and the reset interface that picotool uses ("picotool reboot -f -u", "picotool load -f"):
// a vendor interface with subclass 0 and protocol 1, whose control requests 1 (to BOOTSEL) and
// 2 (to the flash) restart the RP2350. That interface is as the Pico SDK defines it
// (pico/usb_reset_interface.h); this code is written for this board. A change of the serial
// port to 1200 baud restarts into BOOTSEL too.
//
// tud_task() runs in a low priority interrupt every millisecond, as in the stdio_usb of the SDK,
// so that the reset works even when the main loop is stuck. The functions below that send and
// receive switch that interrupt off while they use TinyUSB.

#include "FruitJamUsb.h"
#include "tusb.h"
#include "device/usbd_pvt.h"
#include "pico/stdlib.h"
#include "pico/bootrom.h"
#include "pico/unique_id.h"
#include "pico/usb_reset_interface.h"
#include "hardware/irq.h"
#include "hardware/watchdog.h"
#include <string.h>

#define FJ_USB_VID 0x2e8a
#define FJ_USB_PID 0x0009

enum { FJ_ITF_CDC = 0, FJ_ITF_CDC_DATA, FJ_ITF_RESET, FJ_ITF_COUNT };

#define FJ_EP_CDC_NOTIF 0x81
#define FJ_EP_CDC_OUT   0x02
#define FJ_EP_CDC_IN    0x82

#define FJ_CONFIG_LEN (TUD_CONFIG_DESC_LEN + TUD_CDC_DESC_LEN + 9)

static const tusb_desc_device_t fj_desc_device = {
  .bLength = sizeof(tusb_desc_device_t),
  .bDescriptorType = TUSB_DESC_DEVICE,
  .bcdUSB = 0x0200,
  .bDeviceClass = TUSB_CLASS_MISC,
  .bDeviceSubClass = MISC_SUBCLASS_COMMON,
  .bDeviceProtocol = MISC_PROTOCOL_IAD,
  .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
  .idVendor = FJ_USB_VID,
  .idProduct = FJ_USB_PID,
  .bcdDevice = 0x0100,
  .iManufacturer = 1,
  .iProduct = 2,
  .iSerialNumber = 3,
  .bNumConfigurations = 1
};

static const uint8_t fj_desc_config[] = {
  TUD_CONFIG_DESCRIPTOR(1, FJ_ITF_COUNT, 0, FJ_CONFIG_LEN, 0, 250),
  TUD_CDC_DESCRIPTOR(FJ_ITF_CDC, 4, FJ_EP_CDC_NOTIF, 8, FJ_EP_CDC_OUT, FJ_EP_CDC_IN, 64),
  // The reset interface: no endpoints
  9, TUSB_DESC_INTERFACE, FJ_ITF_RESET, 0, 0, TUSB_CLASS_VENDOR_SPECIFIC, RESET_INTERFACE_SUBCLASS, RESET_INTERFACE_PROTOCOL, 5
};

static char fj_serial[2 * PICO_UNIQUE_BOARD_ID_SIZE_BYTES + 1];

static const char* const fj_strings[] = {
  0,
  "pico-zxspectrum",
  "ZX Spectrum for the Fruit Jam",
  fj_serial,
  "Control port",
  "Reset"
};

const uint8_t* tud_descriptor_device_cb(void) {
  return (const uint8_t*)&fj_desc_device;
}

const uint8_t* tud_descriptor_configuration_cb(uint8_t index) {
  (void)index;
  return fj_desc_config;
}

const uint16_t* tud_descriptor_string_cb(uint8_t index, uint16_t langid) {
  (void)langid;
  static uint16_t d[40];
  uint32_t n;
  if (index == 0) {
    d[1] = 0x0409;
    n = 1;
  }
  else {
    if (index >= sizeof(fj_strings) / sizeof(fj_strings[0])) return 0;
    const char* s = fj_strings[index];
    n = strlen(s);
    if (n > 39) n = 39;
    for (uint32_t i = 0; i < n; ++i) d[1 + i] = s[i];
  }
  d[0] = (uint16_t)((TUSB_DESC_STRING << 8) | (2 * n + 2));
  return d;
}

// ---- The reset interface

static uint8_t fj_reset_itf = 0xff;
static volatile bool fj_restart;
static volatile uint32_t fj_restart_at;

bool fj_usb_restart_due(void) {
  return fj_restart && (int32_t)(time_us_32() - fj_restart_at) >= 0;
}

static void fj_reset_init(void) {}

static void fj_reset_reset(uint8_t rhport) {
  (void)rhport;
  fj_reset_itf = 0xff;
}

static uint16_t fj_reset_open(uint8_t rhport, const tusb_desc_interface_t* d, uint16_t max_len) {
  (void)rhport;
  TU_VERIFY(d->bInterfaceClass == TUSB_CLASS_VENDOR_SPECIFIC &&
            d->bInterfaceSubClass == RESET_INTERFACE_SUBCLASS &&
            d->bInterfaceProtocol == RESET_INTERFACE_PROTOCOL, 0);
  TU_VERIFY(max_len >= sizeof(tusb_desc_interface_t), 0);
  fj_reset_itf = d->bInterfaceNumber;
  return sizeof(tusb_desc_interface_t);
}

static bool fj_reset_control(uint8_t rhport, uint8_t stage, const tusb_control_request_t* r) {
  if (stage != CONTROL_STAGE_SETUP) return true;
  if (r->wIndex != fj_reset_itf) return false;
  if (r->bRequest == RESET_REQUEST_BOOTSEL) {
    // wValue: bit 7 set and the activity LED GPIO in the bits 0 to 6 (not used here)
    rom_reset_usb_boot_extra(-1, 0, false);
    return true;
  }
  if (r->bRequest == RESET_REQUEST_FLASH) {
    // The restart is made by the main loop 100 ms from now (fj_usb_restart_due), after the answer
    // has gone out. watchdog_reboot here would set the watchdog to 100 ms and the main loop,
    // which feeds it, would then keep the board running until the next stall of more than
    // 100 ms (a file load), and restart it there
    fj_restart_at = time_us_32() + 100000;
    fj_restart = true;
    return tud_control_status(rhport, r);
  }
  return false;
}

static bool fj_reset_xfer(uint8_t rhport, uint8_t ep, xfer_result_t result, uint32_t n) {
  (void)rhport; (void)ep; (void)result; (void)n;
  return true;
}

static const usbd_class_driver_t fj_reset_driver = {
  .name = "reset",
  .init = fj_reset_init,
  .deinit = 0,
  .reset = fj_reset_reset,
  .open = fj_reset_open,
  .control_xfer_cb = fj_reset_control,
  .xfer_cb = fj_reset_xfer,
  .sof = 0
};

const usbd_class_driver_t* usbd_app_driver_get_cb(uint8_t* count) {
  *count = 1;
  return &fj_reset_driver;
}

// 1200 baud: to BOOTSEL, as for the Arduino boards
void tud_cdc_line_coding_cb(uint8_t itf, const cdc_line_coding_t* coding) {
  (void)itf;
  if (coding->bit_rate == 1200) rom_reset_usb_boot_extra(-1, 0, false);
}

// The port opened or closed (DTR)
static volatile uint32_t fj_drops;

void tud_cdc_line_state_cb(uint8_t itf, bool dtr, bool rts) {
  (void)itf; (void)rts;
  if (!dtr) ++fj_drops;
}

uint32_t fj_usb_drops(void) { return fj_drops; }

// ---- The task in an interrupt

static uint fj_usb_irq;
static volatile uint32_t fj_usb_lock;

static void fj_usb_irq_handler(void) {
  tud_task();
}

static int64_t fj_usb_alarm(alarm_id_t id, void* user) {
  (void)id; (void)user;
  irq_set_pending(fj_usb_irq);
  return 1000;
}

void fj_usb_device_init(void) {
  pico_get_unique_board_id_string(fj_serial, sizeof(fj_serial));
  tud_init(BOARD_TUD_RHPORT);
  fj_usb_irq = user_irq_claim_unused(true);
  irq_set_exclusive_handler(fj_usb_irq, fj_usb_irq_handler);
  irq_set_priority(fj_usb_irq, PICO_LOWEST_IRQ_PRIORITY);
  irq_set_enabled(fj_usb_irq, true);
  add_alarm_in_us(1000, fj_usb_alarm, 0, true);
}

static inline void fj_lock(void) { irq_set_enabled(fj_usb_irq, false); }
static inline void fj_unlock(void) { irq_set_enabled(fj_usb_irq, true); }

bool fj_usb_connected(void) {
  fj_lock();
  const bool r = tud_cdc_connected();
  fj_unlock();
  return r;
}

uint32_t fj_usb_read(uint8_t* buf, uint32_t n) {
  fj_lock();
  const uint32_t r = tud_cdc_available() ? tud_cdc_read(buf, n) : 0;
  fj_unlock();
  return r;
}

uint32_t fj_usb_write(const uint8_t* buf, uint32_t n) {
  fj_lock();
  uint32_t r = 0;
  if (tud_cdc_connected()) {
    r = tud_cdc_write(buf, n);
    tud_cdc_write_flush();
  }
  fj_unlock();
  return r;
}

uint32_t fj_usb_write_space(void) {
  fj_lock();
  const uint32_t r = tud_cdc_connected() ? tud_cdc_write_available() : 0;
  fj_unlock();
  return r;
}

int fj_usb_peek(void) {
  fj_lock();
  uint8_t c;
  const int r = tud_cdc_available() && tud_cdc_peek(&c) ? c : -1;
  fj_unlock();
  return r;
}

void fj_usb_write_clear(void) {
  fj_lock();
  tud_cdc_write_clear();
  fj_unlock();
}

void fj_usb_flush(void) {
  fj_lock();
  tud_cdc_write_flush();
  fj_unlock();
}
