# zephyr-components

[简体中文](README.zh-CN.md) | English

Zephyr module providing reusable libraries, protocol stacks and host-side tools.

This module is independent of any SoC, board or product.

## Layout

```text
zephyr-components/
├── zephyr/module.yml          # module name and build entry
├── CMakeLists.txt             # module build entry (libs and protocols only)
├── Kconfig                    # module Kconfig entry
├── include/                   # public headers
├── libs/                      # reusable libraries
│   └── media/                 # media libraries (MP4 demuxer, AAC and MP3 decoders)
├── protocols/                 # protocol stacks (each with its own Kconfig/CMake)
└── tools/                     # host-side scripts; not part of firmware build
```

## Integration

Add the module to the build before `find_package(Zephyr)`, for example:

```cmake
list(APPEND EXTRA_ZEPHYR_MODULES "/path/to/zephyr-components")
```

## Libraries

Enable `CONFIG_MP4_DEMUX` to open a seekable MP4 source through
`<zephyr/media/mp4.h>` and query AVC/AAC track configuration, sample positions,
timestamps and simple edit-list fields. The [MP4 demultiplexer](libs/media/mp4/README.md)
uses a fixed 24 KiB workspace and reads index pages on demand.

Enable `CONFIG_CPP=y`, `CONFIG_STD_CPP17=y` and `CONFIG_MP3_DECODER=y` to decode MP3 streams through
`<zephyr/media/mp3.h>`. The [MP3 decoder](libs/media/mp3/README.md) uses 24 KiB of caller-owned
state with the vendored fixed-point micro-mp3 implementation.

Enable `CONFIG_AAC_DECODER` to decode MP4 raw AAC-LC access units through
`<zephyr/media/aac.h>` into interleaved 16-bit PCM. The decoder uses
caller-owned fixed storage and the Apache-2.0 backspin AAC-LC implementation
under `libs/media/aac/vendor/backspin/`.

## Tools

`tools/` holds host-side scripts only. They are not built by Zephyr and are
not exposed through Kconfig.
