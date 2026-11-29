///
/// @file uart.h
///
/// @brief Host UART write declaration for TMC2208 driver tests.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once
// UART writes are intercepted by the regression harness; the declared API is
// not a serial-port implementation.

#include <stddef.h>

/// @brief The host test uses an integer UART port and counts bytes written.
typedef int uart_port_t;

/// @brief Report a successful write without an attached UART peripheral.
int uart_write_bytes(uart_port_t uart_num, const void *data, size_t size);

// End of file.
