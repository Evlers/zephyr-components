# SPDX-License-Identifier: Apache-2.0

zephyr_library()
set(flac vendor/libFLAC)
set(core ${flac}/src/libFLAC)

# Applications may also use the upstream stream decoder API directly.
zephyr_include_directories(${flac}/include)
zephyr_library_include_directories(${core}/include)
zephyr_library_sources(
	flac_reader.c
	${core}/bitmath.c
	${core}/bitreader.c
	${core}/cpu.c
	${core}/crc.c
	${core}/fixed.c
	${core}/format.c
	${core}/lpc.c
	${core}/md5.c
	${core}/memory.c
	${core}/stream_decoder.c
)
zephyr_library_compile_definitions(
	NDEBUG FLAC__NO_ASM FLAC__NO_DLL FLAC__HAS_OGG=0
	HAVE_STDINT_H HAVE_INTTYPES_H HAVE_LROUND=1
	"PACKAGE_VERSION=\"1.5.0\""
)
if(CONFIG_BIG_ENDIAN)
	zephyr_library_compile_definitions(WORDS_BIGENDIAN=1 CPU_IS_BIG_ENDIAN=1)
endif()
if(CONFIG_64BIT)
	zephyr_library_compile_definitions(ENABLE_64_BIT_WORDS=1)
else()
	zephyr_library_compile_definitions(ENABLE_64_BIT_WORDS=0)
endif()
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
	zephyr_library_compile_definitions(HAVE_BSWAP16 HAVE_BSWAP32)
	# Unused encoder analysis functions in upstream lpc.c promote float to double.
	set_property(SOURCE ${core}/lpc.c APPEND PROPERTY COMPILE_OPTIONS -Wno-double-promotion)
endif()
