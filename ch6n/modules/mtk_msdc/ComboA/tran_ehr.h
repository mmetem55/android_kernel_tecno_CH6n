/* SPDX-License-Identifier: GPL-2.0 */
#ifndef _TRAN_EHR_H
#define _TRAN_EHR_H
#include <linux/types.h>

struct tran_ehr_summary {
	u32 lti;		/* max(life time est A, B) */
	u32 eol;		/* pre-EOL info */
	u32 bb;			/* runtime bad blocks */
	u32 wrd;		/* total written data */
	u32 lvd;		/* vendor field reported as "lvd" */
	u32 avg_erase_tlc;
	bool valid;
};

int tran_emmc_get_ehr(struct tran_ehr_summary *out);
int tran_ehr_init(void);
void tran_ehr_exit(void);
#endif
