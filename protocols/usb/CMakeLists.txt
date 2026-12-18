# SPDX-License-Identifier: Apache-2.0

# USB host mass storage class and the disk access bridge.
# The class uses the Zephyr USB host stack's private headers, so the extra
# include directory is required when this option is enabled.
if(CONFIG_USBH_MSC_CLASS)
  zephyr_library()
  zephyr_library_include_directories(${ZEPHYR_BASE}/subsys/usb/host)
  zephyr_library_sources(host/class/usbh_msc.c)
  zephyr_library_sources_ifdef(CONFIG_USBH_MSC_DISK disk/usbh_msc_disk.c)
endif()
