#
# File: CMakeLists.txt
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
#

# Sound is separate from the screen driver. Boards without an I2S codec do
# not allocate channels merely because they have a display.
idf_component_register(
    SRCS "src/kct_audio_controllers.c"
         "src/kct_audio_controllers_es8311.c"
    INCLUDE_DIRS "include"
    REQUIRES
        esp_common
        esp_driver_i2s
        esp_driver_gpio
        esp_driver_i2c
        kct_io_expanders
        freertos
        kct_device_configuration
)

target_compile_options(${COMPONENT_LIB} PRIVATE -std=gnu17 -Wall -Wextra -Werror)

# End of file.
