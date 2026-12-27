<!-- SPDX-License-Identifier: GPL-2.0 -->
<!-- SPDX-FileCopyrightText: 2026 The CH6n port contributors -->
<div align="center">

# Linux 6.18 · TECNO Camon 18 (CH6n)

**Out-of-tree kernel port for the TECNO Camon 18 (CH6n) over Google's `android17-6.18` common kernel.**

MediaTek Helio G88 (MT6769H) · arm64 · 4 KiB pages · Kleaf DDK

<p>
  <img alt="Kernel" src="https://img.shields.io/badge/kernel-6.18.33--android17--6-2d4a6b?style=flat-square&labelColor=18181b">
  <img alt="Base" src="https://img.shields.io/badge/base-android17--6.18%20(unmodified%20core)-2d4a6b?style=flat-square&labelColor=18181b">
  <img alt="SoC" src="https://img.shields.io/badge/SoC-MT6769H%20%2F%20Helio%20G88-27272a?style=flat-square&labelColor=18181b">
  <img alt="Pages" src="https://img.shields.io/badge/arm64-4%20KiB%20Kleaf%20DDK-27272a?style=flat-square&labelColor=18181b">
  <img alt="Modules" src="https://img.shields.io/badge/modules-98%20DDK%20%2B%2023%20in--tree-27272a?style=flat-square&labelColor=18181b">
  <a href="COPYING"><img alt="License" src="https://img.shields.io/badge/license-GPL--2.0-27272a?style=flat-square&labelColor=18181b"></a>
</p>

[Build Guide](docs/BUILD.md) &nbsp;·&nbsp; [Kernel and GKI policy](docs/KERNEL.md) &nbsp;·&nbsp; [Modules](docs/MODULES.md)
&nbsp;·&nbsp; [Hardware](docs/HARDWARE.md) &nbsp;·&nbsp; [Porting](docs/PORTING.md) &nbsp;·&nbsp; [Maintenance](docs/MAINTENANCE.md)

</div>

> [!NOTE]
> Independent, unofficial device-support source release. The phone shipped with Linux 4.14.186 and Android 11; this tree
> carries its board support to Linux 6.18 without vendor support.

## Overview

The kernel core of this repository is **Google's `android17-6.18` branch, untouched**: no source file of the core, its
`gki_defconfig` or its root `BUILD.bazel` is modified. The only edit to an existing file is the list of device trees in
`arch/arm64/boot/dts/mediatek/Makefile`. Everything the device needs is added next to the core:

```text
core              android17-6.18 sources, unmodified (git history is Google's)
configuration     arch/arm64/configs/ch6n_defconfig   (gki_defconfig + the device config)
device tree       arch/arm64/boot/dts/mediatek/ch6n*.dts*, mt6768.dtsi    include/dt-bindings/
device directory  ch6n/            Kleaf targets, load lists, 98 out-of-tree driver targets
```

Because nothing in the core is edited, every commit Google adds to `android17-6.18` merges without conflicts
([docs/MAINTENANCE.md](docs/MAINTENANCE.md)). The same approach is used by the other MediaTek ports on this base
(for example the X6837 and iKKO MindOne trees).

## What is in here

| Part | Where |
|---|---|
| Kleaf targets | `ch6n/BUILD.bazel` (`ch6n`, `ch6n_modules_install`, `ch6n_images`, `ch6n_dtbo`, `ch6n_dist`) |
| Device tree | `arch/arm64/boot/dts/mediatek/` (`ch6n.dts` base, `ch6n-overlay.dtso` board overlay, `mt6768.dtsi`, `mt6358-mt6768.dtsi`), bindings in `include/dt-bindings/` |
| Configuration | `arch/arm64/configs/ch6n_defconfig` |
| Device modules | `ch6n/modules/BUILD.bazel` (98 `ddk_module` targets), inventory in `ch6n/modules/MODULES.tsv` |
| Load lists | `ch6n/vendor_boot.modules.load` (113), `ch6n/vendor_boot.modules.load.recovery` (112), `ch6n/vendor_dlkm.modules.load` (84) |
| Compat layer | `ch6n/modules/pm_qos_compat/` and `ch6n/modules/include/ch6n/` (see [docs/KERNEL.md](docs/KERNEL.md)) |

The stock partition table is used unchanged (`boot` 32 MiB, `vendor_boot` 64 MiB).

## Build

Use an Android Common Kernel (Kleaf) workspace with this repository at `common`, checked out on `android17-6.18`
([docs/BUILD.md](docs/BUILD.md)). From the workspace root:

```sh
tools/bazel build --config=fast //common/ch6n:ch6n //common/ch6n/modules:ch6n_modules
tools/bazel run   --config=fast //common/ch6n:ch6n_dist -- --destdir=out/ch6n/dist
```

The LineageOS build (`device/tecno/CH6n`, `TARGET_KERNEL_PLATFORM_TARGET := ch6n`) runs `//common/ch6n:ch6n_dist` itself;
the kernel is never built by Soong.

## Status

| Area | State |
|---|---|
| Kernel core | Google's `android17-6.18`, unmodified |
| Device drivers | 98 out-of-tree modules, 23 in-tree outputs; the same driver code ran on the device on an earlier layout of this tree |
| Recovery | boots with the default `fw_devlink=on`: 113 modules load, USB gadget (adb) is up, `/data` mounts, no Oops or BUG in the log |
| Android | `init` mounts `system_dlkm` and `vendor_dlkm`, `zygote` and `system_server` start; the boot does not complete and stays in the boot animation (`vendor.thermal-hal` aborts, cause not confirmed yet) |
| Open | see [docs/KERNEL.md](docs/KERNEL.md#open-points) |

## Upstream ACK drivers instead of vendor forks

Where the Android Common Kernel ships a driver for this SoC, it is used as an in-tree module of the device
`kernel_build` (`module_outs`): `8250_mtk`, `arm_dsu_pmu`, `cfg80211`, `cqhci`, `drm_display_helper`, `drm_dma_helper`,
`i2c-dev`, `industrialio-triggered-buffer`, `kfifo_buf`, `mac80211`, `mmc_hsq`, `mtk-eint`, `mtk-uart-apdma`, `mtk_wdt`,
`phy-generic`, `phy-mtk-tphy`, `pinctrl-mtk-common-v2`, `pinctrl-paris`, `reboot-mode`, `reset-ti-syscon`, `rfkill`,
`syscon-reboot-mode`, `thermal-generic-adc`.

| Subsystem | Module | Work for MT6768 / 6.18 |
|---|---|---|
| **eMMC / SD** | `mtk-sd` (`mtk_sd/`) | upstream `mtk-sd.c` plus the `mediatek,mt6768-mmc` compatible; command queue through `cqhci` |
| **AUXADC** | `mt6577_auxadc` | upstream driver plus the `mediatek,mt6768-auxadc` compatible |
| **Clocks** | `clk_mt6768` | vendor clock drivers; binds a platform driver to the syscon clock provider nodes so `fw_devlink=on` does not hold back their consumers |
| **Power domains** | `mtk_scp` (`scpsys`) | `scpsys` driver registered before the SMI driver, which needs it at probe time |
| **Efuse** | `mtk_devinfo` | nvmem provider for the `mediatek,devinfo` node (supplier of gpufreq, ged, mali) |
| **USB** | `phy-mtk-tphy`, `mtk_extcon_usb` | ACK T-PHY in the recovery list (gadget/adb); vendor extcon and boost manager |
| **f2fs** | `tran_f2fs` | GC policy; the `tran_gc` mount option of the stock fstab is accepted by a kprobe on `f2fs_parse_param()` |
| **Compat** | `pm_qos_compat` | unexported core functions, variables and tracepoints by name, with the exact prototypes kCFI needs |

<details>
<summary><strong>Linux 6.18 changes and board-specific notes</strong></summary>

- The kernel runs with the GKI default `fw_devlink=on`; every supplier node of the vendor stack has a driver bound.
- The display driver is an fbdev driver (`CONFIG_FB=y`); the blank notifier events are sent by `mtkfb_blank()` in the
  driver instead of by a changed `fbmem.c`.
- The audio machine driver wires every front end to an always-connected anchor back end (`ch6n-fe-anchor`), so
  `CONFIG_SND_SOC_DPCM_FE_WITHOUT_BE` is not needed.
- The 4.14 drivers' mutual calls form cycles of up to 60 modules; they are merged into `mtk_platform`, `mtk_sched`
  and `mtk_vcodec`, initialised in the order of the stock initcall table.
- Transsion extras recovered from the stock Image: `tran_fp` (Silead, Chipone, CDFinger), `tran_f2fs`, `tranlog`,
  eMMC health report (`tran_ehr`), LCM panels, battery/charger algorithms, the external audio amplifier.
- The LK bootloader scans the kernel for an FDT magic; it is broken in the copy that goes into `boot` (`ch6n_lk_kernel`).

</details>

## Documentation

- [Build and verification](docs/BUILD.md)
- [Kernel configuration and the GKI policy](docs/KERNEL.md)
- [Driver provenance, load order and merged modules](docs/MODULES.md)
- [Hardware](docs/HARDWARE.md)
- [Porting to another board](docs/PORTING.md)
- [Keeping up with `android17-6.18`](docs/MAINTENANCE.md)
- [Contributing](CONTRIBUTING.md)

Proprietary userspace, firmware and prebuilt release artefacts are not part of this repository.

## License

GPL-2.0, like the Linux kernel; see [COPYING](COPYING). Vendor-derived driver sources keep their original licence headers.
