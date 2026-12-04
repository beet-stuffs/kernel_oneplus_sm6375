/* SPDX-License-Identifier: GPL-2.0-only */
/* The one 5.4 soc/qcom/pm.h helper the audio drivers use. */
#ifndef __AUDIO_COMPAT_QCOM_PM_H
#define __AUDIO_COMPAT_QCOM_PM_H

#include <linux/types.h>

/* 5.4 lpm-levels.c returned a fixed 10 us */
static inline s32 msm_cpuidle_get_deep_idle_latency(void)
{
	return 10;
}

#endif
