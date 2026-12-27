<!-- SPDX-License-Identifier: GPL-2.0 -->
<!-- SPDX-FileCopyrightText: 2026 The CH6n port contributors -->
# Contributing

Reports and patches are welcome.

## Before reporting a problem

Say which device you have: the **TECNO Camon 18 (CH6n)**, or another MT6768/MT6769H phone. Most of the driver set is
SoC-level and should carry over; the device tree is the CH6n's.

| | |
|---|---|
| Kernel release | `uname -r` on the phone |
| Build identity | this repository's commit and `clang --version` |
| What you ran | the exact commands |
| What happened | the real output, trimmed but not paraphrased |

For a module that does not load, include `dmesg` around the `insmod` and the output of `modinfo`.

## Patches

* One change per commit; the message says why.
* **The core stays unmodified** ([docs/KERNEL.md](docs/KERNEL.md)). A patch that edits a core file is not applied; it
  goes into a module, the device tree or the command line.
* Keep new driver code in `ch6n/modules/<name>/` with a `ddk_module` target in `ch6n/modules/BUILD.bazel`, add the module
  to a load list in `ch6n/` (a module must come after everything it imports from) and to `ch6n/modules/MODULES.tsv`.
* A change of the device tree in `arch/arm64/boot/dts/mediatek/` is checked with `dtc` (the build does that).
