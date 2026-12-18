// Minimal host stand-in for the pico-extras header
// On the Pico these are offsets into the PIO program, here they only need to differ
#pragma once

#define COMPOSABLE_COLOR_RUN 0xc001u
#define COMPOSABLE_EOL_SKIP_ALIGN 0xc002u
#define COMPOSABLE_RAW_RUN 0xc003u
#define COMPOSABLE_RAW_1P 0xc004u
#define COMPOSABLE_RAW_2P 0xc005u
