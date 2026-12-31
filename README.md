# zephyr-components

[简体中文](README.zh-CN.md) | English

Zephyr module providing libraries, protocol stacks and host-side tools.

## Layout

```text
zephyr-components/
├── zephyr/module.yml          # module name and build entry
├── CMakeLists.txt             # module build entry (libs and protocols only)
├── Kconfig                    # module Kconfig entry
├── include/                   # public headers
├── libs/                      # libraries (see libs/README.md)
├── protocols/                 # protocol stacks (see protocols/README.md)
└── tools/                     # host-side scripts (see tools/README.md)
```

## Integration

The tested baseline is Zephyr v4.5.0. Add this repository as a Zephyr module
and enable the features you need. File playback requires a PCM streaming codec.
For rendering alone, disable the file service.

Add the module to the build before `find_package(Zephyr)`, for example:

```cmake
list(APPEND EXTRA_ZEPHYR_MODULES "/path/to/zephyr-components")
```

## Components

Component documentation lives with each directory:

- [libs/README.md](libs/README.md) — libraries;
- [protocols/README.md](protocols/README.md) — protocol stacks.

## Tools

`tools/` holds host-side scripts only. They are not built by Zephyr and are
not exposed through Kconfig.
