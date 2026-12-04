// SPDX-License-Identifier: GPL-2.0-only
/*
 * 5.4 subsys_notif_register_notifier() on top of 6.1's
 * qcom_register_ssr_notifier(). The event codes differ between the two, so
 * each registration gets a forwarding notifier that translates them.
 */

#include <linux/module.h>
#include <linux/remoteproc/qcom_rproc.h>
#include <linux/slab.h>
#include <soc/qcom/subsystem_notif.h>

struct subsys_notif_fwd {
	struct notifier_block nb;	/* registered with remoteproc */
	struct notifier_block *client;	/* 5.4-style notifier */
	void *ssr_handle;
};

/* 5.4 subsystem names to 6.1 ssr names */
static const char *ssr_name(const char *subsys_name)
{
	if (!strcmp(subsys_name, "adsp"))
		return "lpass";
	if (!strcmp(subsys_name, "modem"))
		return "mpss";
	return subsys_name;
}

static int subsys_notif_fwd_call(struct notifier_block *nb,
				 unsigned long code, void *data)
{
	struct subsys_notif_fwd *fwd = container_of(nb, struct subsys_notif_fwd, nb);
	struct qcom_ssr_notify_data *ssr = data;
	struct notif_data nd = { .crashed = ssr ? ssr->crashed : false };
	unsigned long old;

	switch (code) {
	case QCOM_SSR_BEFORE_POWERUP:
		old = SUBSYS_BEFORE_POWERUP;
		break;
	case QCOM_SSR_AFTER_POWERUP:
		old = SUBSYS_AFTER_POWERUP;
		break;
	case QCOM_SSR_BEFORE_SHUTDOWN:
		old = SUBSYS_BEFORE_SHUTDOWN;
		break;
	case QCOM_SSR_AFTER_SHUTDOWN:
		old = SUBSYS_AFTER_SHUTDOWN;
		break;
	default:
		return NOTIFY_DONE;
	}
	return fwd->client->notifier_call(fwd->client, old, &nd);
}

void *subsys_notif_register_notifier(const char *subsys_name,
				     struct notifier_block *nb)
{
	struct subsys_notif_fwd *fwd;
	void *handle;

	fwd = kzalloc(sizeof(*fwd), GFP_KERNEL);
	if (!fwd)
		return ERR_PTR(-ENOMEM);
	fwd->nb.notifier_call = subsys_notif_fwd_call;
	fwd->nb.priority = nb->priority;
	fwd->client = nb;

	handle = qcom_register_ssr_notifier(ssr_name(subsys_name), &fwd->nb);
	if (IS_ERR_OR_NULL(handle)) {
		kfree(fwd);
		return handle ? handle : ERR_PTR(-ENODEV);
	}
	fwd->ssr_handle = handle;
	return fwd;
}
EXPORT_SYMBOL(subsys_notif_register_notifier);

int subsys_notif_unregister_notifier(void *subsys_handle,
				     struct notifier_block *nb)
{
	struct subsys_notif_fwd *fwd = subsys_handle;
	int ret;

	if (IS_ERR_OR_NULL(fwd))
		return -EINVAL;
	ret = qcom_unregister_ssr_notifier(fwd->ssr_handle, &fwd->nb);
	kfree(fwd);
	return ret;
}
EXPORT_SYMBOL(subsys_notif_unregister_notifier);

MODULE_LICENSE("GPL");
