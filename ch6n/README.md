<!-- SPDX-License-Identifier: GPL-2.0 -->
<!-- SPDX-FileCopyrightText: 2026 The CH6n port contributors -->
# CH6n device directory

Device support for the TECNO Camon 18 (CH6n, MT6768/MT6769H) on android17-6.18. The project README is
[`../README.md`](../README.md).

| Path | Content |
|---|---|
| `BUILD.bazel` | Kleaf targets: `ch6n`, `ch6n_modules_install`, `ch6n_images`, `ch6n_dtbo`, `ch6n_lk_kernel`, `ch6n_dist` |
| `Kconfig.ext` | helper symbols for the in-tree helper modules |
| `modules/` | out-of-tree drivers, `BUILD.bazel`, `MODULES.tsv`, the compat layer (`pm_qos_compat/`, `include/ch6n/`) |
| `vendor_boot.modules.load[.recovery]`, `vendor_dlkm.modules.load` | module load lists (first-stage ramdisk, recovery, `/vendor_dlkm`) |

The configuration is `../arch/arm64/configs/ch6n_defconfig`, the device tree `../arch/arm64/boot/dts/mediatek/ch6n*.dts*`.
