///
/// @file test_structure_layout.c
///
/// @brief Guard against unnecessary retained memory and structure padding.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

// Reject unnecessary structure growth at compilation time on both typical
// target and host layouts. Size limits are not total firmware memory estimates.
// Size assertions limit growth in individual public data structures on both
// 32-bit and 64-bit builds. They do not measure total firmware RAM use or
// replace target-specific memory profiling.

#include <stddef.h>

#include "kct_display_controllers.h"
#include "kct_touch_display_controller.h"
#include "kct_mcu_controller_boards.h"
#include "kct_cnc_shield.h"
#include "kct_storage_controllers_sdcard.h"

// The Waveshare ST7701S uses one extra borrowed TCA9554 pointer.
// The limits accommodate 32-bit ESP-IDF and the 64-bit host mock.
// They are not claims about a complete ESP-IDF firmware's heap consumption.
// Each threshold would reject the previous, padded structure on a 64-bit host.
_Static_assert(sizeof(kct_display_controllers_configuration) <= 104u,
    "Display configurations must not embed a complete RGB bus description");
_Static_assert(sizeof(kct_display_controllers) <= 184u,
    "Display runtime storage must retain only a compact configuration");
_Static_assert(sizeof(kct_touch_display_controller_configuration) <= 176u,
    "Combined touch/display configuration padding increased");
_Static_assert(sizeof(kct_touch_display_controller) <= 384u,
    "Combined touch/display runtime unexpectedly retained optional data");
_Static_assert(sizeof(kct_mcu_controller_boards) <= 304u,
    "Board objects must borrow immutable GPIO configuration");
_Static_assert(sizeof(kct_esp_microcontrollers_device_snapshot) <= 120u,
    "Microcontroller snapshot padding has increased");
_Static_assert(sizeof(kct_cnc_axis_configuration) == 32u,
    "CNC axis should contain seven GPIO values and compact Boolean flags");
_Static_assert(sizeof(kct_cnc_shield) <= 152u,
    "CNC shield runtime storage has increased");

// Two owned DMA buffers add pointer fields but need no hidden allocations
// when the QSPI backend is not in use. Keep the structures bounded.
// On 32-bit targets, verify the measured compact layouts rather than only
// the wider bounds that also admit the 64-bit host mock representations.
_Static_assert(sizeof(void *) != 4u ||
    sizeof(kct_display_controllers_configuration) <= 80u,
    "32-bit display configuration has unexpectedly grown");
_Static_assert(sizeof(void *) != 4u ||
    sizeof(kct_touch_display_controller_configuration) <= 132u,
    "32-bit combined configuration has unexpectedly grown");
_Static_assert(sizeof(void *) != 4u || sizeof(kct_touch_display_controller) <=
    264u,
    "32-bit combined runtime object has unexpectedly grown");
_Static_assert(sizeof(void *) != 4u || sizeof(kct_mcu_controller_boards) <=
    176u,
    "32-bit MCU board runtime object has unexpectedly grown");

// Enforce meaningful grouping rather than relying only on sizeof thresholds.
_Static_assert(offsetof(kct_cnc_axis_configuration, axis_enabled) >
    offsetof(kct_cnc_axis_configuration, maximum_limit_gpio_number),
    "CNC axis flags belong after its GPIO fields");
_Static_assert(offsetof(kct_touch_display_controller_configuration,
    gt911_hardware_reset_enabled) >
    offsetof(kct_touch_display_controller_configuration,
    required_microcontroller_feature_flags),
    "Small touch settings belong after four-byte parameters");
_Static_assert(offsetof(kct_esp_microcontrollers_device_snapshot, detected) >
    offsetof(kct_esp_microcontrollers_device_snapshot, valid_information_flags),
    "Small processor fields belong after four-byte snapshot values");

// Fixed touch point layout and natural atomic alignment on each ABI.
_Static_assert(sizeof(kct_touch_controllers_point) == 8u,
    "Unexpected touch point size");
_Static_assert(offsetof(kct_touch_controllers_point, contact_identifier) == 6u,
    "Unexpected touch contact identifier offset");
_Static_assert(offsetof(kct_storage_controllers_sdcard, open_streams) %
    _Alignof(_Atomic size_t) == 0u, "SD card atomic counter is misaligned");
_Static_assert(offsetof(kct_storage_controllers_sdcard, bus_owned) >
    offsetof(kct_storage_controllers_sdcard, active_operations),
    "SD card ownership flags belong after counters");

// End of file.
