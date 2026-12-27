/* SPDX-License-Identifier: GPL-2.0 */
#ifndef __TRANLOG_H__
#define __TRANLOG_H__
#include <linux/types.h>
#include <linux/notifier.h>

int tranlog_local(const char *tag, const char *fmt, ...);
int tranlog_dump(const char *tag, const char *fmt, ...);
int tranlog_dump_trigger(const char *tag);
int tranlog_local_log_nodel(const char *tag, const char *fmt, ...);
int tranlog_setnv_s32(const char *key, int val, int flags);
int tranlog_setnv_s64(const char *key, long long val, int flags);
int tranlog_setnv_string(const char *key, const char *fmt, ...);
int tranlog_getnv_s32(const char *key, int def);
long tranlog_getnv_s64(const char *key, int def);
void tranlog_data_upload(int reason);
int set_nv_watchlist(const char *name, unsigned int type);
void __tranlog_local_locked(const char *tag, int type, int kind, const char *buf, int len);

/* binary message builder (kind 2 records) */
struct tranlog_msg_item {
	char *key;
	char *val;
	int type;		/* 1 int, 2 string, 4 long, 5 long long */
	struct tranlog_msg_item *next;
};
struct tranlog_msg {
	struct tranlog_msg_item *head;
};
struct tranlog_msg *alloc_msg(void);
void free_msg(struct tranlog_msg *msg);
void msg_put_int(struct tranlog_msg *msg, const char *key, int val);
void msg_put_long(struct tranlog_msg *msg, const char *key, long val);
void msg_put_ll(struct tranlog_msg *msg, const char *key, long long val);
void msg_put_string(struct tranlog_msg *msg, const char *key, const char *val);
void submit_msg(struct tranlog_msg *msg, int flags, u64 stamp, const char *tag);

/* athena tid enable table, cloud engine config */
bool is_tid_enable(long tid);
int register_athena_notifier(struct notifier_block *nb);
int unregister_athena_notifier(struct notifier_block *nb);
int register_cloudengine_notifier(const char *id, const char *ver, struct notifier_block *nb);
void unregister_cloudengine_notifier(const char *id, struct notifier_block *nb);
void cloudengine_feed_back(const char *id, int state);
char *cloudengine_getConfig(const char *id);
char *cloudengine_getStringByContent(const char *content, const char *key);
long cloudengine_getIntByContent(const char *content, const char *key);
char *cloudengine_getStringByID(const char *id, const char *key);
int cloudengine_getIntByID(const char *id, const char *key);
void cloud_engine_local_locked(const char *id, const char *ver, int state);

int athena_ctl_init(void);
void athena_ctl_exit(void);
int cloudengine_config_init(void);
void cloudengine_config_exit(void);
int cloudengine_ctl_init(void);
void cloudengine_ctl_exit(void);
#endif
