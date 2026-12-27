<!-- SPDX-License-Identifier: GPL-2.0 -->
<!-- SPDX-FileCopyrightText: 2026 The CH6n port contributors -->
# Build

From a clean clone to the files the LineageOS build installs. Commands are for an Android Common Kernel (Kleaf)
workspace.

## What gets built

`ch6n/BUILD.bazel` declares one `kernel_build`, `//common/ch6n:ch6n`: the unmodified `android17-6.18` sources, configured
with `arch/arm64/configs/ch6n_defconfig` ([KERNEL.md](KERNEL.md)). It produces the kernel images, the dtb and dtbo,
the GKI modules that the config builds (`module_implicit_outs`, plus the KUnit modules the GKI config enables) and 23
device in-tree modules (`module_outs`). The out-of-tree drivers are 98 `ddk_module` targets in
`ch6n/modules/BUILD.bazel`, built against that kernel.

There is no prebuilt GKI in this build and no `kmi_symbol_list`: the modules are built for this kernel, so a module
can import every symbol that is exported to modules. Core symbols that are not exported are provided by
`pm_qos_compat.ko` ([KERNEL.md](KERNEL.md#pm_qos_compat)).

## Workspace

The workspace is a repo checkout of the `android17-6.18` manifest with `kernel/common` replaced by this repository:

```sh
repo init -u https://android.googlesource.com/kernel/manifest -b common-android17-6.18 --depth=1 --no-tags
mkdir -p .repo/local_manifests
cat > .repo/local_manifests/ch6n.xml <<'X'
<?xml version="1.0" encoding="UTF-8"?>
<manifest>
  <remove-project name="kernel/common" />
  <remote name="ch6n" fetch="https://github.com/" />
  <project path="common" name="mmetem55/android_kernel_tecno_CH6n" remote="ch6n"
           revision="android17-6.18" clone-depth="1" />
</manifest>
X
repo sync -c -j8 --no-tags
```

## Targets

```sh
tools/bazel build --config=fast //common/ch6n:ch6n //common/ch6n/modules:ch6n_modules
tools/bazel build --config=fast //common/ch6n:ch6n_modules_install //common/ch6n:ch6n_images //common/ch6n:ch6n_dtbo
tools/bazel run   --config=fast //common/ch6n:ch6n_dist -- --destdir=out/ch6n/dist
```

| Target | What it is |
|---|---|
| `//common/ch6n:ch6n` | kernel, GKI and in-tree modules, `ch6n.dtb`, `ch6n-overlay.dtbo` |
| `//common/ch6n/modules:ch6n_modules` | the out-of-tree drivers, one `ddk_module` each |
| `//common/ch6n:ch6n_modules_install` | all modules staged together, with `modules.dep` |
| `//common/ch6n:ch6n_images` | initramfs with the first-stage and recovery modules (`/lib/modules`, `modules.load`, `modules.load.recovery`) |
| `//common/ch6n:ch6n_dtbo` | `dtbo.img` from the overlay |
| `//common/ch6n:ch6n_lk_kernel` | `Image.gz` that the MediaTek bootloader boots, and `System.map` |
| `//common/ch6n:ch6n_dist` | what the LineageOS build installs: `Image.gz`, `dtb.img`, `dtbo.img`, every `.ko` (including `libarc4.ko` through `ch6n_libarc4`), `system_dlkm.modules.load` |

One module on its own: `tools/bazel build --config=fast //common/ch6n/modules:<name>`. The build has no `kmi_symbol_list`
and no symbol trimming (`CONFIG_TRIM_UNUSED_KSYMS` is off), so `--notrim` and `--nokmi_symbol_list_violations_check` are
not needed.

## LineageOS

`device/tecno/CH6n` sets `TARGET_KERNEL_PLATFORM_TARGET := ch6n`; `vendor/lineage/build/tasks/kernel.mk` runs
`//common/ch6n:ch6n_dist`, installs the result, and builds `vendor_boot` (first-stage modules, dtb, command line) and
`vendor_dlkm` (the rest) from the load lists in `ch6n/`. The kernel is not built by Soong.

## Device tree

The sources are in `arch/arm64/boot/dts/mediatek/` ([HARDWARE.md](HARDWARE.md)). The `Makefile` of that directory builds
`ch6n.dtb` and `ch6n-overlay.dtbo` with symbols (`-@`), the way other MediaTek trees do; the bootloader applies the overlay
from the `dtbo` partition onto the base tree. Both are listed in `outs` of `//common/ch6n:ch6n`.

## Check before you flash

1. **vermagic equals the kernel's `uname -r`.** The modules are built together with the kernel, so this holds unless
   modules from two builds are mixed.
2. **No unresolved symbols.** `modpost` errors are failures. An unexported core symbol is fixed in `pm_qos_compat`
   ([MAINTENANCE.md](MAINTENANCE.md)).
3. **Load order.** Every module in a `*.modules.load` list is loaded after all modules it imports from, and
   `pm_qos_compat.ko` is first.
4. **`boot` size.** `boot` (kernel + ramdisk) must stay below 33 554 432 bytes on the stock partition table.
5. **Images.** The bootloader verifies them through `vbmeta`; flash a `vbmeta` that matches the images.
