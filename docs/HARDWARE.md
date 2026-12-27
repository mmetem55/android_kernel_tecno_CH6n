<!-- SPDX-License-Identifier: GPL-2.0 -->
<!-- SPDX-FileCopyrightText: 2026 The CH6n port contributors -->
# Hardware

Only what this tree implements. State: the kernel boots recovery on the device with all of the first-stage modules; Android userspace starts but the boot does not complete yet ([KERNEL.md](KERNEL.md#open-points)). Per-block runtime checks beyond that are not done.

| Block | Implementation |
|---|---|
| SoC | MediaTek MT6768 / MT6769H (Helio G88), device tree `arch/arm64/boot/dts/mediatek/ch6n.dts` |
| Storage | eMMC 5.1 on `mtk_msdc` (HS400); command queue through the ACK `cqhci` library (`CH6N_CQHCI` in `mtk_sd.h`, host registers at +0x800) |
| eMMC health | `tran_ehr.c`: vendor health report for hynix, samsung, foresee, micron, kingston, ymtc, selected by the CID manufacturer id; `/proc/tran_healthinfo/healthinfo_show`, `healthinfo_upload`, `/proc/tran_mmc_cid` |
| f2fs | `tran_f2fs`: GC policy as a module over the official sysfs/statfs interfaces (idle detection, charging, free-segment thresholds), `/proc/tran_gc_debug/*`, RHI report through `tranlog`/athena |
| Fingerprint | `tran_fp` core, vendors Silead and Chipone (the vendors enabled in the stock config) and CDFinger; `/proc/fp_id` |
| Display | `mtk_video` (disp, DSI, mtkfb) with the LCM panel drivers of the stock kernel; `lcm_name` sysfs attribute |
| Touch | NT36xxx (SPI) and Goodix |
| Camera | MediaTek ISP/CCU/imgsensor stack with the sensors the stock kernel lists |
| Audio | MT6358 machine driver with the Transsion external amplifier control (`tran_audio,audio`) |
| Charging | MT6370/RT9471 path, MTK charger manager with Transsion HVDCP2.0 / TC30 algorithms, `tran_battery` |
| Connectivity | MT6631 combo: `wmt_drv`, `wlan_drv_gen4m` (`CONNAC`, AXI), `bt_drv`, `gps_drv`, `fmradio_drv` |
| Sensors | MTK sensor hub, accelerometer/gyroscope/proximity/light drivers of the stock kernel |
| Logging | `tranlog` (netlink/athena), `mtk_ram_console`, pstore |

Stock-only functions that are not reproduced are not built (see [MODULES.md](MODULES.md)).

## Device tree

The sources live in `arch/arm64/boot/dts/mediatek/` (`ch6n.dts`, `ch6n-overlay.dtso`, `mt6768.dtsi`, `bat_setting/`, ...)
and the MT6768 binding headers in `include/dt-bindings/`, the way the upstream MediaTek trees are laid out. The
`Makefile` of that directory builds `ch6n.dtb` and `ch6n-overlay.dtbo` with symbols (`-@`): the bootloader applies the
overlay (dtbo partition) onto the base tree.

* The sources follow the dtb/dtbo of the R3 firmware (599 nodes), with two 6.18 changes written into `ch6n.dts`: the
  PSCI idle state compatibles and `regulator-always-on` on the SoC supplies.
* `ch6n-autoconf.h` holds the kernel config symbols the sources test with `#if`, with the stock values.
* Node order matters: dtc keeps the order of the first definition of a node and platform devices are created in tree
  order. The list at the top of `ch6n.dts` names every node in that order; `mtk_cameraisp`, for example, needs
  `imgsys_config` before `dip1`. A new node goes into the list at its place.
* The I2C and SPI controllers carry `#address-cells = <1>; #size-cells = <0>` at the end of `ch6n.dts` (the 4.14 tree
  relied on dtc defaults).
