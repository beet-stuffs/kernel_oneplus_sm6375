// SPDX-License-Identifier: GPL-2.0-only
/* 5.4 kernel helpers the legacy audio drivers use, not present in 6.1. */

#include <linux/module.h>
#include <linux/scatterlist.h>
#include <soc/qcom/secure_buffer.h>

/* as in 5.4: assign one physically contiguous range */
int hyp_assign_phys(phys_addr_t addr, u64 size, u32 *source_vm_list,
		    int source_nelems, int *dest_vmids,
		    int *dest_perms, int dest_nelems)
{
	struct sg_table table;
	int ret;

	ret = sg_alloc_table(&table, 1, GFP_KERNEL);
	if (ret)
		return ret;

	sg_set_page(table.sgl, phys_to_page(addr), size, 0);

	ret = hyp_assign_table(&table, source_vm_list, source_nelems,
			       dest_vmids, dest_perms, dest_nelems);

	sg_free_table(&table);
	return ret;
}
EXPORT_SYMBOL(hyp_assign_phys);

MODULE_LICENSE("GPL");
