// SPDX-License-Identifier: GPL-2.0-only
/*
 * /dev/ion on top of the dma-buf heaps, for a vendor partition built for the
 * 5.4 msm ION driver (its libion has no dma-buf heap support).
 *
 * Same ioctls, heap ids, heap names and flags as oscar's 5.4 kernel. Only what
 * 5.4 exposed to userspace is here; allocation is handed to the qcom heaps.
 *
 * Not available (no matching 6.1 heap): secure allocations other than CP_PIXEL
 * and CP_NON_PIXEL, and the secure display heap.
 */

#include <linux/dma-buf.h>
#include <linux/dma-heap.h>
#include <linux/fcntl.h>
#include <linux/fs.h>
#include <linux/miscdevice.h>
#include <linux/module.h>
#include <linux/uaccess.h>

/* 5.4 include/uapi/linux/ion.h */
#define ION_FLAG_CACHED		BIT(0)
#define ION_FLAG_CP_BITSTREAM	BIT(18)
#define ION_FLAG_CP_PIXEL	BIT(19)
#define ION_FLAG_CP_NON_PIXEL	BIT(20)
#define ION_FLAG_SECURE		BIT(31)
#define ION_FLAGS_CP_MASK	0x6FFE8000

#define MAX_HEAP_NAME		32
#define ION_ABI_VERSION_5_4	2

struct ion_allocation_data {
	__u64 len;
	__u32 heap_id_mask;
	__u32 flags;
	__u32 fd;
	__u32 unused;
};

struct ion_heap_data {
	char name[MAX_HEAP_NAME];
	__u32 type;
	__u32 heap_id;
	__u32 reserved0;
	__u32 reserved1;
	__u32 reserved2;
};

struct ion_heap_query {
	__u32 cnt;
	__u32 reserved0;
	__u64 heaps;
	__u32 reserved1;
	__u32 reserved2;
};

#define ION_IOC_MAGIC		'I'
#define ION_IOC_ALLOC		_IOWR(ION_IOC_MAGIC, 0, struct ion_allocation_data)
#define ION_IOC_HEAP_QUERY	_IOWR(ION_IOC_MAGIC, 8, struct ion_heap_query)
#define ION_IOC_ABI_VERSION	_IOR(ION_IOC_MAGIC, 9, __u32)

enum compat_kind {
	KIND_SYSTEM,		/* cached or uncached, or secure by CP flag */
	KIND_SECURE,		/* secure only, picked by CP flag */
	KIND_PLAIN,		/* one fixed dma heap */
};

/* In 5.4's order: highest id first. */
static const struct compat_heap {
	unsigned int id;
	unsigned int type;
	const char *name;
	enum compat_kind kind;
	const char *dma_heap;
} compat_heaps[] = {
	{ 25, 21, "system",          KIND_SYSTEM, NULL },
	{ 15, 20, "secure_carveout", KIND_PLAIN,  "qcom,secure-cdsp" },
	{ 11, 18, "secure_display",  KIND_PLAIN,  "qcom,display" },
	{ 10, 17, "secure_heap",     KIND_SECURE, NULL },
	{  7,  2, "qsecom",          KIND_PLAIN,  "qcom,qseecom" },
	{  6,  2, "user_contig",     KIND_PLAIN,  "qcom,user-contig" },
	{  1,  2, "qsecom_ta",       KIND_PLAIN,  "qcom,qseecom-ta" },
	{  0,  0, "ion_system_heap", KIND_SYSTEM, NULL },
};

static const char *compat_dma_heap_name(const struct compat_heap *h, u32 flags)
{
	bool secure = flags & ION_FLAG_SECURE;
	u32 cp = flags & ION_FLAGS_CP_MASK;

	if (h->kind == KIND_PLAIN) {
		/* secure display needs a hypervisor assignment, not done here */
		if (secure && h->id == 11)
			return NULL;
		return h->dma_heap;
	}

	if (secure) {
		if (cp == ION_FLAG_CP_PIXEL)
			return "qcom,secure-pixel";
		if (cp == ION_FLAG_CP_NON_PIXEL)
			return "qcom,secure-non-pixel";
		return NULL;
	}

	if (h->kind == KIND_SECURE)
		return NULL;

	return (flags & ION_FLAG_CACHED) ? "qcom,system" : "qcom,system-uncached";
}

static int compat_alloc(struct ion_allocation_data *data)
{
	struct dma_buf *dmabuf = NULL;
	int i, fd;

	if (data->unused || !data->len || data->len > SIZE_MAX - PAGE_SIZE)
		return -EINVAL;

	for (i = 0; i < ARRAY_SIZE(compat_heaps); i++) {
		struct dma_heap *heap;
		const char *name;

		if (!(data->heap_id_mask & BIT(compat_heaps[i].id)))
			continue;

		name = compat_dma_heap_name(&compat_heaps[i], data->flags);
		heap = name ? dma_heap_find(name) : NULL;
		if (!heap) {
			pr_warn_ratelimited("ion compat: no heap for \"%s\" flags 0x%x (%s)\n",
					    compat_heaps[i].name, data->flags, current->comm);
			continue;
		}

		dmabuf = dma_heap_buffer_alloc(heap, data->len, O_RDWR | O_CLOEXEC, 0);
		dma_heap_put(heap);
		if (!IS_ERR(dmabuf))
			break;

		pr_warn_ratelimited("ion compat: %s: %llu bytes failed: %ld\n",
				    name, data->len, PTR_ERR(dmabuf));
		dmabuf = NULL;
	}

	if (!dmabuf)
		return -ENODEV;

	fd = dma_buf_fd(dmabuf, O_CLOEXEC);
	if (fd < 0) {
		dma_buf_put(dmabuf);
		return fd;
	}
	data->fd = fd;

	return 0;
}

static int compat_query(struct ion_heap_query *query)
{
	struct ion_heap_data __user *buffer = u64_to_user_ptr(query->heaps);
	struct ion_heap_data hdata;
	u32 i;

	if (query->reserved0 || query->reserved1 || query->reserved2)
		return -EINVAL;

	if (!buffer) {
		query->cnt = ARRAY_SIZE(compat_heaps);
		return 0;
	}

	if (!query->cnt)
		return -EINVAL;

	for (i = 0; i < ARRAY_SIZE(compat_heaps) && i < query->cnt; i++) {
		memset(&hdata, 0, sizeof(hdata));
		strscpy(hdata.name, compat_heaps[i].name, sizeof(hdata.name));
		hdata.type = compat_heaps[i].type;
		hdata.heap_id = compat_heaps[i].id;
		if (copy_to_user(&buffer[i], &hdata, sizeof(hdata)))
			return -EFAULT;
	}
	query->cnt = i;

	return 0;
}

static long ion_compat_ioctl(struct file *file, unsigned int cmd, unsigned long arg)
{
	void __user *uarg = (void __user *)arg;
	union {
		struct ion_allocation_data allocation;
		struct ion_heap_query query;
		__u32 abi_version;
	} data;
	int ret;

	/* Anything else must be -ENOTTY: libion probes for the old ABI that way. */
	switch (cmd) {
	case ION_IOC_ALLOC:
		if (copy_from_user(&data.allocation, uarg, sizeof(data.allocation)))
			return -EFAULT;
		ret = compat_alloc(&data.allocation);
		break;
	case ION_IOC_HEAP_QUERY:
		if (copy_from_user(&data.query, uarg, sizeof(data.query)))
			return -EFAULT;
		ret = compat_query(&data.query);
		break;
	case ION_IOC_ABI_VERSION:
		data.abi_version = ION_ABI_VERSION_5_4;
		ret = 0;
		break;
	default:
		return -ENOTTY;
	}

	if (!ret && copy_to_user(uarg, &data, _IOC_SIZE(cmd)))
		return -EFAULT;

	return ret;
}

static const struct file_operations ion_compat_fops = {
	.owner		= THIS_MODULE,
	.unlocked_ioctl	= ion_compat_ioctl,
	.compat_ioctl	= compat_ptr_ioctl,
};

static struct miscdevice ion_compat_dev = {
	.minor	= MISC_DYNAMIC_MINOR,
	.name	= "ion",
	.fops	= &ion_compat_fops,
};
module_misc_device(ion_compat_dev);

MODULE_DESCRIPTION("/dev/ion compatibility on dma-buf heaps");
MODULE_LICENSE("GPL");
MODULE_IMPORT_NS(DMA_BUF);
