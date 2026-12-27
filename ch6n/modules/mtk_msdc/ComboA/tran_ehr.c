// SPDX-License-Identifier: GPL-2.0
/*
 * Transsion eMMC health report (EHR), reverse engineered from the stock CH6n 4.14 kernel:
 * tran_get_ehr() @ffffff80084274f8 dispatches on the eMMC manufacturer id to one of
 *   hynix_ehr_api   @ffffff8008427ddc  (manfid 0x90, 0xfe)
 *   samsung_ehr_api @ffffff8008428374  (manfid 0x15)
 *   foresee_ehr_api @ffffff8008428a64  (manfid 0x88, 0xd6)
 *   micron_ehr_api  @ffffff8008428db4  (manfid 0x13)
 *   kingston_ehr_api@ffffff8008429284  (manfid 0x70)
 *   ymtc_ehr_api    @ffffff800842965c  (manfid 0x9b)
 * Every vendor reads a 512 byte health page with vendor specific commands and fills the same set of
 * globals, which healthinfo_show / healthinfo_upload (health_info_create @ffffff800940fdc8,
 * /proc/tran_healthinfo/healthinfo_show and healthinfo_upload, mode 0444) print.
 *
 * The stock code switches the card command queue off (mmc_blk_cmdq_switch) around the vendor
 * commands; here the same is done with mmc_cmdq_disable()/mmc_cmdq_enable() under mmc_get_card(),
 * which is the sequence the mmc block ioctl path uses.
 */
#include <linux/module.h>
#include <linux/slab.h>
#include <linux/mutex.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/scatterlist.h>
#include <linux/unaligned.h>
#include <linux/mmc/card.h>
#include <linux/mmc/core.h>
#include <linux/mmc/host.h>
#include <linux/mmc/mmc.h>
#include "mtk_sd.h"
#include "tran_ehr.h"

/* exported by the mmc core, declared in its private headers only */
struct mmc_ctx;
void mmc_get_card(struct mmc_card *card, struct mmc_ctx *ctx);
void mmc_put_card(struct mmc_card *card, struct mmc_ctx *ctx);
int mmc_cmdq_enable(struct mmc_card *card);
int mmc_cmdq_disable(struct mmc_card *card);

/* stock global addresses (ffffff8009c17bd0 ..) as register-like offsets */
#define E_WRITTEN	0xbd0
#define E_READ		0xbd4
#define E_RT_BB		0xbd8
#define E_INIT_BB	0xbdc
#define E_LVDF_3V3	0xbe0
#define E_LVDF_1V8	0xbe4
#define E_ECC_ERR	0xbe8
#define E_MDATA_BAD	0xbec
#define E_LVDF_CNT	0xbf0
#define E_FLASH_DATA	0xbf4
#define E_PWR_COUNT	0xbf8
#define E_RAW_CAP	0xbfc
#define E_CUM_INIT	0xc00
#define E_RD_RECLAIM	0xc04
#define E_RR_SLC	0xc08
#define E_RR_TLC	0xc0c
#define E_REMAIN_SB	0xc10
#define E_PWR_LOSS	0xc14
#define E_MAX_SLC	0xc18
#define E_MIN_SLC	0xc1c
#define E_AVG_SLC	0xc20
#define E_TOT_SLC	0xc24
#define E_MAX_MLC	0xc28
#define E_MIN_MLC	0xc2c
#define E_AVG_MLC	0xc30
#define E_TOT_MLC	0xc34
#define E_MAX_TLC	0xc38
#define E_MIN_TLC	0xc3c
#define E_AVG_TLC	0xc40
#define E_FFU_PASS	0xc4c
#define E_FFU_FAIL	0xc50
#define E_LAST		0xc50

struct tran_ehr_data {
	u32 v[(E_LAST - E_WRITTEN) / 4 + 1];
	u32 lti, eol;
	u32 bb, wrd, lvd;	/* stock c68, c6c, c70 */
	bool valid;
};
static struct tran_ehr_data ehr;
static DEFINE_MUTEX(ehr_lock);

#define G(off)	(ehr.v[((off) - E_WRITTEN) / 4])

#define EHR_BLK		512

/* stock .rodata @ffffff8008fb28e8: second Samsung vendor unlock page */
static const u8 samsung_page2[EHR_BLK] = {
	0xa0, 0x17, 0xcb, 0x47, 0x72, 0xcb, 0x00, 0xea, 0x35, 0xaa, 0x8a, 0x8a,
	0x4b, 0x90, 0xee, 0x5e, 0xe8, 0x50, 0x4c, 0x2e, 0x09, 0xb8, 0xe3, 0x3b,
	0x6f, 0x42, 0x77, 0xe6, 0xcd, 0xe7, 0xe0, 0x98, 0x15, 0x82, 0x62, 0x84,
	0xd3, 0xc2, 0x28, 0xdc, 0x4c, 0xbb, 0xe5, 0x0c, 0x10, 0xff, 0x39, 0x32,
	0xb8, 0x9e, 0xc0, 0xdd, 0xb6, 0xdd, 0xff, 0xdc, 0x0b, 0xfa, 0x52, 0x54,
	0xcb, 0x36, 0x97, 0x74, 0x84, 0x68, 0x3b, 0x24, 0x2a, 0xc5, 0xea, 0xf2,
	0x82, 0x01, 0x28, 0x05, 0x92, 0xf0, 0xab, 0xdf, 0x22, 0x4e, 0x51, 0x55,
	0xc3, 0x7a, 0x4c, 0x1f, 0x2a, 0xfa, 0xb1, 0xcf, 0x73, 0xaf, 0xbf, 0xf7,
	0x05, 0x04, 0x83, 0xb9, 0xcd, 0xe4, 0xba, 0xb8, 0x31, 0x22, 0x40, 0x7f,
	0xb3, 0xd0, 0xe9, 0xa1, 0x95, 0x46, 0x05, 0x50, 0xec, 0xb0, 0xa1, 0xe0,
	0x22, 0x4a, 0x93, 0x25, 0xee, 0xb9, 0xa7, 0xb6, 0xa5, 0x3b, 0xeb, 0x60,
	0x00, 0xba, 0xd6, 0x15, 0xc8, 0x69, 0xc0, 0x15, 0x7b, 0x57, 0x5b, 0xe1,
	0x82, 0x8c, 0x4d, 0x72, 0x2f, 0xa2, 0x53, 0xe6, 0x69, 0xb6, 0x81, 0x73,
	0xe5, 0xe5, 0x99, 0xf6, 0x33, 0x6c, 0x53, 0xc8, 0xfc, 0xf0, 0x98, 0x47,
	0x27, 0x06, 0xa5, 0x76, 0x0f, 0x6c, 0xf8, 0xde, 0x4b, 0x21, 0xe3, 0xca,
	0xd4, 0x78, 0xb5, 0x2f, 0x04, 0x12, 0x83, 0x70, 0x16, 0xea, 0x4c, 0x7a,
	0x8f, 0x06, 0x0b, 0x80, 0xf0, 0x9f, 0xd8, 0xca, 0x4b, 0xea, 0x15, 0x12,
	0xed, 0xb5, 0x28, 0xfe, 0x72, 0xa0, 0xf2, 0x8a, 0xf0, 0x93, 0x09, 0x29,
	0x80, 0xea, 0xc3, 0x19, 0x85, 0xae, 0x38, 0x96, 0x09, 0x5d, 0xb1, 0xc5,
	0xbf, 0x3b, 0x8c, 0xad, 0xd3, 0xb8, 0x98, 0x48, 0x26, 0x7e, 0xcb, 0x71,
	0x6f, 0x20, 0x08, 0x0e, 0xc7, 0xa5, 0xe5, 0x72, 0x27, 0x54, 0x64, 0x73,
	0x54, 0xeb, 0x2c, 0xfd, 0x10, 0xa7, 0xa9, 0xea, 0x78, 0x0a, 0xb9, 0xdf,
	0xa7, 0x78, 0xd1, 0x46, 0xa7, 0x9f, 0x0d, 0x98, 0x20, 0x49, 0x44, 0x28,
	0x3d, 0x1a, 0x07, 0x8b, 0xc1, 0x83, 0x84, 0xe1, 0x3e, 0xd0, 0xf6, 0x46,
	0x31, 0x7a, 0x32, 0x8f, 0xf3, 0xc2, 0x72, 0xd4, 0x42, 0xda, 0x48, 0x70,
	0xae, 0x82, 0xad, 0xd4, 0x8e, 0x20, 0x04, 0xe6, 0x2a, 0x8d, 0xf9, 0x26,
	0x96, 0x87, 0x76, 0x0b, 0xe8, 0xaf, 0xa5, 0x91, 0xa5, 0xee, 0xf5, 0x39,
	0x4d, 0x09, 0xa3, 0x24, 0x86, 0x68, 0x9a, 0xaf, 0x8d, 0xc3, 0xb4, 0xcf,
	0xfc, 0x20, 0xc2, 0x94, 0x19, 0x7a, 0x1e, 0xb5, 0x02, 0x5c, 0x2e, 0xb1,
	0x76, 0x0d, 0x72, 0x5e, 0x90, 0x02, 0x50, 0x4d, 0xa0, 0x5e, 0xec, 0x45,
	0x45, 0x4f, 0x3a, 0x42, 0x9b, 0xcd, 0x89, 0x45, 0x83, 0x22, 0xa0, 0x6e,
	0x80, 0xa2, 0x5f, 0xf6, 0x18, 0xc8, 0xca, 0x46, 0x7c, 0x49, 0xc4, 0xf6,
	0x01, 0x9e, 0x62, 0x31, 0xfb, 0xa9, 0x98, 0xa9, 0x55, 0x51, 0xf3, 0xed,
	0xf6, 0x94, 0xc6, 0xe9, 0x54, 0x97, 0xde, 0x30, 0x36, 0x62, 0xb4, 0x5f,
	0x7a, 0x73, 0x02, 0xad, 0x80, 0xed, 0x36, 0xcc, 0x9e, 0x52, 0xd0, 0x54,
	0xf1, 0x4d, 0x6b, 0xd0, 0x07, 0x16, 0x85, 0x66, 0x7b, 0x65, 0xd8, 0x53,
	0x97, 0x29, 0x30, 0x01, 0xc3, 0x13, 0xf7, 0xfe, 0x5e, 0x01, 0x6e, 0x09,
	0x0e, 0x9b, 0x34, 0x34, 0x8c, 0x4d, 0x30, 0xc0, 0x09, 0x2e, 0x04, 0x3d,
	0x21, 0x22, 0xaf, 0x17, 0xad, 0x63, 0xd8, 0x75, 0xc8, 0x0f, 0xb9, 0x28,
	0x4f, 0x15, 0x23, 0x4f, 0x68, 0x0f, 0x08, 0xac, 0xe4, 0x09, 0xb1, 0x2f,
	0x13, 0xb1, 0x71, 0x30, 0x6d, 0x9d, 0x91, 0xdc, 0x26, 0xb5, 0x00, 0x66,
	0xb5, 0x2b, 0x58, 0x1c, 0xf7, 0x14, 0xca, 0x06, 0x67, 0x0e, 0xed, 0xef,
	0xb6, 0x66, 0x8b, 0x45, 0x0a, 0x4a, 0x08, 0x8a,
};

/* one 512 byte data read with a vendor command: flags/geometry exactly as the stock request */
static int ehr_xfer(struct mmc_card *card, u32 opcode, u32 arg, u8 *buf)
{
	struct mmc_request mrq = {};
	struct mmc_command cmd = {};
	struct mmc_data data = {};
	struct scatterlist sg;

	cmd.opcode = opcode;
	cmd.arg = arg;
	cmd.flags = MMC_RSP_SPI_R1 | MMC_RSP_R1 | MMC_CMD_ADTC;
	data.blksz = EHR_BLK;
	data.blocks = 1;
	data.flags = MMC_DATA_READ;
	data.sg = &sg;
	data.sg_len = 1;
	sg_init_one(&sg, buf, EHR_BLK);
	mrq.cmd = &cmd;
	mrq.data = &data;
	mmc_set_data_timeout(&data, card);
	mmc_wait_for_req(card->host, &mrq);
	return cmd.error ? cmd.error : data.error;
}

/* command without data, R1B response (stock flags 0x49d), busy timeout = host maximum, 3 retries */
static int ehr_cmd(struct mmc_card *card, u32 opcode, u32 arg)
{
	struct mmc_command cmd = {};

	cmd.opcode = opcode;
	cmd.arg = arg;
	cmd.flags = MMC_RSP_SPI_R1B | MMC_RSP_R1B | MMC_CMD_AC;
	cmd.busy_timeout = card->host->max_busy_timeout;
	return mmc_wait_for_cmd(card->host, &cmd, 3);
}

static inline u32 le32(const u8 *p, int o) { return get_unaligned_le32(p + o); }
static inline u32 le16(const u8 *p, int o) { return get_unaligned_le16(p + o); }
static inline u32 be16(const u8 *p, int o) { return get_unaligned_be16(p + o); }
static inline u32 be32(const u8 *p, int o) { return get_unaligned_be32(p + o); }

static void ehr_reset(void)
{
	memset(ehr.v, 0xff, sizeof(ehr.v));
	/* c44 / c48 are cleared by every stock vendor routine */
	ehr.v[(0xc44 - E_WRITTEN) / 4] = 0;
	ehr.v[(0xc48 - E_WRITTEN) / 4] = 0;
}

static void ehr_publish(u32 bb, u32 wrd, u32 lvd)
{
	ehr.bb = bb;
	ehr.wrd = wrd;
	ehr.lvd = lvd;
}

static int hynix_ehr(struct mmc_card *card, u8 *p)
{
	int ret;

	memset(p, 0, EHR_BLK);
	ret = ehr_xfer(card, MMC_SEND_EXT_CSD, 0x53454852, p);
	if (ret)
		return -EIO;
	ehr_reset();
	G(E_INIT_BB) = le16(p, 0x10e);
	G(E_LVDF_1V8) = le16(p, 0x122);
	G(E_LVDF_3V3) = le16(p, 0x124);
	G(E_RD_RECLAIM) = le16(p, 0x118);
	G(E_MAX_TLC) = le16(p, 0x112);
	G(E_MIN_TLC) = le16(p, 0x114);
	G(E_WRITTEN) = le32(p, 0x11e);
	G(E_READ) = le32(p, 0x12a);
	G(E_PWR_LOSS) = le32(p, 0x11a);
	G(E_AVG_TLC) = le16(p, 0x116);
	G(E_RT_BB) = le16(p, 0x110);
	if (!G(E_WRITTEN) || !G(E_READ)) {
		pr_info("[tran_rhi_ehr]Try other way to get health info...\n");
		if (ehr_cmd(card, 60, 0x534d4900))
			return -ENXIO;
		if (ehr_cmd(card, 60, 0x48525054))
			return -ENXIO;
		memset(p, 0, EHR_BLK);
		if (ehr_xfer(card, MMC_SEND_EXT_CSD, 0, p))
			return -EIO;
		ehr_reset();
		G(E_WRITTEN) = le32(p, 0x54);
		G(E_READ) = le32(p, 0x58);
		G(E_RT_BB) = le32(p, 0x68);
	}
	ehr_publish(G(E_RT_BB), G(E_WRITTEN), G(E_LVDF_3V3));
	return 0;
}

static int samsung_ehr(struct mmc_card *card, u8 *p)
{
	/* vendor mode entry, then a "write" of the unlock page and a read, twice (stock sequence) */
	if (ehr_cmd(card, MMC_SWITCH, 0x03660200))
		return -ENXIO;
	memset(p, 0, EHR_BLK);
	put_unaligned_le32(0x1598a125, p);
	p[0x10] = 3;
	p[0x12] = 2;
	if (ehr_xfer(card, MMC_WRITE_BLOCK, 0xd7ef0326, p))
		return -EIO;
	memset(p, 0, EHR_BLK);
	if (ehr_xfer(card, MMC_READ_SINGLE_BLOCK, 0xd7ef0326, p))
		return -EIO;
	if (ehr_cmd(card, MMC_SWITCH, 0x031e1001))
		return -ENXIO;
	memcpy(p, samsung_page2, EHR_BLK);
	if (ehr_xfer(card, MMC_WRITE_BLOCK, 0xc7810000, p))
		return -EIO;
	memset(p, 0, EHR_BLK);
	if (ehr_xfer(card, MMC_READ_SINGLE_BLOCK, 0xc7810000, p))
		return -EIO;
	ehr_reset();
	G(E_RD_RECLAIM) = le32(p, 0x0c);
	G(E_INIT_BB) = le32(p, 0x10);
	G(E_MAX_SLC) = le32(p, 0x2c);
	G(E_MIN_SLC) = le32(p, 0x30);
	G(E_AVG_SLC) = le32(p, 0x34);
	G(E_MAX_TLC) = le32(p, 0x38);
	G(E_WRITTEN) = le32(p, 0x24);
	G(E_RT_BB) = le32(p, 0x14);
	G(E_READ) = le32(p, 0x48);
	G(E_MIN_TLC) = le32(p, 0x3c);
	G(E_AVG_TLC) = le32(p, 0x40);
	ehr_publish(G(E_RT_BB), G(E_WRITTEN), G(E_LVDF_CNT));
	return 0;
}

static int foresee_ehr(struct mmc_card *card, u8 *p)
{
	memset(p, 0, EHR_BLK);
	if (ehr_xfer(card, MMC_GEN_CMD, 0x110005f1, p))
		return -EIO;
	ehr_reset();
	G(E_RAW_CAP) = le32(p, 0x40);
	G(E_PWR_COUNT) = le32(p, 0x4c);
	G(E_FLASH_DATA) = le32(p, 0x88);
	G(E_WRITTEN) = le32(p, 0x70);
	G(E_READ) = le32(p, 0x78);
	G(E_RT_BB) = p[0x1b];
	ehr_publish(G(E_RT_BB), G(E_WRITTEN), G(E_PWR_COUNT));
	return 0;
}

/* Micron and Kingston share the page layout (Kingston skips the 0x39 probe) */
static void micron_kingston_parse(const u8 *p)
{
	ehr_reset();
	G(E_CUM_INIT) = le32(p, 0x30);
	G(E_RD_RECLAIM) = le32(p, 0x34);
	G(E_WRITTEN) = le32(p, 0x44);
	G(E_PWR_LOSS) = le32(p, 0xc0);
	G(E_AVG_SLC) = be32(p, 0x28);
	G(E_TOT_SLC) = be32(p, 0x2c);
	G(E_AVG_MLC) = be32(p, 0x18);
	G(E_TOT_MLC) = be32(p, 0x1c);
	G(E_INIT_BB) = be16(p, 0);
	G(E_RT_BB) = be16(p, 2);
	G(E_REMAIN_SB) = be16(p, 4);
	ehr_publish(G(E_RT_BB), G(E_WRITTEN), G(E_PWR_LOSS));
}

static int micron_ehr(struct mmc_card *card, u8 *p)
{
	memset(p, 0, EHR_BLK);
	if (ehr_xfer(card, MMC_GEN_CMD, 0x39, p))
		return -EIO;
	if (le32(p, 0x44) == 0x5a5a5a5a) {
		pr_info("[tran_rhi_ehr]Try other way to get health info...\n");
		memset(p, 0, EHR_BLK);
		if (ehr_xfer(card, MMC_GEN_CMD, 0xd, p))
			return -EIO;
	}
	micron_kingston_parse(p);
	return 0;
}

static int kingston_ehr(struct mmc_card *card, u8 *p)
{
	memset(p, 0, EHR_BLK);
	if (ehr_xfer(card, MMC_GEN_CMD, 0xd, p))
		return -EIO;
	micron_kingston_parse(p);
	return 0;
}

static int ymtc_ehr(struct mmc_card *card, u8 *p)
{
	memset(p, 0, EHR_BLK);
	if (ehr_xfer(card, MMC_GEN_CMD, 0x594d54fb, p))
		return -EIO;
	memset(p, 0, EHR_BLK);
	if (ehr_xfer(card, MMC_GEN_CMD, 0x29, p))
		return -EIO;
	ehr_reset();
	/* 64 bit stock globals: low word first */
	G(0xbd8) = 0xffffffff;			/* runtime bad block is not reported */
	G(E_ECC_ERR) = be32(p, 0x20);
	G(E_MDATA_BAD) = be32(p, 0x28);
	G(E_RR_SLC) = be32(p, 0x2c);
	G(E_RR_TLC) = be32(p, 0x30);
	G(E_MAX_SLC) = be32(p, 0x60);
	G(E_MIN_SLC) = be32(p, 0x5c);
	G(E_AVG_SLC) = be32(p, 0x64);
	G(E_MAX_TLC) = be32(p, 0x6c);
	G(E_MIN_TLC) = be32(p, 0x68);
	G(E_AVG_TLC) = be32(p, 0x70);
	G(E_READ) = be32(p, 0x74);
	G(E_WRITTEN) = be32(p, 0x78);
	G(0xc48) = be32(p, 0x34);		/* stock c48/c4c/c50: vdt drop, ffu pass, ffu fail */
	G(E_FFU_PASS) = be32(p, 0xb8);
	G(E_FFU_FAIL) = be32(p, 0xbc);
	G(E_REMAIN_SB) = 0xffffffff;
	G(E_PWR_LOSS) = be32(p, 0x3c);
	ehr_publish(G(0xbd8), G(E_WRITTEN), G(E_PWR_LOSS));
	return 0;
}

static int ehr_vendor(struct mmc_card *card, u8 *p)
{
	switch (card->cid.manfid) {
	case 0x90: case 0xfe:
		return hynix_ehr(card, p);
	case 0x15:
		return samsung_ehr(card, p);
	case 0x88: case 0xd6:
		return foresee_ehr(card, p);
	case 0x13:
		return micron_ehr(card, p);
	case 0x70:
		return kingston_ehr(card, p);
	case 0x9b:
		return ymtc_ehr(card, p);
	}
	return -ENODEV;
}

int tran_emmc_get_ehr(struct tran_ehr_summary *out)
{
	struct msdc_host *host = mtk_msdc_host[0];
	struct mmc_card *card;
	bool cmdq;
	u8 *page;
	int ret;

	if (!host || !host->mmc || !host->mmc->card)
		return -ENODEV;
	card = host->mmc->card;
	if (!mmc_card_mmc(card))
		return -ENODEV;
	page = kmalloc(EHR_BLK, GFP_KERNEL);
	if (!page)
		return -ENOMEM;

	mutex_lock(&ehr_lock);
	ehr.eol = card->ext_csd.pre_eol_info;
	ehr.lti = max(card->ext_csd.device_life_time_est_typ_a, card->ext_csd.device_life_time_est_typ_b);
	pr_info("[tran_rhi_ehr]ven_id:0x%x, ltime_a:%d, ltime_b:%d, eol:%d\n", card->cid.manfid,
		card->ext_csd.device_life_time_est_typ_a, card->ext_csd.device_life_time_est_typ_b,
		card->ext_csd.pre_eol_info);

	mmc_get_card(card, NULL);
	cmdq = card->ext_csd.cmdq_en;
	if (cmdq) {
		pr_info("[tran_rhi_ehr]disable cmdq...\n");
		ret = mmc_cmdq_disable(card);
		if (ret) {
			pr_err("[tran_rhi_ehr]disable cmdq error.\n");
			mmc_put_card(card, NULL);
			goto out;
		}
	}
	ret = ehr_vendor(card, page);
	if (cmdq) {
		pr_info("[tran_rhi_ehr]enable cmdq.\n");
		if (mmc_cmdq_enable(card)) {
			pr_err("[tran_rhi_ehr]enable cmdq error.\n");
			ret = ret ? ret : -EIO;
		}
	}
	mmc_put_card(card, NULL);
	ehr.valid = !ret;
	pr_info("[tran_rhi_ehr]done, ret=%d\n", ret);
out:
	if (out) {
		out->lti = ehr.lti;
		out->eol = ehr.eol;
		out->bb = ehr.bb;
		out->wrd = ehr.wrd;
		out->lvd = ehr.lvd;
		out->avg_erase_tlc = G(E_AVG_TLC);
		out->valid = ehr.valid;
	}
	mutex_unlock(&ehr_lock);
	kfree(page);
	return ret;
}
EXPORT_SYMBOL_GPL(tran_emmc_get_ehr);

static void ehr_refresh_once(void)
{
	if (!ehr.valid)
		tran_emmc_get_ehr(NULL);
}

static int healthinfo_show(struct seq_file *m, void *v)
{
	static const struct { u16 off; const char *name; } f[] = {
		{ E_WRITTEN, "writen_data" }, { E_READ, "read_data" }, { E_RT_BB, "runtime_bb" },
		{ E_INIT_BB, "init_bb" }, { E_LVDF_3V3, "lvdf_3v3" }, { E_LVDF_1V8, "lvdf_1v8" },
		{ E_ECC_ERR, "ecc_error" }, { E_MDATA_BAD, "mdata_corrupt" }, { E_LVDF_CNT, "lvdf_count" },
		{ E_FLASH_DATA, "flash_data" }, { E_PWR_COUNT, "power_count" }, { E_RAW_CAP, "raw_card_cap" },
		{ E_CUM_INIT, "cumulative_init" }, { E_RD_RECLAIM, "read_reclaim" },
		{ E_RR_SLC, "rd_reclaim_slc" }, { E_RR_TLC, "rd_reclaim_tlc" }, { E_REMAIN_SB, "remain_sb" },
		{ E_PWR_LOSS, "power_loss" }, { E_MAX_SLC, "max_erase_slc" }, { E_MIN_SLC, "min_erase_slc" },
		{ E_AVG_SLC, "avg_erase_slc" }, { E_TOT_SLC, "total_reserved_slc" },
		{ E_MAX_MLC, "max_erase_mlc" }, { E_MIN_MLC, "min_erase_mlc" }, { E_AVG_MLC, "avg_erase_mlc" },
		{ E_TOT_MLC, "total_reserved_mlc" }, { E_MIN_TLC, "min_erase_tlc" }, { E_MAX_TLC, "max_erase_tlc" },
		{ E_AVG_TLC, "avg_erase_tlc" }, { E_FFU_PASS, "ffu_pass_cnt" }, { E_FFU_FAIL, "ffu_fail_cnt" },
	};
	int i;

	ehr_refresh_once();
	mutex_lock(&ehr_lock);
	for (i = 0; i < ARRAY_SIZE(f); i++)
		seq_printf(m, "%s=%d\n", f[i].name, (int)G(f[i].off));
	mutex_unlock(&ehr_lock);
	return 0;
}

static int healthinfo_upload_show(struct seq_file *m, void *v)
{
	static const u16 order[] = {
		E_WRITTEN, E_READ, E_FLASH_DATA, E_RT_BB, E_INIT_BB, E_LVDF_3V3, E_LVDF_1V8, E_LVDF_CNT,
		E_PWR_LOSS, 0 /* power_count, else cumulative_init */, E_ECC_ERR, E_MDATA_BAD, E_RD_RECLAIM,
		E_RR_SLC, E_RR_TLC, E_MAX_SLC, E_MIN_SLC, E_AVG_SLC, E_MAX_MLC, E_MIN_MLC, E_AVG_MLC,
		E_MAX_TLC, E_MIN_TLC, E_AVG_TLC, E_REMAIN_SB, E_TOT_SLC, E_TOT_MLC, E_FFU_PASS,
	};
	int i;

	ehr_refresh_once();
	mutex_lock(&ehr_lock);
	for (i = 0; i < ARRAY_SIZE(order); i++) {
		u32 val = order[i] ? G(order[i]) : (G(E_PWR_COUNT) ? G(E_PWR_COUNT) : G(E_CUM_INIT));

		seq_printf(m, "%d,", (int)val);
	}
	seq_printf(m, "%d", (int)G(E_FFU_FAIL));
	mutex_unlock(&ehr_lock);
	return 0;
}

static struct proc_dir_entry *health_dir;

int __init tran_ehr_init(void)
{
	ehr_reset();
	health_dir = proc_mkdir("tran_healthinfo", NULL);
	if (!health_dir)
		return -ENOMEM;
	proc_create_single("healthinfo_show", 0444, health_dir, healthinfo_show);
	proc_create_single("healthinfo_upload", 0444, health_dir, healthinfo_upload_show);
	return 0;
}

void __exit tran_ehr_exit(void)
{
	proc_remove(health_dir);
}
