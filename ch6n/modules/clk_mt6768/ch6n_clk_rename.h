#pragma once
/* keep the vendor 4.14 clk library private: GKI already exports mtk_clk_* */
#define get_mtk_clk_lock ch6n_get_mtk_clk_lock
#define get_mtk_mtcmos_lock ch6n_get_mtk_mtcmos_lock
#define mtk_alloc_clk_data ch6n_mtk_alloc_clk_data
#define mtk_clk_fixup_divider ch6n_mtk_clk_fixup_divider
#define mtk_clk_gate_ops_no_setclr ch6n_mtk_clk_gate_ops_no_setclr
#define mtk_clk_gate_ops_no_setclr_inv ch6n_mtk_clk_gate_ops_no_setclr_inv
#define mtk_clk_gate_ops_setclr ch6n_mtk_clk_gate_ops_setclr
#define mtk_clk_gate_ops_setclr_inv ch6n_mtk_clk_gate_ops_setclr_inv
#define mtk_clk_register_composite ch6n_mtk_clk_register_composite
#define mtk_clk_register_composites ch6n_mtk_clk_register_composites
#define mtk_clk_register_cpumuxes ch6n_mtk_clk_register_cpumuxes
#define mtk_clk_register_dividers ch6n_mtk_clk_register_dividers
#define mtk_clk_register_factors ch6n_mtk_clk_register_factors
#define mtk_clk_register_fixed_clks ch6n_mtk_clk_register_fixed_clks
#define mtk_clk_register_fixup_dividers ch6n_mtk_clk_register_fixup_dividers
#define mtk_clk_register_gate ch6n_mtk_clk_register_gate
#define mtk_clk_register_gates ch6n_mtk_clk_register_gates
#define mtk_clk_register_mux ch6n_mtk_clk_register_mux
#define mtk_clk_register_muxes ch6n_mtk_clk_register_muxes
#define mtk_clk_register_plls ch6n_mtk_clk_register_plls
#define mtk_clk_register_ref2usb_tx ch6n_mtk_clk_register_ref2usb_tx
#define mtk_mux_clr_set_upd_ops ch6n_mtk_mux_clr_set_upd_ops
#define mtk_mux_gate_clr_set_upd_ops ch6n_mtk_mux_gate_clr_set_upd_ops
#define mtk_mux_gate_ops ch6n_mtk_mux_gate_ops
#define mtk_mux_ops ch6n_mtk_mux_ops

/*
 * __clk_lookup()/__clk_get_enable_count() are clk-core internals (not exported): every clk this module registers
 * is tracked by name (clk_register*() wrappers below) and looked up locally.
 */
#include <linux/clk-provider.h>
#include <linux/err.h>
#include <linux/kernel.h>
void ch6n_clk_track(const char *name, struct clk *clk);
struct clk *ch6n_clk_lookup(const char *name);
static inline struct clk *ch6n_clk_register(struct device *dev, struct clk_hw *hw)
{
	const char *n = hw->init ? hw->init->name : NULL;
	struct clk *c = clk_register(dev, hw);

	if (!IS_ERR(c) && n)
		ch6n_clk_track(n, c);
	return c;
}
#define clk_register(dev, hw) ch6n_clk_register(dev, hw)
#define clk_register_fixed_rate(dev, name, pname, flags, rate) ({ \
	struct clk *__c = (clk_register_fixed_rate)(dev, name, pname, flags, rate); \
	if (!IS_ERR(__c)) ch6n_clk_track(name, __c); __c; })
#define clk_register_fixed_factor(dev, name, pname, flags, mult, div) ({ \
	struct clk *__c = (clk_register_fixed_factor)(dev, name, pname, flags, mult, div); \
	if (!IS_ERR(__c)) ch6n_clk_track(name, __c); __c; })
#define __clk_lookup(n)			ch6n_clk_lookup(n)
#define __clk_get_enable_count(c)	(__clk_is_enabled(c) ? 1 : 0)
