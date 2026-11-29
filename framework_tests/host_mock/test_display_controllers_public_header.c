///
/// @file test_display_controllers_public_header.c
///
/// @brief Check standalone ESP-IDF 6.1 compatibility of the public display
/// header.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

// Deliberately keep this as the first include in this translation unit.
// Compile the display public header without relying on accidental include
// order. This translation unit intentionally needs no runtime entry point.
// Compilation is the test: the include must make FreeRTOS types available
// without an earlier incidental header. Static assertions deliberately need
// no main function or linked hardware implementation.

#include "kct_display_controllers.h"

/// @brief Ensure the public API provides the recursive transaction mutex type.
/// @details This is compiled with the display header as the first include so
/// ESP-IDF 6.1's FreeRTOS.h/semphr.h ordering cannot be masked by other
/// headers.
/// The static assertion checks type availability at compile time without
/// linking.
_Static_assert(sizeof(((kct_display_controllers){0}).transaction_mutex) ==
    sizeof(SemaphoreHandle_t),
               "kct_display_controllers.h did not declare a semaphore handle");

// The public display header must include FreeRTOS.h before semphr.h, and
// the mock must expose constant expressions without defining global symbols.
_Static_assert(KCT_MOCK_FREERTOS_INCLUDED == 1,
               "kct_display_controllers.h did not include FreeRTOS.h "
            "before semphr.h");

_Static_assert(pdTRUE == 1, "FreeRTOS pdTRUE mock value is incorrect");


// End of file.
