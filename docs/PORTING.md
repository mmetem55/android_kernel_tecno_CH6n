<!-- SPDX-License-Identifier: GPL-2.0 -->
<!-- SPDX-FileCopyrightText: 2026 The CH6n port contributors -->
# Porting to another board

The method, in the order that worked. Most of the cost is in the first two steps; the rest follows from them.

## 1. Take the device tree from the device, not from a similar one

Decode the stock `dtb` and `dtbo` of the unit (`dtc -I dtb`), write the source under
`arch/arm64/boot/dts/mediatek/` and compare it node by node with the decoded tree. The SoC tree comes from the closest
open source (here the Redmi 9 `mt6768.dtsi`), the board is the device's own: GPIO numbering, regulator ranges and panel
timings differ per board even when the chip does not. `ch6n.dts` follows the dtb/dtbo of the R3 firmware (599 nodes).

## 2. Decide what is a module and what is not

The stock kernel is 4.14 with every driver built in, so there is no shipped `modules.load` to copy. The facts come from
the stock Image: the `.config` is embedded (`IKCFG_ST`) and `kallsyms` tells which source files are really in the image.
Decide the module set from them, not from the reference tree that provides the sources.

Then check your build against the load lists by name. "No build failures" says nothing on its own: a set can build clean
and still be missing modules the device needs. Compare the dist with `vendor_boot.modules.load`,
`vendor_boot.modules.load.recovery` and `vendor_dlkm.modules.load` module by module, not by exit code.

Watch for modules whose Makefile builds the module name out of a variable (`MODULE_NAME := wlan_drv_gen4m_$(...)`,
`obj-m += $(MODULE_NAME).o`): a tool that scans Makefiles for `obj-m` without expanding variables does not see them and
does not report them as failures either. The MediaTek connectivity drivers (Wi-Fi, BT, GPS, FM, WMT) are written this way.

Not everything in the load lists is out-of-tree. 23 listed modules are `module_outs` of the device `kernel_build`, ACK
drivers such as `8250_mtk`, `cfg80211`, `mac80211` and the pin-controller libraries `pinctrl-paris`,
`pinctrl-mtk-common-v2` and `mtk-eint` ([MODULES.md](MODULES.md)). `libarc4` comes from the ACK `lib/crypto`. Check the
actual provider and dependencies of a module instead of assuming it is in the out-of-tree group.

## 3. Build the modules against the exact kernel

Use Kleaf DDK with the headers and symbol metadata of the kernel they load into. Here the kernel is built from the
unmodified `android17-6.18` sources with `ch6n_defconfig` (`//common/ch6n:ch6n`), so `modpost` resolves imports at build
time and vermagic matches. Core symbols that are not exported are not patched in; `pm_qos_compat.ko` provides them by
name ([KERNEL.md](KERNEL.md#pm_qos_compat)).

## 4. Expect the ABI, not the code, to be the wall

Porting a driver across kernel versions is mostly mechanical (`ch6n/modules/include/ch6n/compat-*.h`). What is not
mechanical is the scheduler, cpufreq and devfreq API drift: the MediaTek performance and DVFS helpers need real rework.
Under kCFI a wrapper must also have the exact prototype of the core function it replaces.

## 5. Convert, merge, order

Convert each driver directory to a `ddk_module`, resolve cross-module calls, then break symbol cycles by merging the
modules that call each other in a loop (`mtk_platform`, `mtk_sched`, `mtk_vcodec`); a valid load order must exist.

## 6. Reverse engineer what has no source

Transsion-only code comes from the stock Image: carve a function range, import it as a raw binary in Ghidra and
decompile; relocations (RELA) give function pointer tables, `llvm-objdump -dr` on stock `.ko` files gives symbol names.

## 7. Partition layout and ROM glue

Read the boot header (`unpack_bootimg`); the first-stage modules go into the ramdisk that holds the eMMC host and its
suppliers. The LineageOS device tree (`device/tecno/CH6n`) reads the load lists from `ch6n/` and installs the kernel dist.

## 8. Verify on the device, not in an emulator

An emulator catches build mistakes and nothing else; physical addresses, the bootloader and `vendor_boot` are only
tested on the phone.
