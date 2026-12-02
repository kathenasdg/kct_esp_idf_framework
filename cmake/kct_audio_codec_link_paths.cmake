#
# File: kct_audio_codec_link_paths.cmake
#
# License: GPL-3.0-or-later
#

function(kct_audio_codec_fix_link_paths)
    idf_component_get_property(codec_lib espressif__esp_audio_codec COMPONENT_LIB)
    idf_component_get_property(codec_dir espressif__esp_audio_codec COMPONENT_DIR)

    # PRIVATE static-library dependencies also appear in the link interface
    # wrapped in LINK_ONLY. Remove both representations of the raw flag.
    foreach(property LINK_LIBRARIES INTERFACE_LINK_LIBRARIES)
        get_target_property(items "${codec_lib}" "${property}")
        if(NOT items)
            continue()
        endif()
        set(updated "${items}")
        foreach(item IN LISTS items)
            foreach(suffix "${IDF_TARGET}" "${IDF_TARGET}_esp_c")
                set(directory "${codec_dir}/lib/${suffix}")
                if(item STREQUAL "-L ${directory}" OR
                   item STREQUAL "$<LINK_ONLY:-L ${directory}>")
                    list(REMOVE_ITEM updated "${item}")
                    target_link_directories("${codec_lib}" PUBLIC "${directory}")
                endif()
            endforeach()
        endforeach()
        if(NOT "${updated}" STREQUAL "${items}")
            set_property(TARGET "${codec_lib}" PROPERTY "${property}" "${updated}")
        endif()
    endforeach()
endfunction()

# End of file.
