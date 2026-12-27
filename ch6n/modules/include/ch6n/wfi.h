/* SPDX-License-Identifier: GPL-2.0 */
#ifndef CH6N_WFI_H
#define CH6N_WFI_H

#include <asm/barrier.h>
#include <asm/cpuidle.h>

/*
 * WFI for the vendor idle drivers, same steps as the kernel's cpu_do_idle().
 * With pseudo-NMIs (irqchip.gicv3_pseudo_nmi=1) interrupts are masked at the
 * GIC priority mask while "disabled", and a bare WFI is never woken up: the
 * CPU stays in idle for good.
 */
static __always_inline void ch6n_wfi(void)
{
	struct arm_cpuidle_irq_context context;

	arm_cpuidle_save_irq_context(&context);
	dsb(sy);
	wfi();
	arm_cpuidle_restore_irq_context(&context);
}

#endif
