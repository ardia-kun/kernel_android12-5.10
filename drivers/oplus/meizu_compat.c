// SPDX-License-Identifier: GPL-2.0-only
/*
 * Compatibility nodes for Flyme (Meizu) userspace.
 *
 * Flyme reads a few files that Meizu's own modules create. This driver
 * provides the ones that have a real source on any device:
 *
 *   /sys/class/meizu/cpu_temp/temp			SoC temperature
 *   /sys/class/meizu/pcb_temp/{temp,pcb_temp}		board temperature
 *   /sys/class/meizu/charger/{battery,wired}/soh	battery health in percent
 *   /proc/mz_info/{model_name,soc_version}		from the device tree
 *   /sys/class/meizu/tp/gesture_control			see below
 *   /sys/class/meizu/main_tp/{sleep,screen_mode_node}	see below
 *
 * Temperatures use the unit of the thermal core, millidegree Celsius.
 *
 * The touch files only record what Flyme writes. They log it, return it as hex
 * and wake up poll(), so that a daemon can act on it. They do not touch the
 * panel: its driver is a prebuilt module, and the double tap gesture is
 * switched with "1" or "0" in /sys/devices/platform/common_node/gesture.
 *
 * Nothing here is made up: a read fails when its source is missing. The
 * identity files of /proc/mz_info (imei, meid, sn, psn, net_sn, socuid,
 * bl_unlock) are left out on purpose.
 */

#define pr_fmt(fmt) "meizu_compat: " fmt

#include <linux/ctype.h>
#include <linux/device.h>
#include <linux/err.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/math64.h>
#include <linux/moduleparam.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/power_supply.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/string.h>
#include <linux/uidgid.h>
#include <linux/thermal.h>

/* meizu_compat.cpu_zone= and meizu_compat.pcb_zone= pick other zones. */
static char *cpu_zone = "soc_max";
module_param(cpu_zone, charp, 0444);
MODULE_PARM_DESC(cpu_zone, "thermal zone behind cpu_temp");

static char *pcb_zone = "ap_ntc";
module_param(pcb_zone, charp, 0444);
MODULE_PARM_DESC(pcb_zone, "thermal zone behind pcb_temp");

/* --- temperatures --- */

static ssize_t mz_zone_emit(const char *zone, char *buf)
{
	struct thermal_zone_device *tz;
	int temp, ret;

	/* Looked up on every read: the vendor module may load late. */
	tz = thermal_zone_get_zone_by_name(zone);
	if (IS_ERR(tz))
		return PTR_ERR(tz);

	ret = thermal_zone_get_temp(tz, &temp);
	if (ret)
		return ret;

	return sysfs_emit(buf, "%d\n", temp);
}

static ssize_t mz_cpu_show(struct device *dev, struct device_attribute *attr,
			   char *buf)
{
	return mz_zone_emit(cpu_zone, buf);
}

static ssize_t mz_pcb_show(struct device *dev, struct device_attribute *attr,
			   char *buf)
{
	return mz_zone_emit(pcb_zone, buf);
}

static struct device_attribute mz_attr_cpu_temp =
	__ATTR(temp, 0444, mz_cpu_show, NULL);
static struct device_attribute mz_attr_pcb_temp =
	__ATTR(temp, 0444, mz_pcb_show, NULL);
static struct device_attribute mz_attr_pcb_pcb_temp =
	__ATTR(pcb_temp, 0444, mz_pcb_show, NULL);

static struct attribute *mz_cpu_attrs[] = {
	&mz_attr_cpu_temp.attr,
	NULL,
};
ATTRIBUTE_GROUPS(mz_cpu);

static struct attribute *mz_pcb_attrs[] = {
	&mz_attr_pcb_temp.attr,
	&mz_attr_pcb_pcb_temp.attr,
	NULL,
};
ATTRIBUTE_GROUPS(mz_pcb);

/* --- battery health --- */

static int mz_psy_get(struct power_supply *psy, enum power_supply_property psp)
{
	union power_supply_propval val = {};
	int ret;

	ret = power_supply_get_property(psy, psp, &val);
	return ret ? ret : val.intval;
}

static ssize_t soh_show(struct device *dev, struct device_attribute *attr,
			char *buf)
{
	struct power_supply *psy;
	int full, design;

	psy = power_supply_get_by_name("battery");
	if (!psy)
		return -ENODEV;

	full = mz_psy_get(psy, POWER_SUPPLY_PROP_CHARGE_FULL);
	design = mz_psy_get(psy, POWER_SUPPLY_PROP_CHARGE_FULL_DESIGN);
	power_supply_put(psy);

	if (full <= 0 || design <= 0)
		return -ENODATA;

	return sysfs_emit(buf, "%lld\n",
			  clamp_t(s64, div_s64((s64)full * 100, design), 0, 100));
}
static DEVICE_ATTR_RO(soh);

static struct attribute *mz_soh_attrs[] = {
	&dev_attr_soh.attr,
	NULL,
};

static const struct attribute_group mz_battery_group = {
	.name = "battery",
	.attrs = mz_soh_attrs,
};

static const struct attribute_group mz_wired_group = {
	.name = "wired",
	.attrs = mz_soh_attrs,
};

static const struct attribute_group *mz_charger_groups[] = {
	&mz_battery_group,
	&mz_wired_group,
	NULL,
};

/* --- touch settings, recorded for userspace --- */

struct mz_record {
	struct device_attribute attr;
	struct mutex lock;
	size_t len;
	u8 data[32];
};

#define to_mz_record(x) container_of(x, struct mz_record, attr)

static ssize_t mz_record_show(struct device *dev,
			      struct device_attribute *attr, char *buf)
{
	struct mz_record *rec = to_mz_record(attr);
	ssize_t ret;

	mutex_lock(&rec->lock);
	ret = sysfs_emit(buf, "%*phN\n", (int)rec->len, rec->data);
	mutex_unlock(&rec->lock);

	return ret;
}

static ssize_t mz_record_store(struct device *dev,
			       struct device_attribute *attr,
			       const char *buf, size_t count)
{
	struct mz_record *rec = to_mz_record(attr);
	size_t len = min(count, sizeof(rec->data));
	bool changed;

	mutex_lock(&rec->lock);
	changed = len != rec->len || memcmp(rec->data, buf, len);
	memcpy(rec->data, buf, len);
	rec->len = len;
	mutex_unlock(&rec->lock);

	if (changed) {
		pr_info_ratelimited("%s/%s: %zu bytes: %*ph\n", dev_name(dev),
				    attr->attr.name, count, (int)len, buf);
		sysfs_notify(&dev->kobj, NULL, attr->attr.name);
	}

	return count;
}

#define MZ_RECORD(_name)						\
	static struct mz_record mz_rec_##_name = {			\
		.attr = __ATTR(_name, 0664, mz_record_show,		\
			       mz_record_store),			\
		.lock = __MUTEX_INITIALIZER(mz_rec_##_name.lock),	\
	}

MZ_RECORD(gesture_control);
MZ_RECORD(sleep);
MZ_RECORD(screen_mode_node);

static struct attribute *mz_tp_attrs[] = {
	&mz_rec_gesture_control.attr.attr,
	NULL,
};
ATTRIBUTE_GROUPS(mz_tp);

static struct attribute *mz_main_tp_attrs[] = {
	&mz_rec_sleep.attr.attr,
	&mz_rec_screen_mode_node.attr.attr,
	NULL,
};
ATTRIBUTE_GROUPS(mz_main_tp);

/* Meizu's init gives these files to the system user, AID_SYSTEM. */
static void mz_get_ownership(struct device *dev, kuid_t *uid, kgid_t *gid)
{
	*uid = KUIDT_INIT(1000);
	*gid = KGIDT_INIT(1000);
}

/* --- /proc/mz_info --- */

static const char *mz_model;
static const char *mz_soc;

static int mz_model_show(struct seq_file *m, void *v)
{
	seq_printf(m, "%s\n", mz_model);
	return 0;
}

static int mz_soc_show(struct seq_file *m, void *v)
{
	const char *p;

	for (p = mz_soc; *p; p++)
		seq_putc(m, toupper(*p));
	seq_putc(m, '\n');
	return 0;
}

static void __init mz_info_init(void)
{
	struct proc_dir_entry *dir;
	struct property *prop;
	const char *s, *comma;

	if (of_property_read_string(of_root, "model", &mz_model))
		mz_model = NULL;

	/* The last root compatible is the SoC: "mediatek,mt6789". */
	of_property_for_each_string(of_root, "compatible", prop, s) {
		comma = strchr(s, ',');
		mz_soc = comma ? comma + 1 : s;
	}

	if (!mz_model && !mz_soc)
		return;

	dir = proc_mkdir("mz_info", NULL);
	if (!dir) {
		pr_warn("cannot create /proc/mz_info\n");
		return;
	}

	if (mz_model)
		proc_create_single("model_name", 0444, dir, mz_model_show);
	if (mz_soc)
		proc_create_single("soc_version", 0444, dir, mz_soc_show);
}

static int __init mz_compat_init(void)
{
	static const struct {
		const char *name;
		const struct attribute_group **groups;
	} devs[] = {
		{ "cpu_temp", mz_cpu_groups },
		{ "pcb_temp", mz_pcb_groups },
		{ "charger", mz_charger_groups },
		{ "tp", mz_tp_groups },
		{ "main_tp", mz_main_tp_groups },
	};
	struct device *dev;
	struct class *cls;
	int i;

	mz_info_init();

	cls = class_create(THIS_MODULE, "meizu");
	if (IS_ERR(cls))
		return PTR_ERR(cls);
	cls->get_ownership = mz_get_ownership;

	/* devt 0: plain sysfs devices, no /dev nodes. */
	for (i = 0; i < ARRAY_SIZE(devs); i++) {
		dev = device_create_with_groups(cls, NULL, 0, NULL,
						devs[i].groups, "%s",
						devs[i].name);
		if (IS_ERR(dev))
			pr_warn("cannot create %s: %ld\n", devs[i].name,
				PTR_ERR(dev));
	}

	return 0;
}
late_initcall(mz_compat_init);
