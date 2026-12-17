# zephyr-components

[English](README.md) | 简体中文

Zephyr 模块，提供可复用的库、协议栈和主机侧工具。

本模块不绑定任何 SoC、板级或产品。

## 目录

```text
zephyr-components/
├── zephyr/module.yml          # 模块名和构建入口
├── CMakeLists.txt             # 模块构建入口（仅 libs 和 protocols）
├── Kconfig                    # 模块 Kconfig 入口
├── include/                   # 公共头文件
├── libs/                      # 可复用库（音频解码、播放器等）
├── protocols/                 # 协议栈（各自带 Kconfig/CMake，按需启用）
└── tools/                     # 主机侧脚本，不参与固件构建
```

## 集成

在 `find_package(Zephyr)` 之前把模块加入构建，例如：

```cmake
list(APPEND EXTRA_ZEPHYR_MODULES "/path/to/zephyr-components")
```

## 工具

`tools/` 仅存放主机侧脚本，不参与 Zephyr 固件构建，也不进入 Kconfig。
