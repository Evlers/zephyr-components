# minimp4

[简体中文](README.zh-CN.md) | English

Vendored from [lieff/minimp4](https://github.com/lieff/minimp4/blob/67a67d0c5cd96c12131c52c067fe0db2a4fd123f/minimp4.h)
at `67a67d0c5cd96c12131c52c067fe0db2a4fd123f` under CC0. The dedication
is preserved at the top of `minimp4.h`. The upstream header before line-ending
normalization has SHA-256 `083764985a2ce037134c6f24f645f76c36b26a5562901aa4a7546200a0231ed7`.

The private `MP4D_PAGED` build omits the muxer and eager sample-table routines.
It forwards validated box extents to the adapter, obtains tracks and decoder
configuration storage from the session, and fails closed on malformed extents
or incomplete parsing. It keeps the upstream box walker, track descriptions,
AVC parameter sets and MPEG-4 decoder descriptors. The normal eager mode
remains available to the host comparison test.

Only `libs/media/mp4/mp4_open.c` and `libs/media/mp4/mp4_index.c` build the firmware
implementation. Applications include `<zephyr/media/mp4.h>` and must not mix
an eager consumer with this private implementation.
