#!/bin/zsh
#
# File: generate_html_docs.zsh
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
#

set -eu

# Only run this script when the source tree is empty.

# Define some colours for text output.
red_text='\033[0;31m'
yellow_text='\033[0;33m'
green_text='\033[32m'
end_colour_text='\033[0m'

# If script run with 'sh', inform to execute directly or invoke with 'zsh'.
if ! [ "$ZSH_VERSION" ]
then
    printf "\n%b=== WARNING ===%b\n" "${yellow_text}" "${end_colour_text}"
    printf "\nPlease do not use %bsh%b to run this script %b%s%b. Run directly \
e.g. %b./%s%b if the script is set executable or use %bzsh %s%b instead \
of %bsh %s%b.\n\n" 1>&2 "${yellow_text}" "${end_colour_text}" "${yellow_text}" \
"$0" "${end_colour_text}" "${green_text}" "$0" "${end_colour_text}" \
"${green_text}" "$0" "${end_colour_text}" "${yellow_text}" "$0" \
"${end_colour_text}"
    exit 1
fi

# Check we have 'doxygen' installed and available for use.
if ! [ -x "$(command -v doxygen)" ]
then
    printf "\n%b=== CRITICAL ===%b\n" "${red_text}" "${end_colour_text}"
    printf "\n'doxygen' could not be found.\n"
    printf "\nPlease check you have 'doxygen' installed on your system.\n"
    printf "\nUnable to continue, exiting program.\n\n"
    exit
fi

# Run 'doxygen' with our config files for each element of the HTML doumentation.
doxygen components_doxyfile
doxygen framework_tests_doxyfile
doxygen userland_test_applications_doxyfile

# End of file.
