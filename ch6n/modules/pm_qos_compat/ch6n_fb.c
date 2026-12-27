// SPDX-License-Identifier: GPL-2.0
/*
 * kallsyms / power_kobj helpers (the fb notifier chain is now the real one from CONFIG_FB=y).
 */
#include <linux/module.h>
#include <linux/notifier.h>
#include <linux/fb.h>

/*
 * A few vendor drivers poke core objects GKI does not export (power_kobj, ...). kallsyms_lookup_name() is not
 * exported either: borrow its address through a kprobe once and resolve by name.
 */
#include <linux/kprobes.h>
#include <linux/kobject.h>

static unsigned long (*ch6n_klookup)(const char *name);

unsigned long ch6n_kallsyms_lookup_name(const char *name)
{
	if (!ch6n_klookup) {
		struct kprobe kp = { .symbol_name = "kallsyms_lookup_name" };

		if (register_kprobe(&kp))
			return 0;
		ch6n_klookup = (void *)kp.addr;
		unregister_kprobe(&kp);
	}
	return ch6n_klookup(name);
}
EXPORT_SYMBOL_GPL(ch6n_kallsyms_lookup_name);

struct kobject *ch6n_power_kobj(void)
{
	struct kobject **pk = (struct kobject **)ch6n_kallsyms_lookup_name("power_kobj");

	return pk ? *pk : NULL;
}
EXPORT_SYMBOL_GPL(ch6n_power_kobj);
