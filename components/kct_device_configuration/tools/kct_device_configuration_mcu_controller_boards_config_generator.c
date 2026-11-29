///
/// @file kct_device_configuration_mcu_controller_boards_config_generator.c
///
/// @brief Convert MCU controller-board YAML profiles into C configuration.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <ctype.h>
#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "kct_device_configuration_yaml_common.h"

/// @brief Maximum length of an MCU-board YAML scalar in this generator.
enum { TEXT_CAPACITY = 160 };

/// @brief Unique index of each required MCU-board YAML field.
/// @details The complete mask can therefore detect missing and repeated keys.
typedef enum {
    FIELD_DEVICE_ID = 0,
    FIELD_DEVICE_NAME,
    FIELD_MANUFACTURER,
    FIELD_DEVICE_MODEL,
    FIELD_REVISION,
    FIELD_CHIP,
    FIELD_MODULE,
    FIELD_PROFILE,
    FIELD_DIGITAL,
    FIELD_ANALOG,
    FIELD_I2C_SDA,
    FIELD_I2C_SCL,
    FIELD_SPI_CS,
    FIELD_SPI_SCK,
    FIELD_SPI_MOSI,
    FIELD_SPI_MISO,
    FIELD_UART_TX,
    FIELD_UART_RX,
    FIELD_ONBOARD_LED,
    FIELD_RGB_LED_DATA,
    FIELD_CURRENT_SENSE_OUTPUT,
    FIELD_SD_CARD_SPI_HOST,
    FIELD_SD_CARD_CHIP_SELECT,
    FIELD_SD_CARD_COMMAND,
    FIELD_SD_CARD_CLOCK,
    FIELD_SD_CARD_DATA_ZERO,
    FIELD_USB_DATA_PLUS,
    FIELD_USB_DATA_MINUS,
    FIELD_MINIMUM_FLASH_BYTES,
    FIELD_MINIMUM_ACCESSIBLE_PSRAM_BYTES,
    FIELD_ESP_NOW_SUPPORT,
    FIELD_WIFI_SUPPORT,
    FIELD_BLUETOOTH_CLASSIC_SUPPORT,
    FIELD_BLUETOOTH_BLE_SUPPORT,
    FIELD_COUNT
} config_field;

typedef struct {
    char device_id[TEXT_CAPACITY];
    char device_name[TEXT_CAPACITY];
    char manufacturer[TEXT_CAPACITY];
    char device_model[TEXT_CAPACITY];
    char revision[TEXT_CAPACITY];
    char chip[TEXT_CAPACITY];
    char module[TEXT_CAPACITY];
    char profile[TEXT_CAPACITY];
    char sd_card_spi_host[TEXT_CAPACITY];
    char esp_now_support[TEXT_CAPACITY];
    char wifi_support[TEXT_CAPACITY];
    char bluetooth_classic_support[TEXT_CAPACITY];
    char bluetooth_ble_support[TEXT_CAPACITY];
    int minimum_flash_bytes;
    int minimum_accessible_psram_bytes;
    int digital[14];
    int analog[6];
    int i2c_sda;
    int i2c_scl;
    int spi_cs;
    int spi_sck;
    int spi_mosi;
    int spi_miso;
    int uart_tx;
    int uart_rx;
    int onboard_led;
    int fixed_gpio[8];
    uint64_t seen_fields;
} board_config;

typedef enum {
    FIELD_KIND_STRING,
    FIELD_KIND_INTEGER,
    FIELD_KIND_LIST14,
    FIELD_KIND_LIST6,
    FIELD_KIND_NONNEGATIVE_BYTES
} field_kind;

typedef struct {
    const char *section;
    const char *key;
    config_field field;
    field_kind kind;
} field_descriptor;

/// @brief Map supported YAML entries onto typed MCU-board storage.
/// @details The descriptors map source section/key pairs onto typed
/// board_config members, including the fixed-size pin arrays.
static const field_descriptor field_descriptors[] = {
    {"device", "id", FIELD_DEVICE_ID, FIELD_KIND_STRING},
    {"device", "name", FIELD_DEVICE_NAME, FIELD_KIND_STRING},
    {"device", "manufacturer", FIELD_MANUFACTURER, FIELD_KIND_STRING},
    {"device", "model", FIELD_DEVICE_MODEL, FIELD_KIND_STRING},
    {"device", "revision", FIELD_REVISION, FIELD_KIND_STRING},
    {"device", "chip", FIELD_CHIP, FIELD_KIND_STRING},
    {"device", "module", FIELD_MODULE, FIELD_KIND_STRING},
    {"device", "profile", FIELD_PROFILE, FIELD_KIND_STRING},
    {"wireless", "esp_now", FIELD_ESP_NOW_SUPPORT, FIELD_KIND_STRING},
    {"wireless", "wifi", FIELD_WIFI_SUPPORT, FIELD_KIND_STRING},
    {"wireless", "bluetooth_classic", FIELD_BLUETOOTH_CLASSIC_SUPPORT,
        FIELD_KIND_STRING},
    {"wireless", "bluetooth_ble", FIELD_BLUETOOTH_BLE_SUPPORT,
        FIELD_KIND_STRING},
    {"requirements", "minimum_flash_bytes", FIELD_MINIMUM_FLASH_BYTES,
        FIELD_KIND_NONNEGATIVE_BYTES},
    {"requirements", "minimum_accessible_psram_bytes",
        FIELD_MINIMUM_ACCESSIBLE_PSRAM_BYTES, FIELD_KIND_NONNEGATIVE_BYTES},
    {"pins", "i2c_sda", FIELD_I2C_SDA, FIELD_KIND_INTEGER},
    {"pins", "i2c_scl", FIELD_I2C_SCL, FIELD_KIND_INTEGER},
    {"pins", "spi_cs", FIELD_SPI_CS, FIELD_KIND_INTEGER},
    {"pins", "spi_sck", FIELD_SPI_SCK, FIELD_KIND_INTEGER},
    {"pins", "spi_mosi", FIELD_SPI_MOSI, FIELD_KIND_INTEGER},
    {"pins", "spi_miso", FIELD_SPI_MISO, FIELD_KIND_INTEGER},
    {"pins", "uart_tx", FIELD_UART_TX, FIELD_KIND_INTEGER},
    {"pins", "uart_rx", FIELD_UART_RX, FIELD_KIND_INTEGER},
    {"pins", "onboard_led", FIELD_ONBOARD_LED, FIELD_KIND_INTEGER},
    {"fixed_gpio", "rgb_led_data", FIELD_RGB_LED_DATA, FIELD_KIND_INTEGER},
    {"fixed_gpio", "current_sense_output", FIELD_CURRENT_SENSE_OUTPUT,
        FIELD_KIND_INTEGER},
    {"storage", "sd_card_spi_host", FIELD_SD_CARD_SPI_HOST,
        FIELD_KIND_STRING},
    {"fixed_gpio", "sd_card_chip_select", FIELD_SD_CARD_CHIP_SELECT,
        FIELD_KIND_INTEGER},
    {"fixed_gpio", "sd_card_command", FIELD_SD_CARD_COMMAND,
        FIELD_KIND_INTEGER},
    {"fixed_gpio", "sd_card_clock", FIELD_SD_CARD_CLOCK, FIELD_KIND_INTEGER},
    {"fixed_gpio", "sd_card_data_zero", FIELD_SD_CARD_DATA_ZERO,
        FIELD_KIND_INTEGER},
    {"fixed_gpio", "usb_data_plus", FIELD_USB_DATA_PLUS, FIELD_KIND_INTEGER},
    {"fixed_gpio", "usb_data_minus", FIELD_USB_DATA_MINUS, FIELD_KIND_INTEGER},
    {"pins", "digital", FIELD_DIGITAL, FIELD_KIND_LIST14},
    {"pins", "analog", FIELD_ANALOG, FIELD_KIND_LIST6},
};

/// @brief Compute the bit used to track one MCU-board schema field.
/// @details Each field has one position in the seen-fields mask, making missing
/// or duplicated keys detectable.
/// @param field Identifier of the field.
/// @return Its 64-bit bit mask.
static uint64_t field_bit(config_field field)
{
    return UINT64_C(1) << field;
}

/// @brief Convert one validated wireless entry to its generated C name.
static const char *wireless_support_enum(const char *value)
{
    if(strcmp(value, "supported") == 0) {
        return "KCT_MCU_CONTROLLER_BOARDS_WIRELESS_SUPPORTED";
    }
    if(strcmp(value, "not_supported") == 0) {
        return "KCT_MCU_CONTROLLER_BOARDS_WIRELESS_NOT_SUPPORTED";
    }
    return "KCT_MCU_CONTROLLER_BOARDS_WIRELESS_AUTO";
}

/// @brief Decode one MCU-board YAML mapping entry.
/// @details The schema table names the destination member and accepted type;
/// arrays use exact pin counts for digital and analogue headers.
/// @param config Accumulated board profile data.
/// @param section YAML section name.
/// @param key YAML field name.
/// @param value Scalar or bracketed integer list text.
/// @return true if the entry is recognised and valid.
static char *string_field_storage(board_config *config, config_field field)
{
    switch(field) {
        case FIELD_DEVICE_ID:
            return config->device_id;
        case FIELD_DEVICE_NAME:
            return config->device_name;
        case FIELD_MANUFACTURER:
            return config->manufacturer;
        case FIELD_DEVICE_MODEL:
            return config->device_model;
        case FIELD_REVISION:
            return config->revision;
        case FIELD_CHIP:
            return config->chip;
        case FIELD_MODULE:
            return config->module;
        case FIELD_PROFILE:
            return config->profile;
        case FIELD_SD_CARD_SPI_HOST:
            return config->sd_card_spi_host;
        case FIELD_ESP_NOW_SUPPORT:
            return config->esp_now_support;
        case FIELD_WIFI_SUPPORT:
            return config->wifi_support;
        case FIELD_BLUETOOTH_CLASSIC_SUPPORT:
            return config->bluetooth_classic_support;
        case FIELD_BLUETOOTH_BLE_SUPPORT:
            return config->bluetooth_ble_support;
        default:
            return NULL;
    }
}

static int *integer_field_storage(board_config *config, config_field field)
{
    switch(field) {
        case FIELD_MINIMUM_FLASH_BYTES:
            return &config->minimum_flash_bytes;
        case FIELD_MINIMUM_ACCESSIBLE_PSRAM_BYTES:
            return &config->minimum_accessible_psram_bytes;
        case FIELD_I2C_SDA:
            return &config->i2c_sda;
        case FIELD_I2C_SCL:
            return &config->i2c_scl;
        case FIELD_SPI_CS:
            return &config->spi_cs;
        case FIELD_SPI_SCK:
            return &config->spi_sck;
        case FIELD_SPI_MOSI:
            return &config->spi_mosi;
        case FIELD_SPI_MISO:
            return &config->spi_miso;
        case FIELD_UART_TX:
            return &config->uart_tx;
        case FIELD_UART_RX:
            return &config->uart_rx;
        case FIELD_ONBOARD_LED:
            return &config->onboard_led;
        case FIELD_RGB_LED_DATA:
            return &config->fixed_gpio[0];
        case FIELD_CURRENT_SENSE_OUTPUT:
            return &config->fixed_gpio[1];
        case FIELD_SD_CARD_CHIP_SELECT:
            return &config->fixed_gpio[2];
        case FIELD_SD_CARD_COMMAND:
            return &config->fixed_gpio[3];
        case FIELD_SD_CARD_CLOCK:
            return &config->fixed_gpio[4];
        case FIELD_SD_CARD_DATA_ZERO:
            return &config->fixed_gpio[5];
        case FIELD_USB_DATA_PLUS:
            return &config->fixed_gpio[6];
        case FIELD_USB_DATA_MINUS:
            return &config->fixed_gpio[7];
        case FIELD_DIGITAL:
            return config->digital;
        case FIELD_ANALOG:
            return config->analog;
        default:
            return NULL;
    }
}

static bool assign_field(
    board_config *config,
    const char *section,
    const char *key,
    const char *value)
{
    const field_descriptor *descriptor = NULL;
    for(size_t i = 0u; i < sizeof(field_descriptors) /
        sizeof(field_descriptors[0]); ++i) {
        const field_descriptor *candidate = &field_descriptors[i];

        if(strcmp(section, candidate->section) == 0 &&
            strcmp(key, candidate->key) == 0) {
                descriptor = candidate;
                break;
        }
    }

    if(descriptor == NULL) {
        fprintf(stderr, "Unknown YAML key: %s.%s\n", section, key);
        return false;
    }

    const config_field field = descriptor->field;
    // Repeating an otherwise valid YAML key would silently override
    // earlier wiring unless duplicate fields were explicitly rejected.
    if((config->seen_fields & field_bit(field)) != 0u) {
        fprintf(stderr, "Duplicate YAML key: %s.%s\n", section, key);
        return false;
    }

    bool valid = false;
    switch (descriptor->kind) {
        case FIELD_KIND_STRING:
            valid = kct_device_configuration_yaml_copy_scalar(
                string_field_storage(config, field), TEXT_CAPACITY, value);
            break;
        case FIELD_KIND_INTEGER:
            valid = kct_device_configuration_yaml_parse_integer(
                value, integer_field_storage(config, field), -1L, 63L);
            break;
        case FIELD_KIND_LIST14:
            valid = kct_device_configuration_yaml_parse_integer_list(
                value, integer_field_storage(config, field), 14u, -1L, 63L);
            break;
        case FIELD_KIND_NONNEGATIVE_BYTES:
            valid = kct_device_configuration_yaml_parse_integer(
                value, integer_field_storage(config, field), 0L, 1073741824L);
            break;
        case FIELD_KIND_LIST6:
            valid = kct_device_configuration_yaml_parse_integer_list(
                value, integer_field_storage(config, field), 6u, -1L, 63L);
            break;
    }

    if(!valid) {
        fprintf(stderr, "Invalid YAML value: %s.%s\n", section, key);
        return false;
    }

    config->seen_fields |= field_bit(field);

    return true;
}

/// @brief Validate a complete MCU-controller-board YAML profile.
/// @details Require every documented field, a recognised profile name and a
/// supported chip declaration; named boards must request ESP32-S3.
/// @param path Selected YAML file.
/// @param config Receives parsed board values.
/// @return true for a complete profile matching the schema.
static bool parse_config(const char *path, board_config *config)
{
    kct_device_configuration_yaml_reader reader;
    if(!kct_device_configuration_yaml_open(&reader, path, TEXT_CAPACITY)) {
        return false;
    }

    memset(config, 0, sizeof(*config));
    // Every field in the MCU schema is mandatory, even if its pin is -1.
    const uint64_t required_fields = (UINT64_C(1) << FIELD_COUNT) - UINT64_C(1);
    kct_device_configuration_yaml_entry entry;
    while(kct_device_configuration_yaml_next(&reader, &entry)) {
        if(!assign_field(config, entry.section, entry.key, entry.value)) {
            kct_device_configuration_yaml_invalid_entry(&reader);
            break;
        }
    }

    bool success = kct_device_configuration_yaml_close(&reader);
    if(success && config->seen_fields != required_fields) {
        fprintf(stderr, "YAML configuration is incomplete (seen 0x%" PRIx64
            ", required 0x%" PRIx64 ")\n",
                      config->seen_fields,
                      required_fields);
        success = false;
    }

    if(success && strcmp(config->esp_now_support, "auto") != 0 &&
        strcmp(config->esp_now_support, "supported") != 0 &&
        strcmp(config->esp_now_support, "not_supported") != 0) {
        fprintf(stderr, "wireless.esp_now must be auto, supported "
            "or not_supported\n");
        success = false;
    }

    // All three radio types have the same simple capability vocabulary.
    const char *names[] = {"wifi", "bluetooth_classic", "bluetooth_ble"};
    const char *values[] = {config->wifi_support,
        config->bluetooth_classic_support, config->bluetooth_ble_support};
    for(size_t i = 0u; success && i < 3u; ++i) {
        if(strcmp(values[i], "auto") != 0 &&
            strcmp(values[i], "supported") != 0 &&
            strcmp(values[i], "not_supported") != 0) {
            fprintf(stderr, "wireless.%s must be auto, supported "
                "or not_supported\n", names[i]);
            success = false;
        }
    }

    // ESP32-S3 chips have BLE but cannot run Bluetooth Classic.
    if(success && strcmp(config->chip, "ESP32-S3") == 0 &&
        strcmp(config->bluetooth_classic_support, "supported") == 0) {
        fprintf(stderr, "ESP32-S3 does not support Bluetooth Classic\n");
        success = false;
    }

    // An SPI host must be declared, never inferred from peripheral counts.
    // A board without an SD card must explicitly use none.
    const bool host_none = strcmp(config->sd_card_spi_host, "none") == 0;
    const bool host_spi2 = strcmp(config->sd_card_spi_host, "spi2") == 0;
    const bool host_spi3 = strcmp(config->sd_card_spi_host, "spi3") == 0;
    if(success && !host_none && !host_spi2 && !host_spi3) {
        fprintf(stderr, "storage.sd_card_spi_host must be "
            "none, spi2 or spi3\n");
        success = false;
    }
    // Refuse incomplete or contradictory board storage descriptions.
    // Indices 2..5 are CS, MOSI, SCK and MISO in the fixed GPIO list.
    bool any_sd_gpio = false;
    bool all_sd_gpio = true;
    for(size_t i = 2u; i <= 5u; i++) {
        any_sd_gpio = any_sd_gpio || config->fixed_gpio[i] >= 0;
        all_sd_gpio = all_sd_gpio && config->fixed_gpio[i] >= 0;
    }
    if(success && (any_sd_gpio != all_sd_gpio ||
        (host_none && any_sd_gpio) ||
        (!host_none && !all_sd_gpio))) {
        fprintf(stderr, "SD-card SPI host and four GPIOs must "
            "be configured together\n");
        success = false;
    }

    if(success && strcmp(config->device_id, "") == 0) {
        fprintf(stderr, "device.id must not be empty\n");
        success = false;
    }

    if(success && strcmp(config->profile, "generic") != 0 &&
        strcmp(config->profile, "espduino_s3") != 0 &&
        strcmp(config->profile, "keyestudio_esp32_s3_pro") != 0 &&
        strcmp(config->profile, "guition_jc4827w543c") != 0 &&
        strcmp(config->profile, "waveshare_esp32_s3_touch_lcd_4b") != 0) {
        fprintf(stderr, "Unsupported device.profile '%s'\n", config->profile);
        success = false;
    }

    if(success && strcmp(config->chip, "any") != 0 &&
        strcmp(config->chip, "ESP32-S3") != 0) {
        fprintf(stderr,
            "Unsupported device.chip '%s' (supported: any, ESP32-S3)\n",
                config->chip);
        success = false;
    }

    if(success && strcmp(config->profile, "generic") != 0 &&
        strcmp(config->chip, "ESP32-S3") != 0) {
        fprintf(stderr, "Named profiles must use device.chip: ESP32-S3\n");
        success = false;
    }

    return success;
}

/// @brief Write a C array initializer for GPIO values.
/// @details Render every pin as gpio_num_t, including -1 entries which
/// represent unavailable or undocumented assignments.
/// @param output Generated C output.
/// @param values Array of GPIO numbers.
/// @param count Number of entries to emit.
/// @return true if the entire array is written.
static bool emit_integer_array(FILE *output, const int *values, size_t count)
{
    if(fputc('{', output) == EOF) {
        return false;
    }

    for(size_t index = 0u; index < count; index++) {
        const char *separator = index == 0u ? " " : ", ";

        if(index != 0u && index % 6u == 0u) {
            separator = ",\n            ";
        }

        if(fprintf(output, "%s%d", separator, values[index]) < 0) {
            return false;
        }
    }

    return fputs(" }", output) >= 0;
}

/// @brief Generate the MCU board configuration C object.
/// @details Convert the YAML board identifier to a public enum, emit immutable
/// metadata and pin arrays, and delete partial output after write errors.
/// @param output_path Generated C source filename.
/// @param config Validated board values.
/// @return true if the file was successfully generated.
static bool generate_source(const char *output_path, const board_config *config)
{
    FILE *output = fopen(output_path, "w");
    if(output == NULL) {
        fprintf(stderr, "Could not create generated C source '%s'\n",
            output_path);
        return false;
    }

    // Convert the validated YAML profile id into its stable public C enum.
    const char *profile_enum = "KCT_MCU_CONTROLLER_BOARDS_MODEL_GENERIC";
    if(strcmp(config->profile, "espduino_s3") == 0) {
        profile_enum = "KCT_MCU_CONTROLLER_BOARDS_MODEL_ESPDUINO_S3";
    } else if(strcmp(config->profile, "keyestudio_esp32_s3_pro") == 0) {
        profile_enum =
            "KCT_MCU_CONTROLLER_BOARDS_MODEL_KEYESTUDIO_ESP32_S3_PRO";
    } else if(strcmp(config->profile, "guition_jc4827w543c") == 0) {
        profile_enum = "KCT_MCU_CONTROLLER_BOARDS_MODEL_GUITION_JC4827W543C";
    } else if(strcmp(config->profile,
        "waveshare_esp32_s3_touch_lcd_4b") == 0) {
        profile_enum =
            "KCT_MCU_CONTROLLER_BOARDS_MODEL_WAVESHARE_ESP32_S3_TOUCH_LCD_4B";
    }

    const char *esp_now_enum = "KCT_MCU_CONTROLLER_BOARDS_ESP_NOW_AUTO";
    if(strcmp(config->esp_now_support, "supported") == 0) {
        esp_now_enum = "KCT_MCU_CONTROLLER_BOARDS_ESP_NOW_SUPPORTED";
    } else if(strcmp(config->esp_now_support, "not_supported") == 0) {
        esp_now_enum = "KCT_MCU_CONTROLLER_BOARDS_ESP_NOW_NOT_SUPPORTED";
    }

    const char *sd_spi_enum =
        "KCT_MCU_CONTROLLER_BOARDS_SD_CARD_SPI_HOST_NONE";
    if(strcmp(config->sd_card_spi_host, "spi2") == 0) {
        sd_spi_enum = "KCT_MCU_CONTROLLER_BOARDS_SD_CARD_SPI_HOST_SPI2";
    } else if(strcmp(config->sd_card_spi_host, "spi3") == 0) {
        sd_spi_enum = "KCT_MCU_CONTROLLER_BOARDS_SD_CARD_SPI_HOST_SPI3";
    }

    bool success = true;
    // Stop emitting when an output operation fails; a partial C file is
    // removed below so it cannot be mistaken for a completed build product.
    success = success && fprintf(output,
        "// Generated from a device YAML file. Do not edit this "
        "file directly.\n"
        "#include \"kct_device_configuration_mcu_controller_boards.h\"\n\n"
        "const %s\n    %s = {\n",
        "kct_device_configuration_mcu_controller_boards_build_configuration",
        "kct_device_configuration_mcu_controller_boards_build_config") >= 0;
    success = success && fprintf(output, "    .device_id = ") >= 0 &&
        kct_device_configuration_yaml_emit_c_string(output, config->device_id);
    success = success && fprintf(output, ",\n    .device_name = ") >= 0 &&
        kct_device_configuration_yaml_emit_c_string(output,
            config->device_name);
    success = success && fprintf(output, ",\n    .manufacturer = ") >= 0 &&
        kct_device_configuration_yaml_emit_c_string(output,
            config->manufacturer);
    success = success && fprintf(output, ",\n    .device_model = ") >= 0 &&
        kct_device_configuration_yaml_emit_c_string(output,
            config->device_model);
    success = success && fprintf(output, ",\n    .hardware_revision = ") >=
        0 && kct_device_configuration_yaml_emit_c_string(output,
            config->revision);
    success = success && fprintf(output, ",\n    .microcontroller_chip = ") >=
        0 && kct_device_configuration_yaml_emit_c_string(output, config->chip);
    success = success && fprintf(output, ",\n    .microcontroller_module = ")
        >= 0 && kct_device_configuration_yaml_emit_c_string(output,
            config->module);
    success = success && fprintf(output,
        ",\n    .minimum_flash_bytes = %du,\n    "
            ".minimum_accessible_psram_bytes = %du",
        config->minimum_flash_bytes, config->minimum_accessible_psram_bytes) >=
            0;
    success = success && fprintf(output,
        ",\n    .esp_now_support = %s,\n"
        "    .wifi_support = %s,\n"
        "    .bluetooth_classic_support = %s,\n"
        "    .bluetooth_ble_support = %s,\n"
        "    .sd_card_spi_host = %s,\n"
        "    .board_model = %s,\n    .pin_mapping = {\n"
        "        .digital_gpio_numbers = ", esp_now_enum,
        wireless_support_enum(config->wifi_support),
        wireless_support_enum(config->bluetooth_classic_support),
        wireless_support_enum(config->bluetooth_ble_support),
        sd_spi_enum, profile_enum) >= 0;
    success = success && emit_integer_array(output, config->digital, 14u);
    success = success && fprintf(output, ",\n        .analog_gpio_numbers = ")
        >= 0;
    success = success && emit_integer_array(output, config->analog, 6u);
    success = success && fprintf(output,
        ",\n        .i2c_data_gpio_number = %d,\n"
        "        .i2c_clock_gpio_number = %d,\n"
        "        .spi_chip_select_gpio_number = %d,\n"
        "        .spi_clock_gpio_number = %d,\n"
        "        .spi_controller_out_gpio_number = %d,\n"
        "        .spi_controller_in_gpio_number = %d,\n"
        "        .uart_transmit_gpio_number = %d,\n"
        "        .uart_receive_gpio_number = %d,\n"
        "        .onboard_led_gpio_number = %d\n"
        "    },\n    .fixed_gpio_numbers = ",
        config->i2c_sda, config->i2c_scl, config->spi_cs, config->spi_sck,
        config->spi_mosi, config->spi_miso, config->uart_tx, config->uart_rx,
        config->onboard_led) >= 0;
    success = success && emit_integer_array(output, config->fixed_gpio, 8u);
    success = success && fprintf(output, "\n};\n") >= 0;

    return kct_device_configuration_yaml_finish_output(output,
        output_path, success);
}

/// @brief Run the MCU-controller-board profile generator.
/// @details Require an input and output filename, verify device.id matches
/// device.profile and reject any failed parsing or emission.
/// @param argument_count Command-line argument count.
/// @param arguments Program name and input/output paths.
/// @return EXIT_SUCCESS or EXIT_FAILURE according to generation outcome.
int main(int argument_count, char **arguments)
{
    if(argument_count != 3) {
        fprintf(stderr,
            "Usage: %s <device.yaml> <generated_config.c>\n", arguments[0]);
        return EXIT_FAILURE;
    }

    board_config config = {0};
    if(!parse_config(arguments[1], &config)) {
        return EXIT_FAILURE;
    }

    // The MCU-board schema uses the same identifier for device.id and
    // device.profile.
    if(strcmp(config.device_id, config.profile) != 0) {
        fprintf(stderr, "YAML device.id must match device.profile\n");
        return EXIT_FAILURE;
    }

    if(!generate_source(arguments[2], &config)) {
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}

// End of file.
