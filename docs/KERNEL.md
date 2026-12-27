<!-- SPDX-License-Identifier: GPL-2.0 -->
<!-- SPDX-FileCopyrightText: 2026 The CH6n port contributors -->
# Kernel configuration and the GKI policy

## The rule

The core sources of `android17-6.18` are not edited. A change that the 4.14 vendor drivers or the stock Android userspace
needed in the core is made somewhere else: in a module, in the device tree, on the kernel command line or in the
device tree repository (`device/tecno/CH6n`). The only existing file of the core that this tree touches is
`arch/arm64/boot/dts/mediatek/Makefile` (the `ch6n.dtb` and `ch6n-overlay.dtbo` entries), like every other
MediaTek device tree.

## Configuration

`arch/arm64/configs/ch6n_defconfig` is `gki_defconfig` plus the device configuration, in the same directory. The `ch6n`
Kleaf target builds the kernel from the unmodified sources with this file (`ch6n/BUILD.bazel`, `defconfig`), so the
kernel and the vendor modules are built together, and `kmi_symbol_list` is not used.

What differs from `gki_defconfig` (the device lines are collected at the end of the file):

| Setting | Why |
|---|---|
| `CONFIG_FB=y`, `CONFIG_FB_NOTIFY=y` | The display driver is an fbdev driver (`/dev/graphics/fb0`); the stock HALs use it |
| `CONFIG_RD_XZ=y` | The recovery ramdisk is 18 MB as LZ4 and 10 MB as xz; only xz fits kernel + ramdisk into the 32 MiB `boot` partition |
| `CONFIG_ARCH_MEDIATEK=y` and the MediaTek SoC options | The SoC support of the board (clocks, pinctrl, power domains, timers, thermal) |
| `CONFIG_MMC_MTK` off, `CONFIG_MEDIATEK_MT6577_AUXADC` off | Both drivers need MT6768 compatibles; the copies in `ch6n/modules/mtk_sd` and `ch6n/modules/mt6577_auxadc` carry them (see below) |
| `# CONFIG_STATIC_USERMODEHELPER`, `# CONFIG_LEDS_TRIGGER_TRANSIENT` | `gki_defconfig` sets the helper path to `""`, which stops every `call_usermodehelper()`; the vendor drivers use it |
| `# CONFIG_UBSAN` | The 4.14 vendor code has array accesses that UBSAN turns into panics; re-enable once boot is clean |
| `CONFIG_CFI=y` (kCFI) | Unchanged from GKI. Function-pointer type mismatches in the vendor drivers trap; see [Open points](#open-points) |

## What replaced the core changes

The earlier layout of this tree patched the core in nine places. Each one now lives outside it.

| Former core change | Now |
|---|---|
| 74 extra `EXPORT_SYMBOL`s (`kernel/ch6n_exports.c`) | `pm_qos_compat.ko` (below) |
| `fbmem.c`: blank notifier events | `mtkfb_blank()` in `mtk_video/mt6768/videox/mtkfb.c` sends `FB_EARLY_EVENT_BLANK`, `FB_EVENT_BLANK` and `FB_R_EARLY_EVENT_BLANK` around the hardware blank |
| `drivers/base/core.c`: `fw_devlink` permissive by default | not needed: the kernel runs with the GKI default `fw_devlink=on`. `mtk_platform` binds a driver to every supplier node of the vendor stack (`clk_mt6768`: the syscon clock providers; `mtk_scp`: `scpsys`, registered before the SMI driver; `mtk_devinfo`: nvmem provider for the efuse node) and `phy-mtk-tphy.ko` is in both load lists, so no consumer waits for a supplier that never probes |
| `mtk-sd` and `mt6577_auxadc`: `mt6768` compatibles | Driver copies in `ch6n/modules/mtk_sd` and `ch6n/modules/mt6577_auxadc` (the upstream files plus the one compatible line each); the in-tree drivers are switched off |
| `f2fs`: accept the `tran_gc` mount option | `tran_f2fs.ko` puts a kprobe pre-handler on `f2fs_parse_param()`: for a parameter whose key is exactly `tran_gc` it rewrites the key in place to `acl`, a flag f2fs knows and enables by default, so the parser accepts it. The stock fstab line is unchanged. An earlier version turned `-ENOPARAM` into 0 with a return probe; that had no effect, because `vfs_parse_fs_param()` rejects the unknown key itself (`Unknown parameter`, `-EINVAL`) |
| `soc-pcm.c`: front end without back end (`CONFIG_SND_SOC_DPCM_FE_WITHOUT_BE`) | The audio machine driver wires every front end to an always-connected anchor back end (`ch6n-fe-anchor` in `mt6768-mt6358.c`) |
| `pidfs`: no `EPOLLHUP` after reap | Dropped. LineageOS `lmkd` does not need it; a stock ROM with its vendor `lmkd` is not supported on this kernel |
| Root `BUILD.bazel`: fragment, extra module outs, private headers | `ch6n/BUILD.bazel` builds its own `kernel_build`; the private headers are copies in `ch6n/modules/include/private/` |
| `gki_defconfig` edits | `ch6n_defconfig` |

## pm_qos_compat

The 4.14 drivers use core functions and variables that the GKI kernel does not export. `pm_qos_compat.ko` loads first
(it is the first entry of every load list) and every other module depends on it:

* It finds the functions by name (`kallsyms_lookup_name` through a kprobe at load time) and exports a wrapper with
  the same name and the exact prototype, for example `nr_iowait_cpu`, `cpu_util_cfs`, `sched_setaffinity`,
  `tick_get_device`, `irq_enter`/`irq_exit`, `device_online`/`device_offline`, `mmc_detach_bus`, `pm_qos_read_value`. The
  prototypes must match because kCFI checks the call.
* `ch6n_ksym(name)` and the `CH6N_KSYM_ADDR`, `CH6N_KSYM_PTR`, `CH6N_KSYM_VAL` macros (`include/ch6n/ksym.h`) read
  unexported core variables such as `saved_command_line`, `module_kset`, `hrtimer_bases`.
* `ch6n_tracepoint_probe_register()` attaches a probe to a core tracepoint by name; tracepoints are not exported
  either (used by `mtk_met_drv`, `mtk_task_turbo`, `mtk_mtprof`, `fpsgo`).

The list of wrappers is `ch6n/modules/pm_qos_compat/ch6n_ksyms.c`. It is generated from the symbols the modules import
(`llvm-nm` of the module set against the exports of the core).

## Image details

* `Image.gz` goes through `ch6n_lk_kernel` (`ch6n/BUILD.bazel`). The MediaTek bootloader (LK) scans the decompressed
  kernel backwards for the FDT magic (`d0 0d fe ed`) and takes the first hit as an appended dtb. The 6.18 `Image` holds
  `__dtb_empty_root`, so LK would start with an empty tree. The magic is broken in the copy that goes into the boot image;
  the kernel never reads it, because the boot image carries the real dtb.
* Ramdisks are built with xz (`BOARD_RAMDISK_USE_XZ` in the device tree), which `CONFIG_RD_XZ` allows.

## Open points

* **kCFI.** The kernel is strict. A vendor callback whose type differs from the pointer it is stored in traps when it is
  called. The recovery boot (113 modules) shows no trap; Android has not run long enough to say the same there.
* **Android boot.** Recovery runs. Android reaches `zygote` and `system_server` but does not finish booting and stays in
  the boot animation. `vendor.thermal-hal` aborts (`ThermalHAL could not be initialized properly`), and
  `composer`, `allocator`, `fingerprint` and `surfaceflinger` produce crash dumps. The cause is not confirmed; the thermal
  sysfs paths of this kernel against the stock ones are the first thing to compare.
* **Unchecked at runtime.** The `tran_gc` GC thread (`/proc/tran_gc_debug`), the DPCM anchor back end, a `regulator_put`
  warning in `mt_usb_exit` at shutdown, and `debug-kinfo` staying deferred (a GKI driver, harmless).
* **Private header copies.** `ch6n/modules/include/private/` copies headers of this branch (`kernel/sched/sched.h`,
  `cqhci.h`, binder, fbdev core). They are refreshed with the branch ([MAINTENANCE.md](MAINTENANCE.md)).
