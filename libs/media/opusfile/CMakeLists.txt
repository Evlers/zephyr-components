# SPDX-License-Identifier: Apache-2.0

zephyr_library()
set(opusfile vendor/opusfile-0.12)
zephyr_include_directories(${opusfile}/include)
zephyr_library_sources(
	${opusfile}/src/info.c
	${opusfile}/src/internal.c
	${opusfile}/src/opusfile.c
)
zephyr_library_sources_ifdef(CONFIG_OPUSFILE_STREAM ${opusfile}/src/stream.c)
if(CONFIG_OPUS_FIXED_POINT)
	zephyr_library_compile_definitions(OP_FIXED_POINT)
endif()
if(NOT CONFIG_OPUS_FLOAT_API)
	zephyr_library_compile_definitions(OP_DISABLE_FLOAT_API)
endif()
if(CMAKE_C_COMPILER_ID STREQUAL "GNU")
	# op_pcm_total uses the granule range already validated during link discovery.
	set_property(SOURCE ${opusfile}/src/opusfile.c APPEND PROPERTY COMPILE_OPTIONS
		-Wno-maybe-uninitialized)
endif()
