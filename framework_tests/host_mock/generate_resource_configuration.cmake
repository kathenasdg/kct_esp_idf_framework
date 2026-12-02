#
# File: framework_tests/host_mock/generate_resource_configuration.cmake
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
#

include("${CMAKE_CURRENT_LIST_DIR}/../../cmake/kct_resource_configuration.cmake")
kct_generate_resource_configuration("${KCT_RESOURCE_OUTPUT}")

# End of file.
