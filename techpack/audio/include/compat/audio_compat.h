/* SPDX-License-Identifier: GPL-2.0-only */
/* 5.4 kernel API names the legacy audio drivers still use; force-included. */
#ifndef __AUDIO_COMPAT_H
#define __AUDIO_COMPAT_H

#include <linux/types.h>

/* renamed in 5.9 / 5.10, same semantics */
#define snd_soc_component_read32 snd_soc_component_read
#define kzfree kfree_sensitive

/* sound/core/pcm_local.h, private to the core since 5.x */
#define PCM_RUNTIME_CHECK(sub) snd_BUG_ON(!(sub) || !(sub)->runtime)

/* 5.4 drivers/soc/qcom/secure_buffer.c; dsp/audio_compat.c */
int hyp_assign_phys(phys_addr_t addr, u64 size, u32 *source_vm_list,
		    int source_nelems, int *dest_vmids,
		    int *dest_perms, int dest_nelems);

#endif
