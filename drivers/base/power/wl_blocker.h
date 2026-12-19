/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef _PM_WL_BLOCKER_H
#define _PM_WL_BLOCKER_H

#include <linux/types.h>

#ifdef CONFIG_PM_WAKELOCK_BLOCKER
bool wl_blocker_should_block(const char *name);
#else
static inline bool wl_blocker_should_block(const char *name) { return false; }
#endif

#endif /* _PM_WL_BLOCKER_H */
