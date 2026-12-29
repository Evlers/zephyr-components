# SPDX-License-Identifier: Apache-2.0

zephyr_library()
set(tremor vendor/tremor)
zephyr_include_directories(vendor)
zephyr_library_sources(
	${tremor}/block.c
	${tremor}/codebook.c
	${tremor}/floor0.c
	${tremor}/floor1.c
	${tremor}/info.c
	${tremor}/mapping0.c
	${tremor}/mdct.c
	${tremor}/registry.c
	${tremor}/res012.c
	${tremor}/sharedbook.c
	${tremor}/synthesis.c
	${tremor}/vorbisfile.c
	${tremor}/window.c
)
zephyr_library_compile_definitions(HAVE_ALLOCA_H)
zephyr_library_compile_options(-include${CMAKE_CURRENT_SOURCE_DIR}/byte_order.h)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
	zephyr_library_compile_options(-fwrapv -fno-strict-aliasing)
	# Lookup tables for the alternative floor0 implementation.
	set_property(SOURCE ${tremor}/floor0.c APPEND PROPERTY COMPILE_OPTIONS
		-Wno-unused-const-variable -Wno-unused-variable)
endif()
