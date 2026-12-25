# micro-mp3 provenance

[简体中文](README.zh-CN.md) | English

Source [esphome-libs/micro-mp3](https://github.com/esphome-libs/micro-mp3/tree/3a423c453f8ae2f4cb9a497cfedfbbc9c536dfc0)
at `3a423c453f8ae2f4cb9a497cfedfbbc9c536dfc0`. Retain the upstream
[Apache-2.0 license](LICENSE), [NOTICE](NOTICE), file headers and
[OpenCORE change log](src/opencore-mp3dec/CHANGES.md).

The subset contains the private stream parser and the portable Layer III
sources. The build excludes the optional Layer I/II implementation and Xtensa
assembly, with `MICRO_MP3_NO_ASM` selecting the portable window function.
The two guard headers for those optional paths are retained where included.
Do not enable additional micro-mp3 build flags globally.

Local changes relative to this revision:

- `include/micro_mp3/mp3_decoder.h` and `src/mp3_decoder.cpp` bind caller-owned
  state and input storage at construction, expose unfinished input for EOF
  handling, and use C string functions and a size comparison helper so the
  minimal C++ runtime suffices. Gapless lengths use 64-bit sample counts even
  on 32-bit targets. Both input paths count decoded audio frames independently
  of PCM trimming to detect early EOF with a nonzero Xing/Info frame count.
  The public C adapter lives outside this tree.
- `src/opencore-mp3dec/pvmp3_alias_reduction.cpp` spells out the existing
  conversion of Q31 table constants to double. It does not change arithmetic.

On upgrade, audit file licenses and NOTICE again, compare source lists,
reapply the local changes and verify the adapter's storage bounds, framing,
output counts and error handling with the media regressions.
