// SPDX-License-Identifier: GPL-2.0-only
/*
 * The 5.4 subsystem interfaces oscar's vendor partition uses, on top of
 * remoteproc:
 *
 *  /sys/kernel/boot_adsp/{boot,ssr}, /sys/kernel/boot_cdsp/boot
 *	written by vendor init to boot the DSPs (5.4 adsp-loader, cdsp-loader)
 *  /dev/subsys_<name>
 *	open boots the processor and holds it, release lets go
 *	(libadsprpc & co., libmdmdetect)
 *  /sys/bus/msm_subsys/devices/subsysN/{name,state}
 *	read by libmdmdetect and the RIL to find the modem
 *
 * The 6.1 adsp-loader is not used: it waits for the SPF audio framework,
 * oscar's ADSP firmware is APR based.
 */

#include <linux/device.h>
#include <linux/fs.h>
#include <linux/kobject.h>
#include <linux/miscdevice.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/remoteproc.h>
#include <linux/slab.h>
#include <linux/sysfs.h>
#include <linux/workqueue.h>

struct subsys_compat {
	const char *name;		/* 5.4 subsystem name */
	const char *compatible;		/* remoteproc node */
	const char *node54;		/* 5.4 device name, for SELinux paths */
	struct device parent54;
	struct rproc *rproc;
	struct mutex lock;
	bool booted_by_sysfs;		/* boot_<name>/boot holds one reference */
	struct miscdevice misc;
	char misc_name[24];
	struct device dev;		/* on the msm_subsys bus */
	bool dev_registered;
};

static struct subsys_compat subsystems[] = {
	{ .name = "adsp",  .compatible = "qcom,blair-adsp-pas",
	  .node54 = "a400000.qcom,lpass" },
	{ .name = "cdsp",  .compatible = "qcom,blair-cdsp-pas",
	  .node54 = "b000000.qcom,turing" },
	{ .name = "modem", .compatible = "qcom,blair-modem-pas",
	  .node54 = "6000000.qcom,mss" },
};

static struct subsys_compat *find_subsys(const char *name)
{
	int i;

	for (i = 0; i < ARRAY_SIZE(subsystems); i++)
		if (subsystems[i].rproc && !strcmp(subsystems[i].name, name))
			return &subsystems[i];
	return NULL;
}

/* /dev/subsys_<name> */

static int subsys_open(struct inode *inode, struct file *file)
{
	struct miscdevice *misc = file->private_data;
	struct subsys_compat *ss = container_of(misc, struct subsys_compat, misc);
	int ret;

	ret = rproc_boot(ss->rproc);
	if (ret) {
		pr_err("subsys compat: %s: boot failed: %d\n", ss->name, ret);
		return ret;
	}
	file->private_data = ss;
	return 0;
}

static int subsys_release(struct inode *inode, struct file *file)
{
	struct subsys_compat *ss = file->private_data;

	rproc_shutdown(ss->rproc);
	return 0;
}

static const struct file_operations subsys_fops = {
	.owner		= THIS_MODULE,
	.open		= subsys_open,
	.release	= subsys_release,
	.llseek		= noop_llseek,
};

/* /sys/kernel/boot_<name>/ */

static int boot_store_common(struct subsys_compat *ss, const char *buf)
{
	int val, ret = 0;

	if (kstrtoint(buf, 0, &val))
		return -EINVAL;
	if (val != 1)
		return 0;	/* 5.4 ignores anything but 1 */

	mutex_lock(&ss->lock);
	if (!ss->booted_by_sysfs) {
		ret = rproc_boot(ss->rproc);
		if (ret)
			pr_err("subsys compat: %s: boot failed: %d\n", ss->name, ret);
		else
			ss->booted_by_sysfs = true;
	}
	mutex_unlock(&ss->lock);
	return ret;
}

static ssize_t adsp_boot_store(struct kobject *kobj, struct kobj_attribute *attr,
			       const char *buf, size_t count)
{
	struct subsys_compat *ss = find_subsys("adsp");
	int ret = ss ? boot_store_common(ss, buf) : -ENODEV;

	return ret ? ret : count;
}

static ssize_t adsp_ssr_store(struct kobject *kobj, struct kobj_attribute *attr,
			      const char *buf, size_t count)
{
	struct subsys_compat *ss = find_subsys("adsp");
	int val;

	if (!ss)
		return -ENODEV;
	if (kstrtoint(buf, 0, &val) || val != 1)
		return -EINVAL;
	if (ss->rproc->state != RPROC_RUNNING)
		return -EINVAL;
	/* the restart goes through remoteproc's own recovery */
	rproc_report_crash(ss->rproc, RPROC_FATAL_ERROR);
	return count;
}

static ssize_t cdsp_boot_store(struct kobject *kobj, struct kobj_attribute *attr,
			       const char *buf, size_t count)
{
	struct subsys_compat *ss = find_subsys("cdsp");
	int ret = ss ? boot_store_common(ss, buf) : -ENODEV;

	return ret ? ret : count;
}

static struct kobj_attribute adsp_boot_attr = __ATTR(boot, 0220, NULL, adsp_boot_store);
static struct kobj_attribute adsp_ssr_attr = __ATTR(ssr, 0220, NULL, adsp_ssr_store);
static struct kobj_attribute cdsp_boot_attr = __ATTR(boot, 0220, NULL, cdsp_boot_store);

static struct attribute *adsp_attrs[] = { &adsp_boot_attr.attr, &adsp_ssr_attr.attr, NULL };
static struct attribute *cdsp_attrs[] = { &cdsp_boot_attr.attr, NULL };
static const struct attribute_group adsp_group = { .attrs = adsp_attrs };
static const struct attribute_group cdsp_group = { .attrs = cdsp_attrs };

static struct kobject *boot_adsp_kobj, *boot_cdsp_kobj;

/* /sys/bus/msm_subsys/devices/subsysN/ */

static ssize_t name_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	struct subsys_compat *ss = container_of(dev, struct subsys_compat, dev);

	return sysfs_emit(buf, "%s\n", ss->name);
}
static DEVICE_ATTR_RO(name);

static ssize_t state_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	struct subsys_compat *ss = container_of(dev, struct subsys_compat, dev);
	bool up = ss->rproc->state == RPROC_RUNNING ||
		  ss->rproc->state == RPROC_ATTACHED;

	return sysfs_emit(buf, "%s\n", up ? "ONLINE" : "OFFLINE");
}
static DEVICE_ATTR_RO(state);

static struct attribute *subsys_dev_attrs[] = { &dev_attr_name.attr, &dev_attr_state.attr, NULL };
ATTRIBUTE_GROUPS(subsys_dev);

static struct bus_type msm_subsys_bus = {
	.name = "msm_subsys",
	.dev_groups = subsys_dev_groups,
};

static void subsys_dev_release(struct device *dev)
{
}

static int subsys_count;

static void subsys_compat_add(struct subsys_compat *ss)
{
	int ret;

	/* a crash restarts that processor instead of panicking the phone */
	ss->rproc->recovery_disabled = false;

	snprintf(ss->misc_name, sizeof(ss->misc_name), "subsys_%s", ss->name);
	ss->misc.minor = MISC_DYNAMIC_MINOR;
	ss->misc.name = ss->misc_name;
	ss->misc.fops = &subsys_fops;
	ss->misc.mode = 0640;
	ret = misc_register(&ss->misc);
	if (ret)
		pr_err("subsys compat: %s: misc device: %d\n", ss->name, ret);

	/*
	 * vendor file_contexts labels .../soc/<5.4 node>/subsysN/name, so give
	 * the subsys device a parent of that name next to the remoteproc.
	 */
	ss->parent54.parent = ss->rproc->dev.parent->parent;
	ss->parent54.release = subsys_dev_release;
	dev_set_name(&ss->parent54, "%s", ss->node54);
	ret = device_register(&ss->parent54);
	if (ret) {
		pr_err("subsys compat: %s: parent device: %d\n", ss->name, ret);
		put_device(&ss->parent54);
	} else {
		ss->dev.parent = &ss->parent54;
	}

	ss->dev.bus = &msm_subsys_bus;
	ss->dev.release = subsys_dev_release;
	dev_set_name(&ss->dev, "subsys%d", subsys_count++);
	ret = device_register(&ss->dev);
	if (ret)
		put_device(&ss->dev);
	else
		ss->dev_registered = true;

	if (!strcmp(ss->name, "adsp")) {
		boot_adsp_kobj = kobject_create_and_add("boot_adsp", kernel_kobj);
		if (!boot_adsp_kobj || sysfs_create_group(boot_adsp_kobj, &adsp_group))
			pr_err("subsys compat: boot_adsp sysfs failed\n");
	} else if (!strcmp(ss->name, "cdsp")) {
		boot_cdsp_kobj = kobject_create_and_add("boot_cdsp", kernel_kobj);
		if (!boot_cdsp_kobj || sysfs_create_group(boot_cdsp_kobj, &cdsp_group))
			pr_err("subsys compat: boot_cdsp sysfs failed\n");
	}
	pr_info("subsys compat: %s ready\n", ss->name);
}

#define LOOKUP_TRIES	120	/* 60 s */
static void subsys_compat_lookup(struct work_struct *work);
static DECLARE_DELAYED_WORK(lookup_work, subsys_compat_lookup);

/* The remoteproc drivers probe late (deferred), so look them up until found. */
static void subsys_compat_lookup(struct work_struct *work)
{
	static int tries;
	int i, missing = 0;

	for (i = 0; i < ARRAY_SIZE(subsystems); i++) {
		struct subsys_compat *ss = &subsystems[i];
		struct device_node *np;

		if (ss->rproc)
			continue;
		np = of_find_compatible_node(NULL, NULL, ss->compatible);
		if (!np || !of_device_is_available(np) || !np->phandle) {
			of_node_put(np);
			continue;	/* not on this board */
		}
		ss->rproc = rproc_get_by_phandle(np->phandle);
		of_node_put(np);
		if (ss->rproc)
			subsys_compat_add(ss);
		else
			missing++;
	}

	if (missing && ++tries < LOOKUP_TRIES)
		schedule_delayed_work(&lookup_work, msecs_to_jiffies(500));
	else if (missing)
		pr_err("subsys compat: %d remoteprocs never appeared\n", missing);
}

static int __init subsys_compat_init(void)
{
	int i, ret;

	for (i = 0; i < ARRAY_SIZE(subsystems); i++)
		mutex_init(&subsystems[i].lock);
	ret = bus_register(&msm_subsys_bus);
	if (ret)
		return ret;
	schedule_delayed_work(&lookup_work, 0);
	return 0;
}
late_initcall(subsys_compat_init);

MODULE_DESCRIPTION("5.4 subsystem interfaces on remoteproc");
MODULE_LICENSE("GPL");
