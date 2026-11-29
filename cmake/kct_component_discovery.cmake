#
# File: cmake/kct_component_discovery.cmake
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
#

# Offer all framework components to ESP-IDF, including dependencies that a
# chosen application does not use directly. ESP-IDF still compiles only the
# components needed by that application and its required components.
get_filename_component(kct_framework_root
    "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
set(EXTRA_COMPONENT_DIRS "${kct_framework_root}/components")

# End of file.
