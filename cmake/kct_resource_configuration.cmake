#
# File: cmake/kct_resource_configuration.cmake
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
#

function(kct_generate_resource_configuration output_directory)
    if(NOT DEFINED KCT_PERFORMANCE_PROFILE OR
       KCT_PERFORMANCE_PROFILE STREQUAL "balanced")
        set(chunk 2048)
        set(reuse 1)
        set(lvgl 16384)
        set(internal 0)
        set(motion 4)
    elseif(KCT_PERFORMANCE_PROFILE STREQUAL "low_memory")
        set(chunk 512)
        set(reuse 0)
        set(lvgl 8192)
        set(internal 0)
        set(motion 2)
    elseif(KCT_PERFORMANCE_PROFILE STREQUAL "performance")
        set(chunk 8192)
        set(reuse 1)
        set(lvgl 32768)
        set(internal 1)
        set(motion 8)
    else()
        message(FATAL_ERROR "Invalid KCT_PERFORMANCE_PROFILE")
    endif()
    if(KCT_DISPLAY_NATIVE_ASYNC)
        set(native_async 1)
    else()
        set(native_async 0)
    endif()
    if(KCT_LVGL_ASYNC_FLUSH)
        set(async 1)
    else()
        set(async 0)
    endif()
    if(NOT DEFINED KCT_QSPI_BUFFER_COUNT)
        set(KCT_QSPI_BUFFER_COUNT 2)
    endif()
    if(NOT KCT_QSPI_BUFFER_COUNT MATCHES "^[12]$")
        message(FATAL_ERROR "KCT_QSPI_BUFFER_COUNT must be 1 or 2")
    endif()
    if(NOT DEFINED KCT_AUDIO_WRITER_STACK_BYTES)
        set(KCT_AUDIO_WRITER_STACK_BYTES 4096)
    endif()
    if(NOT KCT_AUDIO_WRITER_STACK_BYTES MATCHES "^[1-9][0-9]*$" OR
       KCT_AUDIO_WRITER_STACK_BYTES LESS 4096 OR
       KCT_AUDIO_WRITER_STACK_BYTES GREATER 2147483647)
        message(FATAL_ERROR "Invalid PCM writer stack size")
    endif()
    file(MAKE_DIRECTORY "${output_directory}")
    file(CONFIGURE OUTPUT "${output_directory}/kct_resource_configuration.h"
        CONTENT [=[
#pragma once

enum {
    KCT_SPI_CHUNK_BYTES = @chunk@,
    KCT_SPI_REUSE_BUFFER = @reuse@,
    KCT_DISPLAY_NATIVE_ASYNC = @native_async@,
    KCT_QSPI_BUFFER_COUNT = @KCT_QSPI_BUFFER_COUNT@,
    KCT_QSPI_CONFIGURED_CHUNK_BYTES = @chunk@,
    KCT_LVGL_BUFFER_BYTES = @lvgl@,
    KCT_LVGL_INTERNAL_FIRST = @internal@,
    KCT_LVGL_ASYNC_FLUSH = @async@,
    KCT_MOTION_DEFAULT_QUEUE_CAPACITY = @motion@,
    KCT_AUDIO_WRITER_STACK_BYTES = @KCT_AUDIO_WRITER_STACK_BYTES@
};
]=] @ONLY)
endfunction()

# End of file.
