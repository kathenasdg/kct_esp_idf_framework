///
/// @file esp_memory_utils.h
///
/// @brief Host mock for verifying DMA buffer selection.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once
// DMA-capability checks are controlled test responses, not host-address
// property checks.

#include <stdbool.h>

bool esp_ptr_dma_capable(const void *address);

// End of file.
