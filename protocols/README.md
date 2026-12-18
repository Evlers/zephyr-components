# protocols

Reusable protocol stacks and protocol adapters that do not depend on a
specific SoC or board. Each protocol provides its own Kconfig and CMake entry
and is enabled on demand.

Current protocols:

- `usb/`: USB host mass storage (BOT/SCSI) class and disk access bridge.
