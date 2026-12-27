/* SPDX-License-Identifier: GPL-2.0 */
#ifndef __FREEZENET_H__
#define __FREEZENET_H__
#include <linux/types.h>
void freezed_wakeup_app(u32 uid);
int freezed_wakeup_binder(u32 uid);
int freezed_canfreeze_binder(u32 uid);
#endif
