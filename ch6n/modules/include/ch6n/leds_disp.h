/* SPDX-License-Identifier: GPL-2.0 */
/*
 * mtk_leds is loaded before mtk_platform (which holds the display driver and uses mtk_leds), so it cannot
 * link to the display functions. The published source solved that with weak empty functions; a weak
 * definition inside mtk_leds wins over the real function of the other module, so the user brightness never
 * reached AAL (AALService then stays at its default of about 2520/4095 whatever the setting is).
 * mtk_platform fills this table when it loads, mtk_leds calls through it.
 */
#ifndef CH6N_LEDS_DISP_H
#define CH6N_LEDS_DISP_H

struct ch6n_leds_disp_ops {
	void (*aal_notify)(int bl);
	bool (*aal_is_support)(void);
	int (*bls_set_max)(unsigned int level);
	int (*bls_set)(int level);
	int (*fb_set)(unsigned int level);
	void (*pq_notify)(int bl);
};

extern struct ch6n_leds_disp_ops ch6n_leds_disp;

#endif
