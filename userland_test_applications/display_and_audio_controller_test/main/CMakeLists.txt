#
# File: CMakeLists.txt
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
#

# Embed the short RIFF/WAV file in firmware: no storage card is required.
# The linker provides _binary_test_chime_wav_start and _end symbols.
idf_component_register(
    SRCS
        "main.c"
        "audio_wav.c"
        "audio_pcm_buffer.c"
        "audio_compressed.c"
    INCLUDE_DIRS
        "."
    EMBED_FILES
        "test_chime.wav"
        "test_chime.mp3"
        "test_chime.ogg"
    REQUIRES
        esp_common
        freertos
        kct_display_controllers
        kct_audio_controllers
        kct_device_configuration
        esp_audio_codec
)

target_compile_options(${COMPONENT_LIB} PRIVATE -std=gnu17 -Wall -Wextra
    -Werror)

include("${CMAKE_CURRENT_LIST_DIR}/../../../cmake/kct_resource_configuration.cmake")
kct_generate_resource_configuration("${CMAKE_CURRENT_BINARY_DIR}/kct_generated")
target_include_directories(${COMPONENT_LIB} PRIVATE
    "${CMAKE_CURRENT_BINARY_DIR}/kct_generated")

# End of file.
