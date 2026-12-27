<!-- SPDX-License-Identifier: GPL-2.0 -->
<!-- SPDX-FileCopyrightText: 2026 The CH6n port contributors -->
# Out-of-tree drivers

96 `ddk_module` targets (1 378 sources) for the CH6n device; 94 of them are separate `.ko` files in the
shipped set, the merged `mtk_platform`, `mtk_sched` and `mtk_vcodec` carry the former members.

This directory is part of the kernel repository it builds against — kernel and drivers are one tree.
Build instructions, ABI checking and the inventory are in the kernel's documentation:

- [`docs/BUILD.md`](../../docs/BUILD.md) — building the set and single modules
- [`docs/MODULES.md`](../../docs/MODULES.md) — inventory, load order, provenance, merged modules
- [`MODULES.tsv`](MODULES.tsv) — the generated per-module table

## License

GPL-2.0. Files that arrived with MediaTek's dual GPL-2.0/BSD header keep it unchanged. Code that was
reverse engineered from the stock kernel carries no vendor source; it was written from the decompiled
behaviour.
