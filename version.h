///
/// @file version.h
///
/// @brief Compile-time four-part version identifiers for the KCT framework.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once

#include <stdint.h>

/// @brief Major version component, year.
static uint16_t const version_major = 2026u;

/// @brief Minor version component, month.
static uint16_t const version_minor = 11u;

/// @brief Framework revision number within the current year and month.
static uint16_t const version_bugfix = 144u;

/// @brief Development-team iteration within the framework revision.
static uint16_t const version_development_team_quirking = 0u;

/// @brief Version components in year, month, revision and iteration order.
static uint16_t const version[4] = {
    version_major,
    version_minor,
    version_bugfix,
    version_development_team_quirking
};

// End of file.
