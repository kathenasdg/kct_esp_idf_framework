#
# File: CMakeLists.txt
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
#

# TCA9554 register transactions use an application-owned I2C bus.
# Display serial setup and speaker power use one borrowed expander object.
idf_component_register(
    SRCS "src/kct_io_expanders_tca9554.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_driver_i2c esp_common freertos
)
target_compile_options(${COMPONENT_LIB} PRIVATE -std=gnu17 -Wall -Wextra -Werror)

# End of file.
