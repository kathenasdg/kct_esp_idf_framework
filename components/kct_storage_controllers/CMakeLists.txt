#
# File: CMakeLists.txt
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
#

# Component: kct_storage_controllers
#
# Persistent storage: SPI microSD and optional USB OTG mass storage.
#
# USB Host MSC is a managed, optional dependency on USB OTG-capable targets.
# Other ESP chips retain working SD-card support without a USB Host driver.

set(kct_storage_sources
    "src/kct_storage_controllers.c"
    "src/kct_storage_controllers_sdcard.c"
    "src/kct_storage_controllers_settings.c"
)

set(kct_storage_dependencies
    esp_common
    esp_driver_gpio
    esp_driver_spi
    esp_driver_sdspi
    sdmmc
    fatfs
    nvs_flash
    kct_device_configuration
)

if(IDF_TARGET STREQUAL "esp32s2" OR
    IDF_TARGET STREQUAL "esp32s3" OR
    IDF_TARGET STREQUAL "esp32p4")
    list(APPEND kct_storage_sources
        "src/kct_storage_controllers_usb.c")
    list(APPEND kct_storage_dependencies
        usb
        usb_host_msc)
else()
    list(APPEND kct_storage_sources
        "src/kct_storage_controllers_usb_unsupported.c")
endif()

idf_component_register(
    SRCS
        ${kct_storage_sources}
    INCLUDE_DIRS
        "include"
    REQUIRES
        ${kct_storage_dependencies}
)

target_compile_options(${COMPONENT_LIB} PRIVATE -std=gnu17 -Wall -Wextra -Werror)

# End of file.
