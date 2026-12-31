# USB

[English](README.md) | 简体中文

USB 主机协议支持。

## 主机大容量存储（BOT/SCSI）

- `host/class/usbh_msc.c`：Zephyr USB 主机栈的 USB 大容量存储 Bulk-Only Transport
  类（`CONFIG_USBH_MSC_CLASS`）。
- `disk/usbh_msc_disk.c`：`disk_access` 桥接，将绑定的 LUN 导出为磁盘 `"USB"`
  （`CONFIG_USBH_MSC_DISK`）。
- 公共 API：`include/zephyr/usb/class/usbh_msc.h`。

该类目前实现只读命令集（TEST UNIT READY、INQUIRY、READ CAPACITY(10)、READ(10)）和
类特定的 BOT 复位。不支持写入和格式化；磁盘桥接对写入和擦除请求返回 `-EROFS`，并且
只接受 512 字节逻辑扇区。

MSC 类默认关闭。显式启用 `CONFIG_USB_HOST_STACK`、`CONFIG_USBH_MSC_CLASS`，需要文件系统时再启用
`CONFIG_USBH_MSC_DISK` 和 `CONFIG_DISK_ACCESS`。该类依赖 Zephyr v4.5 USB 主机栈的
私有头文件，并具有与主机控制器相同的 `UHC_BUF_POOL_SIZE` 和 `UHC_XFER_COUNT` 限制。
