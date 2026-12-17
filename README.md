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
├── libs/                      # reusable libraries (audio decoders, players, ...)
├── protocols/                 # protocol stacks (each with its own Kconfig/CMake)
└── tools/                     # host-side scripts; not part of firmware build
```

## Integration

Add the module to the build before `find_package(Zephyr)`, for example:

```cmake
list(APPEND EXTRA_ZEPHYR_MODULES "/path/to/zephyr-components")
```

## Tools

`tools/` holds host-side scripts only. They are not built by Zephyr and are
not exposed through Kconfig.
