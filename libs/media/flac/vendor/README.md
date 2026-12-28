# Xiph libFLAC

Native stream decoder subset of [FLAC 1.5.0](https://github.com/xiph/flac/tree/1507800de4b70e21be71f38caa0d9079d0bc6e45).
The files in `libFLAC/` retain upstream paths, contents and notices. See
[COPYING.Xiph](libFLAC/COPYING.Xiph) and the public-domain notices in the MD5 sources.

The parent CMake file supplies configuration macros instead of a generated
host config. It builds the portable C decoder without Ogg, CPU-specific
assembly, encoder, tag editor, CLI or C++ bindings. The two sources in
`src/libFLAC/deduplication/` are included by `bitreader.c` and `lpc.c`.
Keep them in place and do not compile them separately.
For an update, copy the same paths from a clean release, review the include
dependencies and configuration macros, update the version and run the media tests.
