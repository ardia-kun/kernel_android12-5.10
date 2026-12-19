// SPDX-License-Identifier: GPL-2.0-only
/*
 * Wakelock blocker
 *
 * Lets userspace name wakeup sources (kernel wakelocks) that must never
 * keep the device awake. Compatible with the sysfs interface of the
 * Boeffla wakelock blocker by Andreas Schneider, so existing apps and
 * scripts work unchanged:
 *
 *   /sys/class/misc/boeffla_wakelock_blocker/wakelock_blocker
 *       ';'-separated list of wakeup source names, e.g. "wlan_rx_wake;bt_wake"
 *   /sys/class/misc/boeffla_wakelock_blocker/version
 *
 * Clean-room implementation for Mizuno-Oplus-Kernel.
 */

#include <linux/kernel.h>
#include <linux/miscdevice.h>
#include <linux/module.h>
#include <linux/spinlock.h>
#include <linux/string.h>
#include <linux/sysfs.h>

#include "wl_blocker.h"

#define WL_BLOCKER_VERSION	"1.1.0"
#define WL_BLOCKER_LIST_MAX	1024

static char wl_list[WL_BLOCKER_LIST_MAX] = CONFIG_PM_WAKELOCK_BLOCKER_DEFAULT;
static DEFINE_RWLOCK(wl_list_lock);
static bool wl_list_empty = (sizeof(CONFIG_PM_WAKELOCK_BLOCKER_DEFAULT) <= 1);

/* Called from wakeup source paths, possibly in IRQ context. */
bool wl_blocker_should_block(const char *name)
{
	unsigned long flags;
	const char *p, *end;
	size_t len;
	bool block = false;

	if (likely(READ_ONCE(wl_list_empty)) || !name || !name[0])
		return false;

	len = strlen(name);

	read_lock_irqsave(&wl_list_lock, flags);
	for (p = wl_list; *p; p = *end ? end + 1 : end) {
		end = strchrnul(p, ';');
		if ((size_t)(end - p) == len && !strncmp(p, name, len)) {
			block = true;
			break;
		}
	}
	read_unlock_irqrestore(&wl_list_lock, flags);

	return block;
}

static ssize_t wakelock_blocker_show(struct device *dev,
				     struct device_attribute *attr, char *buf)
{
	unsigned long flags;
	ssize_t ret;

	read_lock_irqsave(&wl_list_lock, flags);
	ret = sysfs_emit(buf, "%s\n", wl_list);
	read_unlock_irqrestore(&wl_list_lock, flags);

	return ret;
}

static ssize_t wakelock_blocker_store(struct device *dev,
				      struct device_attribute *attr,
				      const char *buf, size_t count)
{
	char tmp[WL_BLOCKER_LIST_MAX];
	unsigned long flags;
	char *s;
	size_t len;

	if (count >= WL_BLOCKER_LIST_MAX)
		return -EINVAL;

	memcpy(tmp, buf, count);
	tmp[count] = '\0';

	/* Drop surrounding whitespace/newline and leading/trailing separators. */
	s = strim(tmp);
	while (*s == ';')
		s++;
	len = strlen(s);
	while (len && s[len - 1] == ';')
		s[--len] = '\0';

	write_lock_irqsave(&wl_list_lock, flags);
	strscpy(wl_list, s, sizeof(wl_list));
	WRITE_ONCE(wl_list_empty, wl_list[0] == '\0');
	write_unlock_irqrestore(&wl_list_lock, flags);

	return count;
}
static DEVICE_ATTR_RW(wakelock_blocker);

static ssize_t version_show(struct device *dev,
			    struct device_attribute *attr, char *buf)
{
	return sysfs_emit(buf, "%s\n", WL_BLOCKER_VERSION);
}
static DEVICE_ATTR_RO(version);

static struct attribute *wl_blocker_attrs[] = {
	&dev_attr_wakelock_blocker.attr,
	&dev_attr_version.attr,
	NULL,
};
ATTRIBUTE_GROUPS(wl_blocker);

static struct miscdevice wl_blocker_dev = {
	.minor	= MISC_DYNAMIC_MINOR,
	.name	= "boeffla_wakelock_blocker",
	.groups	= wl_blocker_groups,
};

static int __init wl_blocker_init(void)
{
	int ret = misc_register(&wl_blocker_dev);

	if (ret)
		pr_err("wl_blocker: misc_register failed: %d\n", ret);
	else
		pr_info("wl_blocker: version %s ready\n", WL_BLOCKER_VERSION);
	return ret;
}
device_initcall(wl_blocker_init);
