# Backspin mpeg-decoders (AAC-LC subset)

[简体中文](README.zh-CN.md) | English

Vendored from [backspin-dj/mpeg-decoders](https://github.com/backspin-dj/mpeg-decoders)
at commit `9ebde36ee6e64d2f1d7441d4d431ae8f5e6469db` under Apache-2.0
(see `LICENSE` and `NOTICE`).

Only the AAC-LC decoder and its shared x^(4/3) table are included:
`include/aac.h`, `include/mpeg_platform.h`, `include/mpeg_pow43.h`,
`src/aac.c`, `src/aac_tables.h`, `src/mpeg_pow43.c`, `src/mpeg_pcm24.h`.
The files are unmodified from the upstream commit; the Zephyr-facing wrapper
lives in `libs/media/aac/aac_decoder.c`.

`NOTICE` and `LICENSE` are retained verbatim from the upstream subset. The
upstream NOTICE also credits its MP3/minimp3 decoder, which is not part of this
vendored AAC-LC subset.
