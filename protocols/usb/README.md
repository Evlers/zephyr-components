# USB

[简体中文](README.zh-CN.md) | English

USB host protocol support.

## Host mass storage (BOT/SCSI)

- `host/class/usbh_msc.c`: USB Mass Storage Bulk-Only Transport class for
  the Zephyr USB host stack (`CONFIG_USBH_MSC_CLASS`).
- `disk/usbh_msc_disk.c`: `disk_access` bridge exposing the bound LUN as
  disk `"USB"` (`CONFIG_USBH_MSC_DISK`).
- Public API: `include/zephyr/usb/class/usbh_msc.h`.

The class currently implements the read-only command set (TEST UNIT READY,
INQUIRY, READ CAPACITY(10), READ(10)) and the class-specific BOT reset.
Writes and formatting are not implemented; the disk bridge returns `-EROFS`
for write and erase requests and only accepts 512-byte logical sectors.

The class defaults off. Enable `CONFIG_USB_HOST_STACK`, `CONFIG_USBH_MSC_CLASS` and, when a file
system is needed, `CONFIG_USBH_MSC_DISK` together with `CONFIG_DISK_ACCESS`.
The class depends on the Zephyr v4.5 USB host stack's private headers and
uses the same `UHC_BUF_POOL_SIZE` and `UHC_XFER_COUNT` limits as the host
controller.
