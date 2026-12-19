// SPDX-License-Identifier: GPL-2.0-only
/*
 * OPLUS compatibility layer - /sys/class/oplus_chg.
 *
 * Battery values are read on demand from the "battery" power supply
 * that the device's own charger driver registers. If a property is not
 * available the node reads 0 instead of failing, because ColorOS
 * services do not handle read errors on these files well.
 */

#include <linux/device.h>
#include <linux/err.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/kernfs.h>
#include <linux/math64.h>
#include <linux/power_supply.h>
#include <linux/xattr.h>

#include "oplus_compat.h"

static int oc_psy_get(enum power_supply_property psp, int *out)
{
	union power_supply_propval val = {};
	struct power_supply *psy;
	int ret;

	psy = power_supply_get_by_name("battery");
	if (!psy)
		return -ENODEV;

	ret = power_supply_get_property(psy, psp, &val);
	power_supply_put(psy);
	if (ret)
		return ret;

	*out = val.intval;
	return 0;
}

static int oc_psy_get_or0(enum power_supply_property psp)
{
	int v;

	return oc_psy_get(psp, &v) ? 0 : v;
}

/* --- battery: read-only values from the power supply --- */

#define OC_PSY_RO(_name, _psp, _div)					\
static ssize_t _name##_show(struct device *dev,				\
			    struct device_attribute *attr, char *buf)	\
{									\
	return sysfs_emit(buf, "%d\n", oc_psy_get_or0(_psp) / (_div));	\
}									\
static DEVICE_ATTR_RO(_name)

OC_PSY_RO(chip_soc,		POWER_SUPPLY_PROP_CAPACITY,		1);
OC_PSY_RO(battery_cc,		POWER_SUPPLY_PROP_CYCLE_COUNT,		1);
OC_PSY_RO(battery_fcc,		POWER_SUPPLY_PROP_CHARGE_FULL,		1000);
OC_PSY_RO(battery_rm,		POWER_SUPPLY_PROP_CHARGE_COUNTER,	1000);
OC_PSY_RO(design_capacity,	POWER_SUPPLY_PROP_CHARGE_FULL_DESIGN,	1000);
OC_PSY_RO(battery_temp,		POWER_SUPPLY_PROP_TEMP,			1);
OC_PSY_RO(vbat_mv,		POWER_SUPPLY_PROP_VOLTAGE_NOW,		1000);
OC_PSY_RO(ibat_ma,		POWER_SUPPLY_PROP_CURRENT_NOW,		1000);

static ssize_t battery_soh_show(struct device *dev,
				struct device_attribute *attr, char *buf)
{
	int full = oc_psy_get_or0(POWER_SUPPLY_PROP_CHARGE_FULL);
	int design = oc_psy_get_or0(POWER_SUPPLY_PROP_CHARGE_FULL_DESIGN);
	int soh = 100;

	if (full > 0 && design > 0)
		soh = clamp_t(s64, div_s64((s64)full * 100, design), 0, 100);

	return sysfs_emit(buf, "%d\n", soh);
}
static DEVICE_ATTR_RO(battery_soh);

/* --- stored switches (battery and usb) --- */

struct oc_chg_attr {
	struct device_attribute attr;
	int val;
};

static ssize_t oc_chg_show(struct device *dev,
			   struct device_attribute *attr, char *buf)
{
	struct oc_chg_attr *a = container_of(attr, struct oc_chg_attr, attr);

	return sysfs_emit(buf, "%d\n", READ_ONCE(a->val));
}

static ssize_t oc_chg_store(struct device *dev,
			    struct device_attribute *attr,
			    const char *buf, size_t count)
{
	struct oc_chg_attr *a = container_of(attr, struct oc_chg_attr, attr);
	int val, ret;

	ret = kstrtoint(buf, 0, &val);
	if (ret)
		return ret;

	WRITE_ONCE(a->val, val);
	return count;
}

#define OC_CHG_SW(_name, _mode, _def)					\
	static struct oc_chg_attr oc_chg_##_name = {			\
		.attr = __ATTR(_name, _mode, oc_chg_show, oc_chg_store), \
		.val = _def,						\
	}

OC_CHG_SW(mmi_charging_enable,	0664, 1);
OC_CHG_SW(cool_down,		0664, 0);
OC_CHG_SW(battery_notify_code,	0444, 0);
OC_CHG_SW(fast_chg_type,	0444, 0);
OC_CHG_SW(otg_switch,		0664, 0);
OC_CHG_SW(typec_cc_orientation,	0444, 0);

static struct attribute *oc_battery_attrs[] = {
	&dev_attr_chip_soc.attr,
	&dev_attr_battery_cc.attr,
	&dev_attr_battery_fcc.attr,
	&dev_attr_battery_rm.attr,
	&dev_attr_design_capacity.attr,
	&dev_attr_battery_temp.attr,
	&dev_attr_vbat_mv.attr,
	&dev_attr_ibat_ma.attr,
	&dev_attr_battery_soh.attr,
	&oc_chg_mmi_charging_enable.attr.attr,
	&oc_chg_cool_down.attr.attr,
	&oc_chg_battery_notify_code.attr.attr,
	&oc_chg_fast_chg_type.attr.attr,
	NULL,
};
ATTRIBUTE_GROUPS(oc_battery);

static struct attribute *oc_usb_attrs[] = {
	&oc_chg_otg_switch.attr.attr,
	&oc_chg_typec_cc_orientation.attr.attr,
	NULL,
};
ATTRIBUTE_GROUPS(oc_usb);

/*
 * SELinux labels sysfs files by path (genfscon). /sys/devices/virtual/oplus_chg
 * is unknown to ROM policies, so the files end up as plain "sysfs" and the
 * ROM's charger HAL is denied. SELinux honours a security.selinux xattr on
 * sysfs nodes, so give the files a type the HAL may read.
 */
static void oc_chg_seclabel(struct device *dev, const struct attribute_group **groups)
{
	const char *ctx = CONFIG_OPLUS_COMPAT_CHG_SECLABEL;
	const struct attribute_group **g;
	struct attribute **a;

	if (!ctx[0] || !dev->kobj.sd)
		return;

	for (g = groups; *g; g++) {
		for (a = (*g)->attrs; *a; a++) {
			struct kernfs_node *kn;

			kn = kernfs_find_and_get(dev->kobj.sd, (*a)->name);
			if (!kn)
				continue;
			if (kernfs_xattr_set(kn, XATTR_NAME_SELINUX, ctx,
					     strlen(ctx) + 1, 0))
				pr_warn(OC_TAG "cannot label %s\n", (*a)->name);
			kernfs_put(kn);
		}
	}
}

static int __init oc_chg_init(void)
{
	struct device *battery, *usb;
	struct class *cls;
	int ret;

	cls = class_create(THIS_MODULE, "oplus_chg");
	if (IS_ERR(cls))
		return PTR_ERR(cls);

	/* devt 0: plain sysfs devices, no /dev nodes. */
	battery = device_create_with_groups(cls, NULL, 0, NULL,
					    oc_battery_groups, "battery");
	if (IS_ERR(battery)) {
		ret = PTR_ERR(battery);
		goto err_class;
	}

	usb = device_create_with_groups(cls, NULL, 0, NULL,
					oc_usb_groups, "usb");
	if (IS_ERR(usb)) {
		ret = PTR_ERR(usb);
		goto err_battery;
	}

	oc_chg_seclabel(battery, oc_battery_groups);
	oc_chg_seclabel(usb, oc_usb_groups);

	return 0;

err_battery:
	device_unregister(battery);
err_class:
	class_destroy(cls);
	return ret;
}
/* After the device's own charger driver has had a chance to probe. */
late_initcall(oc_chg_init);
