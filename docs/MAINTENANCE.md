<!-- SPDX-License-Identifier: GPL-2.0 -->
<!-- SPDX-FileCopyrightText: 2026 The CH6n port contributors -->
# Keeping up with `android17-6.18`

The core is Google's, so taking its new commits is a merge of a branch that has no competing changes.

```sh
git remote add aosp https://android.googlesource.com/kernel/common     # once
git fetch aosp android17-6.18
git merge aosp/android17-6.18
```

The two paths where this tree and the branch both write are `arch/arm64/boot/dts/mediatek/Makefile` (a few added lines
at the top) and `arch/arm64/boot/dts/mediatek/` itself (new files only). A conflict anywhere else means a core file was
edited by mistake and should be undone, not resolved.

## After a merge

1. `tools/bazel build --config=fast //common/ch6n:ch6n //common/ch6n/modules:ch6n_modules`. A module that fails to
   compile uses an interface the branch changed; the compat headers (`ch6n/modules/include/ch6n/compat-*.h`) take such
   differences.
2. **modpost errors** (`"<symbol>" [<module>.ko] undefined!`) mean a module imports a core symbol that is not exported.
   Add a wrapper to `ch6n/modules/pm_qos_compat/ch6n_ksyms.c` with the exact prototype of the core header, or read the
   variable through `CH6N_KSYM_*`.
3. Refresh the copies of private headers in `ch6n/modules/include/private/` (`cp` of the same paths from the checked-out
   branch) and the two driver copies when their upstream changed:
   `drivers/mmc/host/mtk-sd.c` -> `ch6n/modules/mtk_sd/mtk-sd.c` and
   `drivers/iio/adc/mt6577_auxadc.c` -> `ch6n/modules/mt6577_auxadc/mt6577_auxadc.c` (keep the MT6768 compatible line).
4. Compare `arch/arm64/configs/gki_defconfig` with `ch6n_defconfig`: new `gki_defconfig` lines belong into
   `ch6n_defconfig` too; the device lines at its end stay.
5. If the branch moves to a new Android release or kernel version, `ch6n/BUILD.bazel` is the only Kleaf file to check
   (`DEFAULT_GKI_OUTS`, `get_gki_modules_list`).

## What not to do

Do not edit a file outside `ch6n/`, `arch/arm64/boot/dts/mediatek/` (device files), `arch/arm64/configs/ch6n_defconfig`,
`include/dt-bindings/` (device headers) and `docs/` to make the device work. The place for such a change is a module, the
device tree or the command line ([KERNEL.md](KERNEL.md)).
