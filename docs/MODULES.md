<!-- SPDX-License-Identifier: GPL-2.0 -->
<!-- SPDX-FileCopyrightText: 2026 The CH6n port contributors -->
# Modules

`ch6n/modules/MODULES.tsv` is the inventory (module, `.ko`, source, group membership, load lists, source directories). 121 modules: 98 DDK targets, 23 in-tree outputs.

## Provenance

| Origin | What |
|---|---|
| Selene (Redmi 9, MT6768) kernel source | platform and board drivers, the SoC device tree (`mt6768.dtsi`) |
| Stock CH6n 4.14.186 kernel, reverse engineered (Ghidra on the Image and the stock `.ko`) | Transsion-only code: `tran_fp`, `tran_f2fs` (GC policy, RHI), `tranlog` (athena), battery/charger extras, LCM panels, sensors, audio extension amplifier, eMMC health report (`tran_ehr.c`), `/proc/tran_*` nodes |
| MediaTek connectivity source for the stock combo chip (MT6631/MT6631 FM, `CONNAC`) | `wmt_drv`, `wlan_drv_gen4m`, `bt_drv`, `gps_drv`, `fmradio_drv` plus newer gen4m fixes (FragAttacks, WPA3 H2E, RX report) |
| Android Common Kernel | in-tree modules such as `cqhci`, `phy-generic`, `rfkill`, `cfg80211` |

Which stock files exist in the stock image was decided against its `kallsyms` and its embedded `.config`
(`CONFIG_TRAN_FP_VENDOR="silead chipone"` etc.); modules whose config symbol is unset there are not built..

## Load order

| List | Where it ends up | Loaded by |
|---|---|---|
| `ch6n/vendor_boot.modules.load` | vendor_boot ramdisk `/lib/modules/modules.load` | first-stage init |
| `ch6n/vendor_boot.modules.load.recovery` | vendor_boot ramdisk `/lib/modules/modules.load.recovery` | first-stage init in recovery |
| `ch6n/vendor_dlkm.modules.load` | `/vendor_dlkm/lib/modules` | `init.mt6768.modules.rc` of the device tree (`insmod` per module, same order as the list) |

`libarc4`, `zsmalloc` and `zram` are ACK modules (`lib/crypto/libarc4.ko`, `mm/zsmalloc.ko`, `drivers/block/zram/zram.ko`),
not vendor drivers. `mac80211` imports `libarc4`, so it is in both first-stage lists as well; `zram` (with `zsmalloc`
before it) is the swap of the memory daemon (`mmd`, set in the device tree's `device.mk`). The three are in
`vendor_dlkm.modules.load`, but the image that holds the files is `system_dlkm` (the dist puts every module of Google's
GKI list there), and nothing but this list loads that partition, so `init.mt6768.modules.rc` loads them from
`/system_dlkm/lib/modules`. A second `insmod` of `libarc4` finds it already loaded and is harmless. `ch6n/BUILD.bazel` adds
`libarc4` to the dist with the `ch6n_libarc4` filegroup.

The first-stage set is the eMMC host and everything it imports (suppliers of the eMMC node: clocks, pinctrl,
regulators, power domains). A module must be loaded after every module it imports from.

## Merged modules

The 4.14 tree had every driver in one image, so drivers call each other freely; converted to `.ko` files
that gave a cycle of 60 modules (clocks, PMIC, SMI, CMDQ, display, battery, thermal, ...), which can not
be loaded in any order. They are one module, `mtk_platform.ko` (members listed in
`ch6n/modules/mtk_platform/`); `mtk_sched` (+ `mtk_task_turbo`) and `mtk_vcodec` (+ `mtk_vcu`) likewise.

- The members' `module_init()`/`module_exit()` became `ch6n_init_<member>_<n>()`/`ch6n_exit_<member>_<n>()`
  and one init (`mtk_platform/ch6n_platform_init.c`) calls them in the order of the stock kernel's initcall
  table (recovered from the RELA entries of the stock Image).
- A member's `local_defines` and `-include` options live in `<member>/ch6n_member_defs.h`, included by
  that member's sources only.
- `#include` directives whose resolution would change in the merged include path were pinned to the
  header the former module used.

## In-tree and GKI modules
Built from the kernel sources with `ch6n_defconfig` (`ch6n/BUILD.bazel`, `module_outs`): `8250_mtk`, `arm_dsu_pmu`,
`cfg80211` (with `NL80211_TESTMODE`), `cqhci`, `drm_display_helper`, `drm_dma_helper`, `i2c-dev`,
`industrialio-triggered-buffer`, `kfifo_buf`, `mac80211`, `mmc_hsq`, `mtk-eint`, `mtk-uart-apdma`, `mtk_wdt`,
`phy-generic`, `phy-mtk-tphy`, `pinctrl-mtk-common-v2`, `pinctrl-paris`, `reboot-mode`, `reset-ti-syscon`, `rfkill`,
`syscon-reboot-mode`, `thermal-generic-adc`.

## Modules that replace core changes
| Module | What it does |
|---|---|
| `pm_qos_compat` | unexported core functions, variables and tracepoints by name ([KERNEL.md](KERNEL.md#pm_qos_compat)); loaded first |
| `mtk-sd` (`mtk_sd/`) | eMMC/SD host: the upstream `mtk-sd.c` plus the `mediatek,mt6768-mmc` compatible |
| `mt6577_auxadc` | the upstream AUXADC driver plus the `mediatek,mt6768-auxadc` compatible |
| `tran_f2fs` | f2fs GC policy and the `tran_gc` mount option (kprobe on `f2fs_parse_param()` that rewrites the key to `acl`); in the first-stage list so recovery can mount `/data` |
