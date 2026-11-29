///
/// @file kct_motor_driver_model.h
///
/// @brief Shared enumeration of motor-driver models supported by this
/// component.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once

/// @brief Shared model identifier used by the standalone motor and CNC shield
/// APIs.
typedef enum {
    KCT_MOTOR_DRIVER_DRV8825 = 0, ///< Represents motor driver drv8825.
    KCT_MOTOR_DRIVER_A4988, ///< Represents motor driver a4988.
    KCT_MOTOR_DRIVER_TB6612FNG, ///< Represents motor driver tb6612fng.
    KCT_MOTOR_DRIVER_TMC2208 ///< Represents motor driver tmc2208.
} kct_motor_driver_model;

// End of file.
