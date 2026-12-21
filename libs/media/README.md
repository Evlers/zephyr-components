# Media libraries

Reusable media libraries matching the public headers under
`include/zephyr/media/`. Each library is independent of any SoC or board,
uses caller-owned fixed storage with no heap allocation, and is opt-in through
its own Kconfig and CMake entry.

| Library | Kconfig | Public header | Documentation |
| --- | --- | --- | --- |
| `mp4/` | `CONFIG_MP4_DEMUX` | `<zephyr/media/mp4.h>` | [Paged MP4 demultiplexer](mp4/README.md) |

`mp4/` provides MP4 metadata, sample tables, simple edit-list fields and
seeking. Vendored code and its provenance are documented under each library's
`vendor/` directory.
