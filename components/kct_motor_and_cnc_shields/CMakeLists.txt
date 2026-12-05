#
# File: CMakeLists.txt
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
#

idf_component_register(
    SRCS
        "src/kct_cnc_shield.c"
        "src/kct_cnc_motion.c"
        "src/kct_cnc_motion_rmt.c"
        "src/kct_cnc_motion_rmt_multi.c"
        "src/kct_motor_driver.c"
    INCLUDE_DIRS
        "include"
    REQUIRES
        esp_common
        esp_driver_gpio
        esp_driver_ledc
        esp_driver_rmt
        esp_driver_uart
    PRIV_REQUIRES
        esp_rom heap soc
)

target_compile_options(${COMPONENT_LIB} PRIVATE -std=gnu17 -Wall -Wextra -Werror)

# End of file.
