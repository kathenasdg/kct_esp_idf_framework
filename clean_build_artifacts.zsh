#!/bin/zsh
#
# File: clean_build_artifacts.zsh
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
#

set -eu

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

cd -- "$(dirname -- "$0")"

find . -type d \( \
    -name "build" -o \
    -name "managed_components" \
\) -prune -print -exec rm -R -- {} +

find . -type d \( \
    -name "build" -o \
    -name "managed_components" \
\) -prune -print -exec rm -rf -- {} +

find . -type f \( \
    -name "dependencies.lock" -o \
    -name "sdkconfig" -o \
    -name "sdkconfig.old" -o \
    -name "sdkconfig.release" -o \
    -name "sdkconfig.release.old" -o \
    -name ".DS_Store" \
\) -print -delete

# End of file.
