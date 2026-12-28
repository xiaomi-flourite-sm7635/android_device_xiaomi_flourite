# Xiaomi flourite

LineageOS 24 device tree for POCO M8 Pro 5G / Redmi Note 15 Pro+ 5G
(SM7635, volcano). Stock base: **OS3.0.308.0.WPRMIXM** (Android16, November2026).

## Build

Place this tree at `device/xiaomi/flourite`. Check out the matching source
repositories at `kernel/xiaomi/sm7635`, `kernel/xiaomi/sm7635-devicetrees`,
`kernel/xiaomi/flourite-source-modules` and `kernel/xiaomi/flourite-build`.
The [build recipe](https://github.com/xiaomi-flourite-sm7635/android_kernel_xiaomi_flourite-build/tree/lineage-24.0)
provides `sources.json` with the pinned source revisions. Its README lists
the toolchain paths and host dependencies.
Extract proprietary files into `vendor/xiaomi/flourite` using `extract-files.py`.
Camera blob corrections are applied during extraction.

Use extracted stock **OS3.0.308.0.WPRMIXM** as the base and
**OS3.0.318.0.WPRCNXM** for the CN camera/NFC additions and radio firmware:

```sh
PYTHONPATH=tools/extract-utils python3 device/xiaomi/flourite/extract-files.py /path/to/global-dump \
    --china-source /path/to/china-dump \
    --global-modem /path/to/global/modem.img --china-modem /path/to/china/modem.img
```

`firmware-sources.json` pins the CN additions by SHA-256. Only those paths
come from CN; shared camera libraries and other bundled firmware stay on the
Global base. Keep both original dumps separate. A Global-only dump is insufficient
for a clean unified extraction. Compatibility patch 0006 ensures that StrongBox
is declared only for the NXP variants; envsetup applies it automatically.

Both stock modem images are verified against `firmware-sources.json` and packaged
in vendor. Extraction restores their omitted free FAT tail in temporary copies.
The explicit modem arguments can be omitted when `modem.img` is present in each
dump, or both packaged images are available in a unified ROM dump.

Android mounts the image selected by the hardware-derived vendor SKU read-only
at `/vendor/firmware_mnt`, before starting the radio. MBN profiles come from that
same image, not a previous region's MBN OTA cache. Firmware follows the active
vendor slot and is updated or rolled back with the ROM; modem partitions are
not flashed. Recovery retains its existing partition-based firmware mount.
When updating the stock base, refresh both image pins and rebuild vendor.

The `vibrator/` service handles SIH6887 actuators. Other variants use the
Xiaomi HAL. Keep the pinned ODM executable and VINTF manifest together
from **OS4.0.1.0.XPRMIXM** when extracting blobs. The manifest declares
both `IVibrator/default` and `IVibrator/vibratorfeature`. The device tree
also installs its own input exclusion list.

To compare both services on SIH6887, set `persist.vendor.flourite.haptics.stock`
to `true` as root and reboot. Set it to `false` and reboot to restore automatic
selection.

```sh
source build/envsetup.sh
breakfast flourite
m bacon
```

The kernel, all packaged modules, DTB and DTBO are built from source during
the normal ROM build. No `device/xiaomi/flourite-kernel` checkout is required.
Sourcing `build/envsetup.sh` applies the required platform compatibility patches
through `vendorsetup.sh`, skipping fixes already present. After `repo sync`,
source envsetup again. Resolve any reported patch error before building.
See `patches/lineage-24.0` for the patch list and manual checks.

For Xiaomi Camera, include the matching `device/xiaomi/flourite-miuicamera`
and `vendor/xiaomi/flourite-miuicamera` repositories. Without that companion,
the product uses Aperture.
