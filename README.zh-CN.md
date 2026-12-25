# zephyr-components

[English](README.md) | 简体中文

Zephyr 模块，提供库、协议栈和主机侧工具。

## 目录

```text
zephyr-components/
├── zephyr/module.yml          # 模块名和构建入口
├── CMakeLists.txt             # 模块构建入口（仅 libs 和 protocols）
├── Kconfig                    # 模块 Kconfig 入口
├── include/                   # 公共头文件
├── libs/                      # 库（见 libs/README.zh-CN.md）
├── protocols/                 # 协议栈（见 protocols/README.zh-CN.md）
└── tools/                     # 主机侧脚本（见 tools/README.zh-CN.md）
```

## 集成

在 `find_package(Zephyr)` 之前把模块加入构建，例如：

```cmake
list(APPEND EXTRA_ZEPHYR_MODULES "/path/to/zephyr-components")
```

## 组件

各组件的文档位于对应目录：

- [libs/README.zh-CN.md](libs/README.zh-CN.md) — 库；
- [protocols/README.zh-CN.md](protocols/README.zh-CN.md) — 协议栈。

## 工具

`tools/` 仅存放主机侧脚本，不参与 Zephyr 固件构建，也不进入 Kconfig。
