# SPDX-License-Identifier: Apache-2.0

# Reusable non-driver software components: libraries, protocol stacks and
# host-side tools. Tools under tools/ are intentionally not part of the
# firmware build.

zephyr_include_directories(include)

add_subdirectory(libs)
add_subdirectory(protocols)
