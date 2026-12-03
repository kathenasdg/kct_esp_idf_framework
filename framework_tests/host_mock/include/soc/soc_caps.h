///
/// @file soc_caps.h
///
/// @brief Model an ESP32-S3 with three SPI peripheral controllers.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once
// Chip capability flags are injected at build time to exercise optional feature
// paths.

#define SOC_SPI_PERIPH_NUM 3
#define SOC_LCD_RGB_SUPPORTED 1
#define SOC_RMT_MEM_WORDS_PER_CHANNEL 48

// End of file.
