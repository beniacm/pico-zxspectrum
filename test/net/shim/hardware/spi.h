// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
/* hardware/spi.h for test_jobs.c: the SPI of FruitJamWifi.c goes to the fake ESP of the test. */
#pragma once
#include <stdint.h>
#include <stddef.h>
typedef struct spi_inst spi_inst_t;
#define spi1 ((spi_inst_t*)1)
#define spi0 ((spi_inst_t*)0)
typedef enum { SPI_CPOL_0 = 0, SPI_CPOL_1 = 1 } spi_cpol_t;
typedef enum { SPI_CPHA_0 = 0, SPI_CPHA_1 = 1 } spi_cpha_t;
typedef enum { SPI_LSB_FIRST = 0, SPI_MSB_FIRST = 1 } spi_order_t;
#ifdef __cplusplus
extern "C" {
#endif
static inline unsigned spi_init(spi_inst_t* s, unsigned baud) { (void)s; return baud; }
static inline void spi_set_format(spi_inst_t* s, unsigned bits, spi_cpol_t p, spi_cpha_t h, spi_order_t o) { (void)s; (void)bits; (void)p; (void)h; (void)o; }
int spi_write_blocking(spi_inst_t* s, const uint8_t* src, size_t len);
int spi_read_blocking(spi_inst_t* s, uint8_t tx, uint8_t* dst, size_t len);
#ifdef __cplusplus
}
#endif
