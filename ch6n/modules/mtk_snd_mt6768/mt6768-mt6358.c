// SPDX-License-Identifier: GPL-2.0
//
// mt6768-mt6358.c  --  mt6768 mt6358 ALSA SoC machine driver
//
// Copyright (c) 2018 MediaTek Inc.
// Copyright (C) 2021 XiaoMi, Inc.
// Author: Michael Hsiao <michael.hsiao@mediatek.com>

#include <linux/module.h>
#include <linux/mod_devicetable.h>
#include <linux/of.h>
#include <linux/pm_runtime.h>
#include <sound/pcm_params.h>
#include <sound/soc.h>

#include "mt6768-afe-common.h"
#include "mtk-afe-platform-driver.h"
#include "mt6768-afe-clk.h"
#include "mt6768-afe-gpio.h"
#include "mt6358.h"
#include "mtk-sp-spk-amp.h"
#include <linux/gpio.h>
#include <linux/of_gpio.h>
#include <linux/delay.h>
#include <linux/spinlock.h>
#include "mtk-sp-common.h"
/*
 * if need additional control for the ext spk amp that is connected
 * after Lineout Buffer / HP Buffer on the codec, put the control in
 * mt6768_mt6358_spk_amp_event()
 */
#define EXT_SPK_AMP_W_NAME "Ext_Speaker_Amp"

static const char *const mt6768_spk_type_str[] = {MTK_SPK_NOT_SMARTPA_STR,
						  MTK_SPK_RICHTEK_RT5509_STR,
						  MTK_SPK_MEDIATEK_MT6660_STR};
static const char *const mt6768_spk_i2s_type_str[] = {MTK_SPK_I2S_0_STR,
						      MTK_SPK_I2S_1_STR,
						      MTK_SPK_I2S_2_STR,
						      MTK_SPK_I2S_3_STR,
						      MTK_SPK_I2S_5_STR};

static const struct soc_enum mt6768_spk_type_enum[] = {
	SOC_ENUM_SINGLE_EXT(ARRAY_SIZE(mt6768_spk_type_str),
			    mt6768_spk_type_str),
	SOC_ENUM_SINGLE_EXT(ARRAY_SIZE(mt6768_spk_i2s_type_str),
			    mt6768_spk_i2s_type_str),
};

/*
 * Transsion external speaker amplifier ("tran_audio,audio" DT node).  The amp is a pulse-coded
 * (AW87xxx/FS16xx style) part: N low/high pulses on the enable gpio select the mode.
 * Reconstructed from the stock tran_ext_amp_sel / Tran_AudDrv_GPIO_Single_Speaker_Sel.
 */
static int tran_extamp_gpio = -1;	/* extamp_gpio */
static int tran_dual_gpio = -1;		/* dual_speaker_gpio */
static int tran_extamp_mode = -1;	/* extamp_mode: pulses for music */
static int tran_extamp_speech_mode = -1;	/* extamp_speech_mode */
static int tran_receiver_mode = -1;	/* receiver_mode */
static int tran_pa_type_gpio = -1;	/* amp_type_gpio */
static int tran_pa_type;		/* 0 = AW PA, 1 = FS PA */
static bool tran_loopback;

static void tran_gpio_pulses(int gpio, int cnt, bool en)
{
	unsigned int d = tran_pa_type == 1 ? 10 : 2;

	if (!en) {
		gpio_set_value(gpio, 0);
		return;
	}
	if (tran_pa_type == 1) {
		gpio_set_value(gpio, 1);
		udelay(300);
	}
	while (cnt-- > 0) {
		gpio_set_value(gpio, 0);
		udelay(d);
		gpio_set_value(gpio, 1);
		udelay(d);
	}
}

/* mode: 0 music, 1 speech, 2 receiver */
static void Tran_AudDrv_GPIO_Single_Speaker_Sel(bool en, int mode)
{
	int cnt = 0;

	switch (mode) {
	case 0:
		cnt = tran_extamp_mode;
		break;
	case 1:
		cnt = tran_extamp_speech_mode;
		break;
	case 2:
		cnt = tran_receiver_mode;
		break;
	}
	tran_gpio_pulses(tran_extamp_gpio, cnt, en);
}

static void tran_ext_amp_sel(bool en, int mode)
{
	int cnt = 0;

	if ((tran_extamp_gpio | tran_extamp_mode | tran_extamp_speech_mode) < 0)
		return;
	if (!tran_loopback)
		Tran_AudDrv_GPIO_Single_Speaker_Sel(en, mode);
	if (tran_dual_gpio < 0)
		return;
	switch (mode) {
	case 0:
		cnt = tran_extamp_mode;
		break;
	case 1:
		cnt = tran_extamp_speech_mode;
		break;
	case 2:
		cnt = tran_receiver_mode;
		break;
	}
	tran_gpio_pulses(tran_dual_gpio, cnt, en);
}

static int Tran_2N1_Speaker_Get(struct snd_kcontrol *kcontrol, struct snd_ctl_elem_value *ucontrol)
{
	pr_info("Tran_2N1_Speaker_Get\n");
	return 0;
}

static int Tran_2N1_Speaker_Set(struct snd_kcontrol *kcontrol, struct snd_ctl_elem_value *ucontrol)
{
	if (ucontrol->value.integer.value[0]) {
		pr_info("Tran_2N1_Speaker_Change+++ ON\n");
		Tran_AudDrv_GPIO_Single_Speaker_Sel(true, tran_loopback ? 0 : 2);
		msleep(40);
	} else {
		pr_info("Tran_2N1_Speaker_Change+++ OFF\n");
		gpio_set_value(tran_extamp_gpio, 0);
		udelay(500);
	}
	return 0;
}

static int Tran_LoopBack_Get(struct snd_kcontrol *kcontrol, struct snd_ctl_elem_value *ucontrol)
{
	pr_info("%s()\n", __func__);
	return 0;
}

static int Tran_LoopBack_Set(struct snd_kcontrol *kcontrol, struct snd_ctl_elem_value *ucontrol)
{
	tran_loopback = !!ucontrol->value.integer.value[0];
	if (tran_loopback)
		pr_info("%s(), loopback true!\n", __func__);
	else
		pr_info("%s(), loopback false!\n", __func__);
	return 0;
}

static int Tran_MidTest_AudDrv_GPIO_Speaker_Get(struct snd_kcontrol *kcontrol,
						struct snd_ctl_elem_value *ucontrol)
{
	pr_info("Tran_MidTest_AudDrv_GPIO_Speaker_Get\n");
	return 0;
}

static int Tran_MidTest_AudDrv_GPIO_Speaker_Set(struct snd_kcontrol *kcontrol,
						struct snd_ctl_elem_value *ucontrol)
{
	if (ucontrol->value.integer.value[0]) {
		pr_info("Tran_MidTest_AudDrv_GPIO_Speaker_Sel+++ ON\n");
		if (gpio_get_value(tran_extamp_gpio))
			gpio_set_value(tran_extamp_gpio, 0);
		tran_loopback = true;
	} else {
		pr_info("Tran_MidTest_AudDrv_GPIO_Speaker_Sel+++ OFF\n");
		if (!gpio_get_value(tran_extamp_gpio))
			Tran_AudDrv_GPIO_Single_Speaker_Sel(true, 0);
		tran_loopback = false;
	}
	mdelay(40);
	return 0;
}

static int Tran_Amp_PA_Type_Get(struct snd_kcontrol *kcontrol, struct snd_ctl_elem_value *ucontrol)
{
	pr_info("%s() amp pa type = %d\n", __func__, tran_pa_type);
	ucontrol->value.integer.value[0] = tran_pa_type;
	return 0;
}

static int Tran_Amp_PA_Type_Set(struct snd_kcontrol *kcontrol, struct snd_ctl_elem_value *ucontrol)
{
	pr_info("%s()\n", __func__);
	return 0;
}

static void tran_parse_dts_node(void)
{
	struct device_node *np = of_find_compatible_node(NULL, NULL, "tran_audio,audio");
	unsigned long flags;
	static DEFINE_SPINLOCK(lock);
	u32 v;

	if (!np)
		return;
	tran_extamp_gpio = of_get_named_gpio(np, "extamp_gpio", 0);
	tran_dual_gpio = of_get_named_gpio(np, "dual_speaker_gpio", 0);
	tran_pa_type_gpio = of_get_named_gpio(np, "amp_type_gpio", 0);
	pr_info("tran_parse_dts_node() pa_type_gpio = %d, value = %d\n", tran_pa_type_gpio,
		gpio_get_value(tran_pa_type_gpio));
	/* the PA-type strap reads low for the FS PA */
	if (gpio_get_value(tran_pa_type_gpio)) {
		pr_info("tran_parse_dts_node() use aw pa\n");
		tran_pa_type = 0;
		if (of_property_read_u32(np, "extamp_mode", &v) == 0)
			tran_extamp_mode = v;
		if (of_property_read_u32(np, "extamp_speech_mode", &v) == 0)
			tran_extamp_speech_mode = v;
		if (of_property_read_u32(np, "receiver_mode", &v) == 0)
			tran_receiver_mode = v;
	} else {
		pr_info("tran_parse_dts_node() use fs pa\n");
		tran_pa_type = 1;
		if (of_property_read_u32(np, "fs_extamp_mode", &v) == 0)
			tran_extamp_mode = v;
		if (of_property_read_u32(np, "fs_extamp_speech_mode", &v) == 0)
			tran_extamp_speech_mode = v;
		if (of_property_read_u32(np, "fs_receiver_mode", &v) == 0)
			tran_receiver_mode = v;
	}
	pr_info("tran_parse_dts_node gpio = %d dualspeaker_gpio %d speech_mode %d\n",
		tran_extamp_gpio, tran_dual_gpio, tran_extamp_speech_mode);

	if (tran_pa_type == 1 && tran_extamp_gpio >= 0) {
		/* FS PA wake-up pulse on both amps */
		spin_lock_irqsave(&lock, flags);
		gpio_set_value(tran_extamp_gpio, 0);
		udelay(20);
		gpio_set_value(tran_extamp_gpio, 1);
		udelay(500);
		gpio_set_value(tran_extamp_gpio, 0);
		if (tran_dual_gpio >= 0) {
			gpio_set_value(tran_dual_gpio, 0);
			udelay(20);
			gpio_set_value(tran_dual_gpio, 1);
			udelay(500);
			gpio_set_value(tran_dual_gpio, 0);
		}
		spin_unlock_irqrestore(&lock, flags);
	}
}

static int mt6768_spk_type_get(struct snd_kcontrol *kcontrol,
			       struct snd_ctl_elem_value *ucontrol)
{
	int idx = mtk_spk_get_type();

	pr_debug("%s() = %d\n", __func__, idx);
	ucontrol->value.integer.value[0] = idx;
	return 0;
}

static int mt6768_spk_i2s_out_type_get(struct snd_kcontrol *kcontrol,
				       struct snd_ctl_elem_value *ucontrol)
{
	int idx = mtk_spk_get_i2s_out_type();

	pr_debug("%s() = %d\n", __func__, idx);
	ucontrol->value.integer.value[0] = idx;
	return 0;
}

static int mt6768_spk_i2s_in_type_get(struct snd_kcontrol *kcontrol,
				      struct snd_ctl_elem_value *ucontrol)
{
	int idx = mtk_spk_get_i2s_in_type();

	pr_debug("%s() = %d\n", __func__, idx);
	ucontrol->value.integer.value[0] = idx;
	return 0;
}

static int mt6768_mt6358_spk_amp_event(struct snd_soc_dapm_widget *w,
					struct snd_kcontrol *kcontrol, int event)
{
	struct snd_soc_dapm_context *dapm = w->dapm;
	struct snd_soc_card *card = dapm->card;

	dev_info(card->dev, "%s(), event %d\n", __func__, event);

	switch (event) {
	case SND_SOC_DAPM_POST_PMU:
		pr_info("tran_ext_amp_switch+++ ON\n");
		tran_ext_amp_sel(true, mtk_get_speech_status() & 1);
		msleep(40);
		break;
	case SND_SOC_DAPM_PRE_PMD:
		pr_info("tran_ext_amp_switch+++ OFF\n");
		if ((tran_extamp_gpio | tran_extamp_mode | tran_extamp_speech_mode) >= 0 &&
		    !tran_loopback)
			gpio_set_value(tran_extamp_gpio, 0);
		if (tran_dual_gpio >= 0) {
			gpio_set_value(tran_dual_gpio, 0);
			udelay(500);
		}
		break;
	default:
		break;
	}

	return 0;
}

static const struct snd_soc_dapm_widget mt6768_mt6358_widgets[] = {
	SND_SOC_DAPM_SPK(EXT_SPK_AMP_W_NAME, mt6768_mt6358_spk_amp_event),
};

/*
 * Front ends without a routed back end.
 *
 * Since Linux 6.17 dpcm_fe_dai_open() fails with -EINVAL while no back end DAI is connected to the front end through the
 * DAPM mixers ("ASoC: no backend DAIs enabled for ..., possibly missing ALSA mixer-based routing"). The MediaTek AudioALSA
 * HAL opens every PCM (tinyalsa pcm_params_get()) before it sets the routing mixers, so it aborts and audioserver
 * crash-loops.
 *
 * Instead of changing soc-pcm.c, every front end of the card is wired to one extra back end by a fixed DAPM route (no
 * control, so it is always connected). The back end DAI below accepts every format and has no ops, so it does nothing. A
 * front end therefore always has a back end when it is opened; when the HAL later sets the mixers, the real back ends
 * are attached next to it by the normal DPCM runtime update (soc_dpcm_runtime_update()).
 */
#define CH6N_BE_RATES	(SNDRV_PCM_RATE_8000_192000 | SNDRV_PCM_RATE_KNOT)
#define CH6N_BE_FORMATS	(SNDRV_PCM_FMTBIT_S8 | SNDRV_PCM_FMTBIT_S16_LE | SNDRV_PCM_FMTBIT_S24_LE | \
			 SNDRV_PCM_FMTBIT_S24_3LE | SNDRV_PCM_FMTBIT_S32_LE)

static struct snd_soc_dai_driver ch6n_fe_anchor_dai = {
	.name = "ch6n-fe-anchor",
	.playback = {
		.stream_name = "CH6N_BE_Sink",
		.channels_min = 1,
		.channels_max = 32,
		.rates = CH6N_BE_RATES,
		.formats = CH6N_BE_FORMATS,
	},
	.capture = {
		.stream_name = "CH6N_BE_Source",
		.channels_min = 1,
		.channels_max = 32,
		.rates = CH6N_BE_RATES,
		.formats = CH6N_BE_FORMATS,
	},
};

static const struct snd_soc_component_driver ch6n_fe_anchor_component = {
	.name = "ch6n-fe-anchor",
};

static const struct snd_soc_dapm_route mt6768_mt6358_routes[] = {
	/* every front end has the anchor back end, see above */
	{"CH6N_BE_Sink", NULL, "DL1"},
	{"CH6N_BE_Sink", NULL, "DL12"},
	{"CH6N_BE_Sink", NULL, "DL2"},
	{"CH6N_BE_Sink", NULL, "DL3"},
	{"CH6N_BE_Sink", NULL, "Hostless LPBK DL"},
	{"CH6N_BE_Sink", NULL, "Hostless FM DL"},
	{"CH6N_BE_Sink", NULL, "Hostless Speech DL"},
	{"CH6N_BE_Sink", NULL, "Hostless_Sph_Echo_Ref_DL"},
	{"CH6N_BE_Sink", NULL, "Hostless_Spk_Init_DL"},
	{"CH6N_BE_Sink", NULL, "Hostless_ADDA_DL_I2S_OUT DL"},
	{"UL1", NULL, "CH6N_BE_Source"},
	{"UL2", NULL, "CH6N_BE_Source"},
	{"UL3", NULL, "CH6N_BE_Source"},
	{"UL4", NULL, "CH6N_BE_Source"},
	{"UL7", NULL, "CH6N_BE_Source"},
	{"UL_MONO_1", NULL, "CH6N_BE_Source"},
	{"Hostless LPBK UL", NULL, "CH6N_BE_Source"},
	{"Hostless FM UL", NULL, "CH6N_BE_Source"},
	{"Hostless Speech UL", NULL, "CH6N_BE_Source"},
	{"Hostless_Sph_Echo_Ref_UL", NULL, "CH6N_BE_Source"},
	{"Hostless_Spk_Init_UL", NULL, "CH6N_BE_Source"},
	{EXT_SPK_AMP_W_NAME, NULL, "LINEOUT L"},
	{EXT_SPK_AMP_W_NAME, NULL, "LINEOUT L HSSPK"},
	{EXT_SPK_AMP_W_NAME, NULL, "Headphone L Ext Spk Amp"},
};

static const struct snd_kcontrol_new mt6768_mt6358_controls[] = {
	SOC_DAPM_PIN_SWITCH(EXT_SPK_AMP_W_NAME),
	SOC_ENUM_EXT("MTK_SPK_TYPE_GET", mt6768_spk_type_enum[0],
		     mt6768_spk_type_get, NULL),
	SOC_ENUM_EXT("MTK_SPK_I2S_OUT_TYPE_GET", mt6768_spk_type_enum[1],
		     mt6768_spk_i2s_out_type_get, NULL),
	SOC_ENUM_EXT("MTK_SPK_I2S_IN_TYPE_GET", mt6768_spk_type_enum[1],
		     mt6768_spk_i2s_in_type_get, NULL),
	SOC_SINGLE_BOOL_EXT("Tran_2N1_Speaker_Switch", 0, Tran_2N1_Speaker_Get, Tran_2N1_Speaker_Set),
	SOC_SINGLE_BOOL_EXT("Tran_MidTest_LoopBack_Switch", 0, Tran_MidTest_AudDrv_GPIO_Speaker_Get,
			    Tran_MidTest_AudDrv_GPIO_Speaker_Set),
	SOC_SINGLE_BOOL_EXT("Tran_LoopBack_Switch", 0, Tran_LoopBack_Get, Tran_LoopBack_Set),
	SOC_SINGLE_EXT("Tran_Amp_PA_Type", SND_SOC_NOPM, 0, 1, 0, Tran_Amp_PA_Type_Get,
		       Tran_Amp_PA_Type_Set),
};



#ifdef CONFIG_TARGET_PRODUCT_MERLINCOMMON
static int cs35l41_dailink_init(struct snd_soc_pcm_runtime *rtd)
{
	struct snd_soc_card *card = rtd->card;
	struct snd_soc_codec *spk_cdc = rtd->codec_dais[0]->codec;
	struct snd_soc_dapm_context *cs35l41_dapm = snd_soc_codec_get_dapm(spk_cdc);
	//dev_info(card->dev, "%s: found codec[%s]\n", __func__, dev_name(spk_cdc->dev));
	snd_soc_dapm_ignore_suspend(cs35l41_dapm, "AMP Playback");
	snd_soc_dapm_ignore_suspend(cs35l41_dapm, "AMP Capture");
	snd_soc_dapm_ignore_suspend(cs35l41_dapm, "DSP1");
	snd_soc_dapm_ignore_suspend(cs35l41_dapm, "Main AMP");
	snd_soc_dapm_ignore_suspend(cs35l41_dapm, "ASPRX1");
	snd_soc_dapm_ignore_suspend(cs35l41_dapm, "ASPRX2");
	snd_soc_dapm_ignore_suspend(cs35l41_dapm, "ASPTX1");
	snd_soc_dapm_ignore_suspend(cs35l41_dapm, "ASPTX2");
	snd_soc_dapm_ignore_suspend(cs35l41_dapm, "SPK");
	snd_soc_dapm_sync(cs35l41_dapm);
	dev_info(card->dev, "%s: dapm ignore suspend[%s]\n", __func__, dev_name(spk_cdc->dev));
	return 0;
}
#endif

/*
 * define mtk_spk_i2s_mck node in dts when need mclk,
 * BE i2s need assign snd_soc_ops = mt6768_mt6358_i2s_ops
 */
static int mt6768_mt6358_i2s_hw_params(struct snd_pcm_substream *substream,
				       struct snd_pcm_hw_params *params)
{
	struct snd_soc_pcm_runtime *rtd = substream->private_data;
	unsigned int rate = params_rate(params);
	unsigned int mclk_fs_ratio = 128;
	unsigned int mclk_fs = rate * mclk_fs_ratio;

	return snd_soc_dai_set_sysclk(snd_soc_rtd_to_cpu(rtd, 0),
				      0, mclk_fs, SND_SOC_CLOCK_OUT);
}

static const struct snd_soc_ops mt6768_mt6358_i2s_ops = {
	.hw_params = mt6768_mt6358_i2s_hw_params,
};

static int mt6768_mt6358_mtkaif_calibration(struct snd_soc_pcm_runtime *rtd)
{
	struct mtk_base_afe *afe = snd_soc_component_get_drvdata(snd_soc_rtdcom_lookup(rtd, AFE_PCM_NAME));
	struct mt6768_afe_private *afe_priv = afe->platform_priv;
	int phase = 0;
	unsigned int monitor = 0;
	int test_done_1, test_done_2 = 0;
	int cycle_1, cycle_2, prev_cycle_1, prev_cycle_2 = 0;
	int counter = 0;

	dev_info(afe->dev, "%s(), start\n", __func__);

	pm_runtime_get_sync(afe->dev);
	mt6768_afe_gpio_request(afe, true, MT6768_DAI_ADDA, 1);
	mt6768_afe_gpio_request(afe, true, MT6768_DAI_ADDA, 0);

	mt6358_mtkaif_calibration_enable(snd_soc_rtd_to_codec(rtd, 0)->component);

	/* set clock protocol 2 */
	regmap_update_bits(afe->regmap, AFE_AUD_PAD_TOP, 0xff, 0x38);
	regmap_update_bits(afe->regmap, AFE_AUD_PAD_TOP, 0xff, 0x39);

	/* set test type to synchronizer pulse */
	regmap_update_bits(afe_priv->topckgen, CKSYS_AUD_TOP_CFG,
			   0xffff, 0x4);

	afe_priv->mtkaif_calibration_num_phase = RG_AUD_PAD_TOP_PHASE_MODE_MASK;
	afe_priv->mtkaif_calibration_ok = true;
	afe_priv->mtkaif_chosen_phase[0] = -1;
	afe_priv->mtkaif_chosen_phase[1] = -1;

	for (phase = 0;
	     phase <= afe_priv->mtkaif_calibration_num_phase &&
	     afe_priv->mtkaif_calibration_ok;
	     phase++) {
		mt6358_set_mtkaif_calibration_phase(snd_soc_rtd_to_codec(rtd, 0)->component,
						    phase, phase);

		regmap_update_bits(afe_priv->topckgen, CKSYS_AUD_TOP_CFG,
				   0x1, 0x1);

		test_done_1 = 0;
		test_done_2 = 0;
		cycle_1 = -1;
		cycle_2 = -1;
		counter = 0;
		while (test_done_1 == 0 || test_done_2 == 0) {
			regmap_read(afe_priv->topckgen, CKSYS_AUD_TOP_MON,
				    &monitor);

			test_done_1 = (monitor >> 28) & 0x1;
			test_done_2 = (monitor >> 29) & 0x1;
			if (test_done_1 == 1)
				cycle_1 = monitor & 0xf;

			if (test_done_2 == 1)
				cycle_2 = (monitor >> 4) & 0xf;

			/* handle if never test done */
			if (++counter > 10000) {
				dev_err(afe->dev, "%s(), test fail, cycle_1 %d, cycle_2 %d, monitor 0x%x\n",
					__func__,
					cycle_1, cycle_2, monitor);
				afe_priv->mtkaif_calibration_ok = false;
				break;
			}
		}

		if (phase == 0) {
			prev_cycle_1 = cycle_1;
			prev_cycle_2 = cycle_2;
		}

		if (cycle_1 != prev_cycle_1 &&
		    afe_priv->mtkaif_chosen_phase[0] < 0) {
			afe_priv->mtkaif_chosen_phase[0] = phase - 1;
			afe_priv->mtkaif_phase_cycle[0] = prev_cycle_1;
		}

		if (cycle_2 != prev_cycle_2 &&
		    afe_priv->mtkaif_chosen_phase[1] < 0) {
			afe_priv->mtkaif_chosen_phase[1] = phase - 1;
			afe_priv->mtkaif_phase_cycle[1] = prev_cycle_2;
		}

		regmap_update_bits(afe_priv->topckgen, CKSYS_AUD_TOP_CFG,
				   0x1, 0x0);

		if (afe_priv->mtkaif_chosen_phase[0] >= 0 &&
		    afe_priv->mtkaif_chosen_phase[1] >= 0)
			break;
	}

	if (!afe_priv->mtkaif_calibration_ok)
		mt6358_set_mtkaif_calibration_phase(snd_soc_rtd_to_codec(rtd, 0)->component,
						    0, 0);
	else
		mt6358_set_mtkaif_calibration_phase(snd_soc_rtd_to_codec(rtd, 0)->component,
			afe_priv->mtkaif_chosen_phase[0],
			afe_priv->mtkaif_chosen_phase[1]);

	/* disable rx fifo */
	regmap_update_bits(afe->regmap, AFE_AUD_PAD_TOP, 0xff, 0x38);

	mt6358_mtkaif_calibration_disable(snd_soc_rtd_to_codec(rtd, 0)->component);

	mt6768_afe_gpio_request(afe, false, MT6768_DAI_ADDA, 1);
	mt6768_afe_gpio_request(afe, false, MT6768_DAI_ADDA, 0);
	pm_runtime_put(afe->dev);

	dev_info(afe->dev, "%s(), end, calibration ok %d\n",
		 __func__,
		 afe_priv->mtkaif_calibration_ok);

	return 0;
}

static int mt6768_mt6358_init(struct snd_soc_pcm_runtime *rtd)
{
	struct mt6358_codec_ops ops;
	struct mtk_base_afe *afe = snd_soc_component_get_drvdata(snd_soc_rtdcom_lookup(rtd, AFE_PCM_NAME));
	struct mt6768_afe_private *afe_priv = afe->platform_priv;
	struct snd_soc_dapm_context *dapm = &rtd->card->dapm;

	ops.enable_dc_compensation = mt6768_enable_dc_compensation;
	ops.set_lch_dc_compensation = mt6768_set_lch_dc_compensation;
	ops.set_rch_dc_compensation = mt6768_set_rch_dc_compensation;
	ops.adda_dl_gain_control = mt6768_adda_dl_gain_control;
	mt6358_set_codec_ops(snd_soc_rtd_to_codec(rtd, 0)->component, &ops);

	/* set mtkaif protocol */
	mt6358_set_mtkaif_protocol(snd_soc_rtd_to_codec(rtd, 0)->component,
				   MT6358_MTKAIF_PROTOCOL_1);
	afe_priv->mtkaif_protocol = MT6358_MTKAIF_PROTOCOL_1;

	/* mtkaif calibration */
	if (afe_priv->mtkaif_protocol == MTKAIF_PROTOCOL_2_CLK_P2)
		mt6768_mt6358_mtkaif_calibration(rtd);

	/* disable ext amp connection */
	snd_soc_dapm_disable_pin(dapm, EXT_SPK_AMP_W_NAME);
/*K19A code for HQ-123483 by zhangpeng at 2021.3.22 start*/
/*K19A code for HQ-123483 by zhangpeng at 2021.3.22 end*/
	return 0;
}

static int mt6768_i2s_hw_params_fixup(struct snd_soc_pcm_runtime *rtd,
				      struct snd_pcm_hw_params *params)
{
	dev_info(rtd->dev, "%s(), fix format to 32bit\n", __func__);

	/* fix BE i2s format to 32bit, clean param mask first */
	snd_mask_reset_range(hw_param_mask(params, SNDRV_PCM_HW_PARAM_FORMAT),
			     0, SNDRV_PCM_FORMAT_LAST);

	params_set_format(params, SNDRV_PCM_FORMAT_S32_LE);
	return 0;
}

#ifdef CONFIG_MTK_VOW_SUPPORT
static const struct snd_pcm_hardware mt6768_mt6358_vow_hardware = {
	.info = (SNDRV_PCM_INFO_MMAP | SNDRV_PCM_INFO_INTERLEAVED |
		 SNDRV_PCM_INFO_MMAP_VALID),
	.period_bytes_min = 256,
	.period_bytes_max = 2 * 1024,
	.periods_min = 2,
	.periods_max = 4,
	.buffer_bytes_max = 2 * 2 * 1024,
};

static int mt6768_mt6358_vow_startup(struct snd_pcm_substream *substream)
{
	struct snd_soc_pcm_runtime *rtd = substream->private_data;
	struct mtk_base_afe *afe = snd_soc_component_get_drvdata(snd_soc_rtdcom_lookup(rtd, AFE_PCM_NAME));
	struct snd_soc_component *component = NULL;
	struct snd_soc_rtdcom_list *rtdcom = NULL;

	dev_info(afe->dev, "%s(), start\n", __func__);
	snd_soc_set_runtime_hwparams(substream, &mt6768_mt6358_vow_hardware);

	mt6768_afe_gpio_request(afe, true, MT6768_DAI_VOW, 0);

	/* ASoC will call pm_runtime_get, but vow don't need */
	for_each_rtdcom(rtd, rtdcom) {
		component = rtdcom->component;
		pm_runtime_put_autosuspend(component->dev);
	}
	return 0;
}

static void mt6768_mt6358_vow_shutdown(struct snd_pcm_substream *substream)
{
	struct snd_soc_pcm_runtime *rtd = substream->private_data;
	struct mtk_base_afe *afe = snd_soc_component_get_drvdata(snd_soc_rtdcom_lookup(rtd, AFE_PCM_NAME));
	struct snd_soc_component *component = NULL;
	struct snd_soc_rtdcom_list *rtdcom = NULL;

	dev_info(afe->dev, "%s(), end\n", __func__);
	mt6768_afe_gpio_request(afe, false, MT6768_DAI_VOW, 0);

	/* restore to fool ASoC */
	for_each_rtdcom(rtd, rtdcom) {
		component = rtdcom->component;
		pm_runtime_get_sync(component->dev);
	}
}

static const struct snd_soc_ops mt6768_mt6358_vow_ops = {
	.startup = mt6768_mt6358_vow_startup,
	.shutdown = mt6768_mt6358_vow_shutdown,
};
#endif  // #ifdef CONFIG_MTK_VOW_SUPPORT

static struct snd_soc_dai_link mt6768_mt6358_dai_links[] = {
	/* Front End DAI links */
	{
		.cpus = (struct snd_soc_dai_link_component[]){ { .dai_name = "DL1" } },
		.num_cpus = 1,
		.codecs = (struct snd_soc_dai_link_component[]){ { .name = "snd-soc-dummy", .dai_name = "snd-soc-dummy-dai" } },
		.num_codecs = 1,
		.platforms = (struct snd_soc_dai_link_component[]){ {  } },
		.num_platforms = 1,
		.playback_only = 1,
		.name = "Playback_1",
		.stream_name = "Playback_1",
		.trigger = {SND_SOC_DPCM_TRIGGER_PRE,
			    SND_SOC_DPCM_TRIGGER_PRE},
		.dynamic = 1,
	},
	{
		.cpus = (struct snd_soc_dai_link_component[]){ { .dai_name = "DL12" } },
		.num_cpus = 1,
		.codecs = (struct snd_soc_dai_link_component[]){ { .name = "snd-soc-dummy", .dai_name = "snd-soc-dummy-dai" } },
		.num_codecs = 1,
		.platforms = (struct snd_soc_dai_link_component[]){ {  } },
		.num_platforms = 1,
		.playback_only = 1,
		.name = "Playback_12",
		.stream_name = "Playback_12",
		.trigger = {SND_SOC_DPCM_TRIGGER_PRE,
			    SND_SOC_DPCM_TRIGGER_PRE},
		.dynamic = 1,
	},
	{
		.cpus = (struct snd_soc_dai_link_component[]){ { .dai_name = "DL2" } },
		.num_cpus = 1,
		.codecs = (struct snd_soc_dai_link_component[]){ { .name = "snd-soc-dummy", .dai_name = "snd-soc-dummy-dai" } },
		.num_codecs = 1,
		.platforms = (struct snd_soc_dai_link_component[]){ {  } },
		.num_platforms = 1,
		.playback_only = 1,
		.name = "Playback_2",
		.stream_name = "Playback_2",
		.trigger = {SND_SOC_DPCM_TRIGGER_PRE,
			    SND_SOC_DPCM_TRIGGER_PRE},
		.dynamic = 1,
	},
	{
		.cpus = (struct snd_soc_dai_link_component[]){ { .dai_name = "DL3" } },
		.num_cpus = 1,
		.codecs = (struct snd_soc_dai_link_component[]){ { .name = "snd-soc-dummy", .dai_name = "snd-soc-dummy-dai" } },
		.num_codecs = 1,
		.platforms = (struct snd_soc_dai_link_component[]){ {  } },
		.num_platforms = 1,
		.playback_only = 1,
		.name = "Playback_5",
		.stream_name = "Playback_5",
		.trigger = {SND_SOC_DPCM_TRIGGER_PRE,
			    SND_SOC_DPCM_TRIGGER_PRE},
		.dynamic = 1,
	},
	{
		.cpus = (struct snd_soc_dai_link_component[]){ { .dai_name = "UL1" } },
		.num_cpus = 1,
		.codecs = (struct snd_soc_dai_link_component[]){ { .name = "snd-soc-dummy", .dai_name = "snd-soc-dummy-dai" } },
		.num_codecs = 1,
		.platforms = (struct snd_soc_dai_link_component[]){ {  } },
		.num_platforms = 1,
		.capture_only = 1,
		.name = "Capture_1",
		.stream_name = "Capture_1",
		.trigger = {SND_SOC_DPCM_TRIGGER_PRE,
			    SND_SOC_DPCM_TRIGGER_PRE},
		.dynamic = 1,
	},
	{
		.cpus = (struct snd_soc_dai_link_component[]){ { .dai_name = "UL2" } },
		.num_cpus = 1,
		.codecs = (struct snd_soc_dai_link_component[]){ { .name = "snd-soc-dummy", .dai_name = "snd-soc-dummy-dai" } },
		.num_codecs = 1,
		.platforms = (struct snd_soc_dai_link_component[]){ {  } },
		.num_platforms = 1,
		.capture_only = 1,
		.name = "Capture_2",
		.stream_name = "Capture_2",
		.trigger = {SND_SOC_DPCM_TRIGGER_PRE,
			    SND_SOC_DPCM_TRIGGER_PRE},
		.dynamic = 1,
	},
	{
		.cpus = (struct snd_soc_dai_link_component[]){ { .dai_name = "UL3" } },
		.num_cpus = 1,
		.codecs = (struct snd_soc_dai_link_component[]){ { .name = "snd-soc-dummy", .dai_name = "snd-soc-dummy-dai" } },
		.num_codecs = 1,
		.platforms = (struct snd_soc_dai_link_component[]){ {  } },
		.num_platforms = 1,
		.capture_only = 1,
		.name = "Capture_3",
		.stream_name = "Capture_3",
		.trigger = {SND_SOC_DPCM_TRIGGER_PRE,
			    SND_SOC_DPCM_TRIGGER_PRE},
		.dynamic = 1,
	},
	{
		.cpus = (struct snd_soc_dai_link_component[]){ { .dai_name = "UL4" } },
		.num_cpus = 1,
		.codecs = (struct snd_soc_dai_link_component[]){ { .name = "snd-soc-dummy", .dai_name = "snd-soc-dummy-dai" } },
		.num_codecs = 1,
		.platforms = (struct snd_soc_dai_link_component[]){ {  } },
		.num_platforms = 1,
		.capture_only = 1,
		.name = "Capture_4",
		.stream_name = "Capture_4",
		.trigger = {SND_SOC_DPCM_TRIGGER_PRE,
			    SND_SOC_DPCM_TRIGGER_PRE},
		.dynamic = 1,
	},
	{
		.cpus = (struct snd_soc_dai_link_component[]){ { .dai_name = "UL7" } },
		.num_cpus = 1,
		.codecs = (struct snd_soc_dai_link_component[]){ { .name = "snd-soc-dummy", .dai_name = "snd-soc-dummy-dai" } },
		.num_codecs = 1,
		.platforms = (struct snd_soc_dai_link_component[]){ {  } },
		.num_platforms = 1,
		.capture_only = 1,
		.name = "Capture_7",
		.stream_name = "Capture_7",
		.trigger = {SND_SOC_DPCM_TRIGGER_PRE,
			    SND_SOC_DPCM_TRIGGER_PRE},
		.dynamic = 1,
	},
	{
		.cpus = (struct snd_soc_dai_link_component[]){ { .dai_name = "UL_MONO_1" } },
		.num_cpus = 1,
		.codecs = (struct snd_soc_dai_link_component[]){ { .name = "snd-soc-dummy", .dai_name = "snd-soc-dummy-dai" } },
		.num_codecs = 1,
		.platforms = (struct snd_soc_dai_link_component[]){ {  } },
		.num_platforms = 1,
		.capture_only = 1,
		.name = "Capture_Mono_1",
		.stream_name = "Capture_Mono_1",
		.trigger = {SND_SOC_DPCM_TRIGGER_PRE,
			    SND_SOC_DPCM_TRIGGER_PRE},
		.dynamic = 1,
	},
	{
		.cpus = (struct snd_soc_dai_link_component[]){ { .dai_name = "Hostless LPBK DAI" } },
		.num_cpus = 1,
		.codecs = (struct snd_soc_dai_link_component[]){ { .name = "snd-soc-dummy", .dai_name = "snd-soc-dummy-dai" } },
		.num_codecs = 1,
		.platforms = (struct snd_soc_dai_link_component[]){ {  } },
		.num_platforms = 1,
		.name = "Hostless_LPBK",
		.stream_name = "Hostless_LPBK",
		.trigger = {SND_SOC_DPCM_TRIGGER_PRE,
			    SND_SOC_DPCM_TRIGGER_PRE},
		.dynamic = 1,
		.ignore_suspend = 1,
	},
	{
		.cpus = (struct snd_soc_dai_link_component[]){ { .dai_name = "Hostless FM DAI" } },
		.num_cpus = 1,
		.codecs = (struct snd_soc_dai_link_component[]){ { .name = "snd-soc-dummy", .dai_name = "snd-soc-dummy-dai" } },
		.num_codecs = 1,
		.platforms = (struct snd_soc_dai_link_component[]){ {  } },
		.num_platforms = 1,
		.name = "Hostless_FM",
		.stream_name = "Hostless_FM",
		.trigger = {SND_SOC_DPCM_TRIGGER_PRE,
			    SND_SOC_DPCM_TRIGGER_PRE},
		.dynamic = 1,
		.ignore_suspend = 1,
	},
	{
		.cpus = (struct snd_soc_dai_link_component[]){ { .dai_name = "Hostless Speech DAI" } },
		.num_cpus = 1,
		.codecs = (struct snd_soc_dai_link_component[]){ { .name = "snd-soc-dummy", .dai_name = "snd-soc-dummy-dai" } },
		.num_codecs = 1,
		.platforms = (struct snd_soc_dai_link_component[]){ {  } },
		.num_platforms = 1,
		.name = "Hostless_Speech",
		.stream_name = "Hostless_Speech",
		.trigger = {SND_SOC_DPCM_TRIGGER_PRE,
			    SND_SOC_DPCM_TRIGGER_PRE},
		.dynamic = 1,
		.ignore_suspend = 1,
	},
	{
		.cpus = (struct snd_soc_dai_link_component[]){ { .dai_name = "Hostless_Sph_Echo_Ref_DAI" } },
		.num_cpus = 1,
		.codecs = (struct snd_soc_dai_link_component[]){ { .name = "snd-soc-dummy", .dai_name = "snd-soc-dummy-dai" } },
		.num_codecs = 1,
		.platforms = (struct snd_soc_dai_link_component[]){ {  } },
		.num_platforms = 1,
		.name = "Hostless_Sph_Echo_Ref",
		.stream_name = "Hostless_Sph_Echo_Ref",
		.trigger = {SND_SOC_DPCM_TRIGGER_PRE,
			    SND_SOC_DPCM_TRIGGER_PRE},
		.dynamic = 1,
		.ignore_suspend = 1,
	},
	{
		.cpus = (struct snd_soc_dai_link_component[]){ { .dai_name = "Hostless_Spk_Init_DAI" } },
		.num_cpus = 1,
		.codecs = (struct snd_soc_dai_link_component[]){ { .name = "snd-soc-dummy", .dai_name = "snd-soc-dummy-dai" } },
		.num_codecs = 1,
		.platforms = (struct snd_soc_dai_link_component[]){ {  } },
		.num_platforms = 1,
		.name = "Hostless_Spk_Init",
		.stream_name = "Hostless_Spk_Init",
		.trigger = {SND_SOC_DPCM_TRIGGER_PRE,
			    SND_SOC_DPCM_TRIGGER_PRE},
		.dynamic = 1,
		.ignore_suspend = 1,
	},
	{
		.cpus = (struct snd_soc_dai_link_component[]){ { .dai_name = "Hostless_ADDA_DL_I2S_OUT DAI" } },
		.num_cpus = 1,
		.codecs = (struct snd_soc_dai_link_component[]){ { .name = "snd-soc-dummy", .dai_name = "snd-soc-dummy-dai" } },
		.num_codecs = 1,
		.platforms = (struct snd_soc_dai_link_component[]){ {  } },
		.num_platforms = 1,
		.playback_only = 1,
		.name = "Hostless_ADDA_DL_I2S_OUT",
		.stream_name = "Hostless_ADDA_DL_I2S_OUT",
		.trigger = {SND_SOC_DPCM_TRIGGER_PRE,
			    SND_SOC_DPCM_TRIGGER_PRE},
		.dynamic = 1,
		.ignore_suspend = 1,
	},
	/* Back End DAI links */
	{
		.cpus = (struct snd_soc_dai_link_component[]){ { .dai_name = "ch6n-fe-anchor" } },
		.num_cpus = 1,
		.codecs = (struct snd_soc_dai_link_component[]){ { .name = "snd-soc-dummy", .dai_name = "snd-soc-dummy-dai" } },
		.num_codecs = 1,
		.platforms = (struct snd_soc_dai_link_component[]){ {  } },
		.num_platforms = 1,
		.name = "CH6N FE anchor",
		.no_pcm = 1,
		.ignore_suspend = 1,
	},
	{
		.cpus = (struct snd_soc_dai_link_component[]){ { .dai_name = "ADDA" } },
		.num_cpus = 1,
		.codecs = (struct snd_soc_dai_link_component[]){ { .dai_name = "mt6358-snd-codec-aif1" } },
		.num_codecs = 1,
		.platforms = (struct snd_soc_dai_link_component[]){ {  } },
		.num_platforms = 1,
		.name = "Primary Codec",
		.no_pcm = 1,
		.ignore_suspend = 1,
		.init = mt6768_mt6358_init,
	},
#ifdef CONFIG_TARGET_PRODUCT_MERLINCOMMON
	{
		.cpus = (struct snd_soc_dai_link_component[]){ { .dai_name = "I2S3" } },
		.num_cpus = 1,
		.codecs = (struct snd_soc_dai_link_component[]){ { .name = "spi3.0", .dai_name = "cs35l41-pcm" } },
		.num_codecs = 1,
		.platforms = (struct snd_soc_dai_link_component[]){ {  } },
		.num_platforms = 1,
		.playback_only = 1,
		.name = "I2S3",
		.dai_fmt = SND_SOC_DAIFMT_I2S |
			SND_SOC_DAIFMT_CBS_CFS |
			SND_SOC_DAIFMT_NB_NF,
		.no_pcm = 1,
		.ignore_suspend = 1,
		.be_hw_params_fixup = mt6768_i2s_hw_params_fixup,
		.init = &cs35l41_dailink_init,
	},
	{
		.cpus = (struct snd_soc_dai_link_component[]){ { .dai_name = "I2S0" } },
		.num_cpus = 1,
		.codecs = (struct snd_soc_dai_link_component[]){ { .name = "spi3.0", .dai_name = "cs35l41-pcm" } },
		.num_codecs = 1,
		.platforms = (struct snd_soc_dai_link_component[]){ {  } },
		.num_platforms = 1,
		.capture_only = 1,
		.name = "I2S0",
		.dai_fmt = SND_SOC_DAIFMT_I2S |
			SND_SOC_DAIFMT_CBS_CFS |
			SND_SOC_DAIFMT_NB_NF,
		.no_pcm = 1,
		.ignore_suspend = 1,
		.be_hw_params_fixup = mt6768_i2s_hw_params_fixup,
	},
#else
	{
		.cpus = (struct snd_soc_dai_link_component[]){ { .dai_name = "I2S3" } },
		.num_cpus = 1,
		.codecs = (struct snd_soc_dai_link_component[]){ { .name = "snd-soc-dummy", .dai_name = "snd-soc-dummy-dai" } },
		.num_codecs = 1,
		.platforms = (struct snd_soc_dai_link_component[]){ {  } },
		.num_platforms = 1,
		.playback_only = 1,
		.name = "I2S3",
		.no_pcm = 1,
		.ignore_suspend = 1,
		.be_hw_params_fixup = mt6768_i2s_hw_params_fixup,
	},
	{
		.cpus = (struct snd_soc_dai_link_component[]){ { .dai_name = "I2S0" } },
		.num_cpus = 1,
		.codecs = (struct snd_soc_dai_link_component[]){ { .name = "snd-soc-dummy", .dai_name = "snd-soc-dummy-dai" } },
		.num_codecs = 1,
		.platforms = (struct snd_soc_dai_link_component[]){ {  } },
		.num_platforms = 1,
		.capture_only = 1,
		.name = "I2S0",
		.no_pcm = 1,
		.ignore_suspend = 1,
		.be_hw_params_fixup = mt6768_i2s_hw_params_fixup,
	},
#endif
	{
		.cpus = (struct snd_soc_dai_link_component[]){ { .dai_name = "I2S1" } },
		.num_cpus = 1,
		.codecs = (struct snd_soc_dai_link_component[]){ { .name = "snd-soc-dummy", .dai_name = "snd-soc-dummy-dai" } },
		.num_codecs = 1,
		.platforms = (struct snd_soc_dai_link_component[]){ {  } },
		.num_platforms = 1,
		.playback_only = 1,
		.name = "I2S1",
		.no_pcm = 1,
		.ignore_suspend = 1,
		.be_hw_params_fixup = mt6768_i2s_hw_params_fixup,
	},
	{
		.cpus = (struct snd_soc_dai_link_component[]){ { .dai_name = "I2S2" } },
		.num_cpus = 1,
		.codecs = (struct snd_soc_dai_link_component[]){ { .name = "snd-soc-dummy", .dai_name = "snd-soc-dummy-dai" } },
		.num_codecs = 1,
		.platforms = (struct snd_soc_dai_link_component[]){ {  } },
		.num_platforms = 1,
		.capture_only = 1,
		.name = "I2S2",
		.no_pcm = 1,
		.ignore_suspend = 1,
		.be_hw_params_fixup = mt6768_i2s_hw_params_fixup,
	},
	{
		.cpus = (struct snd_soc_dai_link_component[]){ { .dai_name = "HW Gain 1" } },
		.num_cpus = 1,
		.codecs = (struct snd_soc_dai_link_component[]){ { .name = "snd-soc-dummy", .dai_name = "snd-soc-dummy-dai" } },
		.num_codecs = 1,
		.platforms = (struct snd_soc_dai_link_component[]){ {  } },
		.num_platforms = 1,
		.name = "HW Gain 1",
		.no_pcm = 1,
		.ignore_suspend = 1,
	},
	{
		.cpus = (struct snd_soc_dai_link_component[]){ { .dai_name = "HW Gain 2" } },
		.num_cpus = 1,
		.codecs = (struct snd_soc_dai_link_component[]){ { .name = "snd-soc-dummy", .dai_name = "snd-soc-dummy-dai" } },
		.num_codecs = 1,
		.platforms = (struct snd_soc_dai_link_component[]){ {  } },
		.num_platforms = 1,
		.name = "HW Gain 2",
		.no_pcm = 1,
		.ignore_suspend = 1,
	},
	{
		.cpus = (struct snd_soc_dai_link_component[]){ { .dai_name = "CONNSYS_I2S" } },
		.num_cpus = 1,
		.codecs = (struct snd_soc_dai_link_component[]){ { .name = "snd-soc-dummy", .dai_name = "snd-soc-dummy-dai" } },
		.num_codecs = 1,
		.platforms = (struct snd_soc_dai_link_component[]){ {  } },
		.num_platforms = 1,
		.capture_only = 1,
		.name = "CONNSYS_I2S",
		.no_pcm = 1,
		.ignore_suspend = 1,
	},
	{
		.cpus = (struct snd_soc_dai_link_component[]){ { .dai_name = "PCM 2" } },
		.num_cpus = 1,
		.codecs = (struct snd_soc_dai_link_component[]){ { .name = "snd-soc-dummy", .dai_name = "snd-soc-dummy-dai" } },
		.num_codecs = 1,
		.platforms = (struct snd_soc_dai_link_component[]){ {  } },
		.num_platforms = 1,
		.name = "PCM 2",
		.no_pcm = 1,
		.ignore_suspend = 1,
	},
	/* dummy BE for ul memif to record from dl memif */
	{
		.cpus = (struct snd_soc_dai_link_component[]){ { .dai_name = "Hostless_UL1 DAI" } },
		.num_cpus = 1,
		.codecs = (struct snd_soc_dai_link_component[]){ { .name = "snd-soc-dummy", .dai_name = "snd-soc-dummy-dai" } },
		.num_codecs = 1,
		.platforms = (struct snd_soc_dai_link_component[]){ {  } },
		.num_platforms = 1,
		.capture_only = 1,
		.name = "Hostless_UL1",
		.no_pcm = 1,
		.ignore_suspend = 1,
	},
	{
		.cpus = (struct snd_soc_dai_link_component[]){ { .dai_name = "Hostless_UL2 DAI" } },
		.num_cpus = 1,
		.codecs = (struct snd_soc_dai_link_component[]){ { .name = "snd-soc-dummy", .dai_name = "snd-soc-dummy-dai" } },
		.num_codecs = 1,
		.platforms = (struct snd_soc_dai_link_component[]){ {  } },
		.num_platforms = 1,
		.capture_only = 1,
		.name = "Hostless_UL2",
		.no_pcm = 1,
		.ignore_suspend = 1,
	},
	{
		.cpus = (struct snd_soc_dai_link_component[]){ { .dai_name = "Hostless_UL3 DAI" } },
		.num_cpus = 1,
		.codecs = (struct snd_soc_dai_link_component[]){ { .name = "snd-soc-dummy", .dai_name = "snd-soc-dummy-dai" } },
		.num_codecs = 1,
		.platforms = (struct snd_soc_dai_link_component[]){ {  } },
		.num_platforms = 1,
		.capture_only = 1,
		.name = "Hostless_UL3",
		.no_pcm = 1,
		.ignore_suspend = 1,
	},
	{
		.cpus = (struct snd_soc_dai_link_component[]){ { .dai_name = "Hostless_UL4 DAI" } },
		.num_cpus = 1,
		.codecs = (struct snd_soc_dai_link_component[]){ { .name = "snd-soc-dummy", .dai_name = "snd-soc-dummy-dai" } },
		.num_codecs = 1,
		.platforms = (struct snd_soc_dai_link_component[]){ {  } },
		.num_platforms = 1,
		.capture_only = 1,
		.name = "Hostless_UL4",
		.no_pcm = 1,
		.ignore_suspend = 1,
	},
	{
		.cpus = (struct snd_soc_dai_link_component[]){ { .dai_name = "Hostless_DSP_DL DAI" } },
		.num_cpus = 1,
		.codecs = (struct snd_soc_dai_link_component[]){ { .name = "snd-soc-dummy", .dai_name = "snd-soc-dummy-dai" } },
		.num_codecs = 1,
		.platforms = (struct snd_soc_dai_link_component[]){ {  } },
		.num_platforms = 1,
		.playback_only = 1,
		.name = "Hostless_DSP_DL",
		.no_pcm = 1,
		.ignore_suspend = 1,
	},
	/* BTCVSD */
#ifdef CONFIG_SND_SOC_MTK_BTCVSD
	{
		.cpus = (struct snd_soc_dai_link_component[]){ { .dai_name = "snd-soc-dummy-dai" } },
		.num_cpus = 1,
		.codecs = (struct snd_soc_dai_link_component[]){ { .name = "snd-soc-dummy", .dai_name = "snd-soc-dummy-dai" } },
		.num_codecs = 1,
		.platforms = (struct snd_soc_dai_link_component[]){ { .name = "18050000.mtk-btcvsd-snd" } },
		.num_platforms = 1,
		.name = "BTCVSD",
		.stream_name = "BTCVSD",
	},
#endif
#if defined(CONFIG_SND_SOC_MTK_AUDIO_DSP)
#if defined(CONFIG_MTK_AUDIO_TUNNELING_SUPPORT)
	{
		.cpus = (struct snd_soc_dai_link_component[]){ { .dai_name = "audio_task_offload_dai" } },
		.num_cpus = 1,
		.codecs = (struct snd_soc_dai_link_component[]){ { .name = "snd-soc-dummy", .dai_name = "snd-soc-dummy-dai" } },
		.num_codecs = 1,
		.platforms = (struct snd_soc_dai_link_component[]){ { .name = "mt_soc_offload_common" } },
		.num_platforms = 1,
		.name = "Offload_Playback",
		.stream_name = "Offload_Playback",
	},
#endif
	{
		.cpus = (struct snd_soc_dai_link_component[]){ { .dai_name = "audio_task_voip_dai" } },
		.num_cpus = 1,
		.codecs = (struct snd_soc_dai_link_component[]){ { .name = "snd-soc-dummy", .dai_name = "snd-soc-dummy-dai" } },
		.num_codecs = 1,
		.platforms = (struct snd_soc_dai_link_component[]){ { .name = "snd_audio_dsp" } },
		.num_platforms = 1,
		.name = "DSP_Playback_Voip",
		.stream_name = "DSP_Playback_Voip",
	},
	{
		.cpus = (struct snd_soc_dai_link_component[]){ { .dai_name = "audio_task_primary_dai" } },
		.num_cpus = 1,
		.codecs = (struct snd_soc_dai_link_component[]){ { .name = "snd-soc-dummy", .dai_name = "snd-soc-dummy-dai" } },
		.num_codecs = 1,
		.platforms = (struct snd_soc_dai_link_component[]){ { .name = "snd_audio_dsp" } },
		.num_platforms = 1,
		.name = "DSP_Playback_Primary",
		.stream_name = "DSP_Playback_Primary",
	},
	{
		.cpus = (struct snd_soc_dai_link_component[]){ { .dai_name = "audio_task_deepbuf_dai" } },
		.num_cpus = 1,
		.codecs = (struct snd_soc_dai_link_component[]){ { .name = "snd-soc-dummy", .dai_name = "snd-soc-dummy-dai" } },
		.num_codecs = 1,
		.platforms = (struct snd_soc_dai_link_component[]){ { .name = "snd_audio_dsp" } },
		.num_platforms = 1,
		.name = "DSP_Playback_DeepBuf",
		.stream_name = "DSP_Playback_DeepBuf",
	},
	{
		.cpus = (struct snd_soc_dai_link_component[]){ { .dai_name = "audio_task_Playback_dai" } },
		.num_cpus = 1,
		.codecs = (struct snd_soc_dai_link_component[]){ { .name = "snd-soc-dummy", .dai_name = "snd-soc-dummy-dai" } },
		.num_codecs = 1,
		.platforms = (struct snd_soc_dai_link_component[]){ { .name = "snd_audio_dsp" } },
		.num_platforms = 1,
		.name = "DSP_Playback_Playback",
		.stream_name = "DSP_Playback_Playback",
	},
	{
		.cpus = (struct snd_soc_dai_link_component[]){ { .dai_name = "audio_task_capture_ul1_dai" } },
		.num_cpus = 1,
		.codecs = (struct snd_soc_dai_link_component[]){ { .name = "snd-soc-dummy", .dai_name = "snd-soc-dummy-dai" } },
		.num_codecs = 1,
		.platforms = (struct snd_soc_dai_link_component[]){ { .name = "snd_audio_dsp" } },
		.num_platforms = 1,
		.name = "DSP_Capture_Ul1",
		.stream_name = "DSP_Capture_Ul1",
	},
#endif
#ifdef CONFIG_MTK_VOW_SUPPORT
	{
		.cpus = (struct snd_soc_dai_link_component[]){ { .dai_name = "snd-soc-dummy-dai" } },
		.num_cpus = 1,
		.codecs = (struct snd_soc_dai_link_component[]){ { .dai_name = "mt6358-snd-codec-vow" } },
		.num_codecs = 1,
		.platforms = (struct snd_soc_dai_link_component[]){ {  } },
		.num_platforms = 1,
		.name = "VOW_Capture",
		.stream_name = "VOW_Capture",
		.ignore_suspend = 1,
		.ops = &mt6768_mt6358_vow_ops,
	},
#endif  // #ifdef CONFIG_MTK_VOW_SUPPORT
#if defined(CONFIG_SND_SOC_MTK_SCP_SMARTPA)
	{
		.cpus = (struct snd_soc_dai_link_component[]){ { .dai_name = "snd-soc-dummy-dai" } },
		.num_cpus = 1,
		.codecs = (struct snd_soc_dai_link_component[]){ { .name = "snd-soc-dummy", .dai_name = "snd-soc-dummy-dai" } },
		.num_codecs = 1,
		.platforms = (struct snd_soc_dai_link_component[]){ { .name = "snd_scp_spk" } },
		.num_platforms = 1,
		.name = "SCP_SPK_Playback",
		.stream_name = "SCP_SPK_Playback",
	},
#endif
};

static struct snd_soc_card mt6768_mt6358_soc_card = {
	.name = "mt6768-mt6358",
	.owner = THIS_MODULE,
	.dai_link = mt6768_mt6358_dai_links,
	.num_links = ARRAY_SIZE(mt6768_mt6358_dai_links),

	.controls = mt6768_mt6358_controls,
	.num_controls = ARRAY_SIZE(mt6768_mt6358_controls),
	.dapm_widgets = mt6768_mt6358_widgets,
	.num_dapm_widgets = ARRAY_SIZE(mt6768_mt6358_widgets),
	.dapm_routes = mt6768_mt6358_routes,
	.num_dapm_routes = ARRAY_SIZE(mt6768_mt6358_routes),
};

static int mt6768_mt6358_dev_probe(struct platform_device *pdev)
{
	struct snd_soc_card *card = &mt6768_mt6358_soc_card;
	struct device_node *platform_node, *codec_node;
	int ret;
	int i;

	ret = mtk_spk_update_dai_link(card, pdev, &mt6768_mt6358_i2s_ops);
	if (ret) {
		dev_err(&pdev->dev, "%s(), mtk_spk_update_dai_link error\n",
			__func__);
		return -EINVAL;
	}

	platform_node = of_parse_phandle(pdev->dev.of_node,
					 "mediatek,platform", 0);
	if (!platform_node) {
		dev_err(&pdev->dev, "Property 'platform' missing or invalid\n");
		return -EINVAL;
	}
	for (i = 0; i < card->num_links; i++) {
		if (mt6768_mt6358_dai_links[i].platforms->name)
			continue;
		mt6768_mt6358_dai_links[i].platforms->of_node = platform_node;
	}

	codec_node = of_parse_phandle(pdev->dev.of_node,
				      "mediatek,audio-codec", 0);
	if (!codec_node) {
		dev_err(&pdev->dev,
			"Property 'audio-codec' missing or invalid\n");
		return -EINVAL;
	}
	for (i = 0; i < card->num_links; i++) {
		if (mt6768_mt6358_dai_links[i].codecs->name)
			continue;
		mt6768_mt6358_dai_links[i].codecs->of_node = codec_node;
	}

	card->dev = &pdev->dev;
	tran_parse_dts_node();

	ret = devm_snd_soc_register_component(&pdev->dev, &ch6n_fe_anchor_component,
					      &ch6n_fe_anchor_dai, 1);
	if (ret) {
		dev_err(&pdev->dev, "%s register fe anchor fail %d\n", __func__, ret);
		return ret;
	}

	ret = devm_snd_soc_register_card(&pdev->dev, card);
	if (ret)
		dev_err(&pdev->dev, "%s snd_soc_register_card fail %d\n",
			__func__, ret);
	return ret;
}

#ifdef CONFIG_OF
static const struct of_device_id mt6768_mt6358_dt_match[] = {
	{.compatible = "mediatek,mt6768-mt6358-sound",},
	{}
};
#endif

static const struct dev_pm_ops mt6768_mt6358_pm_ops = {
	.poweroff = snd_soc_poweroff,
	.restore = snd_soc_resume,
};

static struct platform_driver mt6768_mt6358_driver = {
	.driver = {
		.name = "mt6768-mt6358",
#ifdef CONFIG_OF
		.of_match_table = mt6768_mt6358_dt_match,
#endif
		.pm = &mt6768_mt6358_pm_ops,
	},
	.probe = mt6768_mt6358_dev_probe,
};
static int __init mt6768_mt6358_driver_ch6n_init(void) { return platform_driver_register(&mt6768_mt6358_driver); }
static void __exit mt6768_mt6358_driver_ch6n_exit(void) { platform_driver_unregister(&mt6768_mt6358_driver); }
int __init ch6n_init_mt6768_mt6358(void) { return mt6768_mt6358_driver_ch6n_init(); }
void __exit ch6n_exit_mt6768_mt6358(void) { mt6768_mt6358_driver_ch6n_exit(); }
/* Module information */



MODULE_ALIAS("mt6768 mt6358 soc card");
