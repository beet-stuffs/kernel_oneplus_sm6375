/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * 5.4 subsystem_restart.h for the audio drivers. The DSPs are booted
 * through remoteproc (drivers/remoteproc/qcom_subsys_compat.c), so getting
 * a subsystem here only hands back a token.
 */
#ifndef __AUDIO_COMPAT_SUBSYSTEM_RESTART_H
#define __AUDIO_COMPAT_SUBSYSTEM_RESTART_H

#include <linux/err.h>
#include <soc/qcom/subsystem_notif.h>

static inline void *subsystem_get(const char *name)
{
	return (void *)name;
}

static inline void subsystem_put(void *subsystem)
{
}

static inline int subsystem_restart(const char *name)
{
	pr_err("%s: subsystem restart of %s is not supported\n", __func__, name);
	return -EOPNOTSUPP;
}

#endif
