// SPDX-License-Identifier: GPL-2.0-only
/*
 * OPLUS compatibility layer - /sys/kernel/oplus_display switches.
 *
 * Values are stored only; the real panel driver is not touched.
 */

#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/kobject.h>
#include <linux/sysfs.h>

#include "oplus_compat.h"

struct oc_disp_attr {
	struct kobj_attribute attr;
	int val;
};

static ssize_t oc_disp_show(struct kobject *kobj,
			    struct kobj_attribute *attr, char *buf)
{
	struct oc_disp_attr *a = container_of(attr, struct oc_disp_attr, attr);

	return sysfs_emit(buf, "%d\n", READ_ONCE(a->val));
}

static ssize_t oc_disp_store(struct kobject *kobj,
			     struct kobj_attribute *attr,
			     const char *buf, size_t count)
{
	struct oc_disp_attr *a = container_of(attr, struct oc_disp_attr, attr);
	int val, ret;

	ret = kstrtoint(buf, 0, &val);
	if (ret)
		return ret;

	WRITE_ONCE(a->val, val);
	return count;
}

#define OC_DISP_ATTR(_name, _def)					\
	static struct oc_disp_attr oc_disp_##_name = {			\
		.attr = __ATTR(_name, 0664, oc_disp_show, oc_disp_store), \
		.val = _def,						\
	}

OC_DISP_ATTR(hbm, 0);
OC_DISP_ATTR(seed, 0);
OC_DISP_ATTR(cabc, 0);
OC_DISP_ATTR(dimlayer_hbm, 0);
OC_DISP_ATTR(dimlayer_bl_en, 0);
OC_DISP_ATTR(dynamic_osc_clock, 0);
OC_DISP_ATTR(panel_id, 0);
OC_DISP_ATTR(max_brightness, 2047);

static struct attribute *oc_disp_attrs[] = {
	&oc_disp_hbm.attr.attr,
	&oc_disp_seed.attr.attr,
	&oc_disp_cabc.attr.attr,
	&oc_disp_dimlayer_hbm.attr.attr,
	&oc_disp_dimlayer_bl_en.attr.attr,
	&oc_disp_dynamic_osc_clock.attr.attr,
	&oc_disp_panel_id.attr.attr,
	&oc_disp_max_brightness.attr.attr,
	NULL,
};

static const struct attribute_group oc_disp_group = {
	.attrs = oc_disp_attrs,
};

static int __init oc_display_init(void)
{
	struct kobject *kobj;
	int ret;

	kobj = kobject_create_and_add("oplus_display", kernel_kobj);
	if (!kobj)
		return -ENOMEM;

	ret = sysfs_create_group(kobj, &oc_disp_group);
	if (ret)
		kobject_put(kobj);
	return ret;
}
device_initcall(oc_display_init);
