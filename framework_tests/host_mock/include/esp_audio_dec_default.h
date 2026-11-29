///
/// @file esp_audio_dec_default.h
///
/// @brief Host mocks of Espressif's default audio decoder registry.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once

#include "esp_audio_simple_dec.h"

esp_audio_err_t esp_audio_dec_register_default(void);
void esp_audio_dec_unregister_default(void);

// End of file.
