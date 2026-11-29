///
/// @file esp_audio_simple_dec.h
///
/// @brief Host mock of the compressed audio decoder interface.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    ESP_AUDIO_SIMPLE_DEC_TYPE_NONE = 0,
    ESP_AUDIO_SIMPLE_DEC_TYPE_MP3 = 1,
    ESP_AUDIO_SIMPLE_DEC_TYPE_OGG = 2
} esp_audio_simple_dec_type_t;

typedef enum {
    ESP_AUDIO_ERR_OK = 0,
    ESP_AUDIO_ERR_FAIL = -1,
    ESP_AUDIO_ERR_DATA_LACK = -3,
    ESP_AUDIO_ERR_BUFF_NOT_ENOUGH = -8
} esp_audio_err_t;

typedef struct mock_audio_decoder *esp_audio_simple_dec_handle_t;

typedef struct {
    esp_audio_simple_dec_type_t dec_type;
    bool use_frame_dec;
} esp_audio_simple_dec_cfg_t;

typedef struct {
    uint8_t *buffer;
    uint32_t len;
    bool eos;
    uint32_t consumed;
} esp_audio_simple_dec_raw_t;

typedef struct {
    uint8_t *buffer;
    uint32_t len;
    uint32_t needed_size;
    uint32_t decoded_size;
} esp_audio_simple_dec_out_t;

typedef struct {
    uint32_t sample_rate;
    uint8_t bits_per_sample;
    uint8_t channel;
} esp_audio_simple_dec_info_t;

esp_audio_err_t esp_audio_simple_check_audio_type(
    esp_audio_simple_dec_type_t type);
esp_audio_err_t esp_audio_simple_dec_open(esp_audio_simple_dec_cfg_t *cfg,
    esp_audio_simple_dec_handle_t *handle);
esp_audio_err_t esp_audio_simple_dec_process(
    esp_audio_simple_dec_handle_t handle, esp_audio_simple_dec_raw_t *raw,
    esp_audio_simple_dec_out_t *frame);
esp_audio_err_t esp_audio_simple_dec_get_info(
    esp_audio_simple_dec_handle_t handle, esp_audio_simple_dec_info_t *info);
void esp_audio_simple_dec_close(esp_audio_simple_dec_handle_t handle);

// End of file.
