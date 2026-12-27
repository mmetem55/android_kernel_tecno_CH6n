// SPDX-License-Identifier: GPL-2.0
/*
 * Tran_FP netlink channel: HAL sends a message once (its portid is stored),
 * the driver answers asynchronously with a 1 byte command (irq / screen
 * on|off / remove).  Netlink unit 30 (0x1e) in the stock kernel.
 */
#include <linux/module.h>
#include <linux/netlink.h>
#include <linux/skbuff.h>
#include <net/sock.h>
#include <net/net_namespace.h>
#include "tran_fp.h"

#define TRAN_FP_NETLINK_UNIT	30
#define TRAN_FP_NL_MSG_MAX	16

static struct tran_fp_dev *nl_dev;
extern int tran_fp_vendor_type;	/* tran_fp.c */

static void tran_netlink_recv(struct sk_buff *__skb)
{
	struct sk_buff *skb;
	struct nlmsghdr *nlh;

	if (!__skb) {
		pr_err("[Tran_FP][Error][%s][%d][%s] skb NULL\n\n",
		       "tran_netlink_recv", __LINE__, "tran_netlink_recv");
		return;
	}
	skb = skb_get(__skb);
	if (skb->len < NLMSG_HDRLEN) {
		pr_err("[Tran_FP][Error][%s][%d][%s] data len incorrect\n\n",
		       "tran_netlink_recv", __LINE__, "tran_netlink_recv");
	} else {
		nlh = nlmsg_hdr(skb);
		/* Goodix(3) and Silead(4, "PF" payload) keep the sender portid */
		if (tran_fp_vendor_type == 3 ||
		    (tran_fp_vendor_type == 4 &&
		     strlen(nlmsg_data(nlh)) == 2 &&
		     *(u16 *)nlmsg_data(nlh) == 0x5046))
			if (nl_dev)
				nl_dev->nl_pid = nlh->nlmsg_pid;
		pr_debug("[Tran_FP][Debug][%s][%d][%s]nlh->nlmsg_pid = %d,  pid = %d, msg = %s\n\n",
			 "tran_netlink_recv", __LINE__, "tran_netlink_recv",
			 nlh->nlmsg_pid, nl_dev ? nl_dev->nl_pid : 0,
			 (char *)nlmsg_data(nlh));
	}
	kfree_skb(skb);
}

int tran_netlink_init(struct tran_fp_dev *dev)
{
	struct netlink_kernel_cfg cfg = {
		.input = tran_netlink_recv,
	};

	nl_dev = dev;
	dev->nl_sk = netlink_kernel_create(&init_net, TRAN_FP_NETLINK_UNIT, &cfg);
	if (!dev->nl_sk) {
		pr_err("[Tran_FP][Error][%s][%d] netlink create failed\n\n", "tran_netlink_init", __LINE__);
		return -1;
	}
	pr_info("[Tran_FP][Info][%s][%d] netlink create success\n\n", "tran_netlink_init", __LINE__);
	return 0;
}

int tran_netlink_destroy(struct tran_fp_dev *dev)
{
	if (!dev->nl_sk) {
		pr_err("[Tran_FP][Error][%s][%d] no netlink socket yet\n\n", "tran_netlink_destroy", __LINE__);
		return -1;
	}
	netlink_kernel_release(dev->nl_sk);
	dev->nl_sk = NULL;
	return 0;
}

void tran_netlink_send(struct tran_fp_dev *dev, int cmd)
{
	struct sk_buff *skb;
	struct nlmsghdr *nlh;
	int ret;

	pr_info("[Tran_FP][Info][%s][%d][%s] send cmd %d\n\n", "tran_netlink_send", __LINE__, "tran_netlink_send", cmd);
	if (!dev || !dev->nl_sk) {
		pr_err("[Tran_FP][Error][%s][%d][%s] invalid socket\n\n", "tran_netlink_send", __LINE__, "tran_netlink_send");
		return;
	}
	if (!dev->nl_pid) {
		pr_err("[Tran_FP][Error][%s][%d][%s] invalid PID\n\n", "tran_netlink_send", __LINE__, "tran_netlink_send");
		return;
	}
	skb = alloc_skb(NLMSG_SPACE(TRAN_FP_NL_MSG_MAX), GFP_ATOMIC);
	if (!skb)
		return;
	nlh = nlmsg_put(skb, 0, 0, 0, TRAN_FP_NL_MSG_MAX, 0);
	if (!nlh) {
		pr_err("[Tran_FP][Error][%s][%d][%s] nlmsg_put() failed\n\n", "tran_netlink_send", __LINE__, "tran_netlink_send");
		kfree_skb(skb);
		return;
	}
	NETLINK_CB(skb).portid = 0;
	*(char *)nlmsg_data(nlh) = (char)cmd;
	ret = netlink_unicast(dev->nl_sk, skb, dev->nl_pid, MSG_DONTWAIT);
	if (ret < 0)
		pr_err("[Tran_FP][Error][%s][%d][%s] send failed\n\n", "tran_netlink_send", __LINE__, "tran_netlink_send");
	else
		pr_debug("[Tran_FP][Debug][%s][%d][%s] sent, len=%d\n\n", "tran_netlink_send", __LINE__, "tran_netlink_send", ret);
}
