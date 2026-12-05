#
# File: CMakeLists.txt
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
#

# Component: kct_mcu_controller_boards
# Runtime MCU board mapping; YAML generation is owned by kct_device_configuration.

idf_component_register(
    SRCS "src/kct_mcu_controller_boards.c"
         "src/kct_mcu_controller_boards_esp_now.c"
         "src/kct_mcu_controller_boards_wireless.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_common esp_driver_gpio kct_esp_microcontrollers kct_device_configuration
)

target_compile_options(${COMPONENT_LIB} PRIVATE -std=gnu17 -Wall -Wextra -Werror)

# End of file.
