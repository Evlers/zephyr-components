# SPDX-License-Identifier: Apache-2.0

zephyr_library()
set(ogg vendor/libogg-1.3.6)
set(INCLUDE_INTTYPES_H 1)
set(INCLUDE_STDINT_H 1)
set(INCLUDE_SYS_TYPES_H 1)
foreach(width 16 32 64)
	set(SIZE${width} int${width}_t)
	set(USIZE${width} uint${width}_t)
endforeach()
configure_file(${ogg}/include/ogg/config_types.h.in include/ogg/config_types.h @ONLY)
zephyr_include_directories(${ogg}/include ${CMAKE_CURRENT_BINARY_DIR}/include)
zephyr_library_sources(${ogg}/src/bitwise.c ${ogg}/src/framing.c)
