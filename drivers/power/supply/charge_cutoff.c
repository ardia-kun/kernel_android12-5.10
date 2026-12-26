// SPDX-License-Identifier: GPL-2.0-only
/*
 * Stop charging once the battery reaches a certain level.
 *
 * The battery is watched through the power supply class. Charging is stopped
 * by limiting the charge current of the charger to zero, the same way as
 * thermal throttling does it. The charger keeps feeding the system from the
 * cable, if its hardware has a power path, while the battery rests.
 *
 * This is meant for charger drivers that are only available as prebuilt
 * modules. It does nothing unless both power supplies exist.
 *
 * /sys/module/charge_cutoff/parameters/
 *   enabled  Y or N
 *   stop     level in percent to stop charging at
 *   resume   level in percent to start charging again at
 *   active   Y while charging is stopped by this driver
 */

#define pr_fmt(fmt) "charge_cutoff: " fmt

#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/moduleparam.h>
#include <linux/mutex.h>
#include <linux/notifier.h>
#include <linux/power_supply.h>
#include <linux/string.h>
#include <linux/workqueue.h>

#include "charge_cutoff.h"

#define BATTERY_NAME	"battery"
#define NO_LIMIT	(-1)

static bool enabled = true;
static unsigned int stop_level = 100;
static unsigned int resume_level = 95;
static bool active;

/* protects active and saved_limit, and serializes access to the charger */
static DEFINE_MUTEX(cutoff_lock);
/* the limit somebody else, e.g., a cooling device, asked for */
static int saved_limit = NO_LIMIT;

static void cutoff_fn(struct work_struct *work);
static DECLARE_WORK(cutoff_work, cutoff_fn);

static bool is_charger(struct power_supply *psy)
{
	return !strcmp(psy->desc->name, CONFIG_CHARGE_CUTOFF_CHARGER);
}

static int get_prop(struct power_supply *psy, enum power_supply_property psp,
		    int *val)
{
	union power_supply_propval v = {};
	int ret = power_supply_get_property(psy, psp, &v);

	if (!ret)
		*val = v.intval;

	return ret;
}

static int set_limit(struct power_supply *psy, int limit)
{
	union power_supply_propval v = { .intval = limit };

	if (!psy->desc->set_property)
		return -ENODEV;

	/* not through power_supply_set_property(), which calls us */
	return psy->desc->set_property(psy,
			POWER_SUPPLY_PROP_CONSTANT_CHARGE_CURRENT_MAX, &v);
}

/*
 * Called for everybody who sets a property of a power supply. While charging
 * is stopped, new limits for the charge current are only remembered.
 */
bool charge_cutoff_set_property(struct power_supply *psy,
				enum power_supply_property psp,
				const union power_supply_propval *val, int *ret)
{
	if (psp != POWER_SUPPLY_PROP_CONSTANT_CHARGE_CURRENT_MAX ||
	    !is_charger(psy))
		return false;

	mutex_lock(&cutoff_lock);
	*ret = active ? 0 : psy->desc->set_property(psy, psp, val);
	if (!*ret)
		saved_limit = val->intval;
	mutex_unlock(&cutoff_lock);

	return true;
}

static void cutoff_fn(struct work_struct *work)
{
	struct power_supply *battery, *charger;
	int level, online;
	bool stop;

	battery = power_supply_get_by_name(BATTERY_NAME);
	charger = power_supply_get_by_name(CONFIG_CHARGE_CUTOFF_CHARGER);
	if (!battery || !charger)
		goto put;

	if (get_prop(battery, POWER_SUPPLY_PROP_CAPACITY, &level) ||
	    get_prop(charger, POWER_SUPPLY_PROP_ONLINE, &online))
		goto put;

	mutex_lock(&cutoff_lock);

	stop = active;
	if (!READ_ONCE(enabled) || !online)
		stop = false;
	else if (level >= READ_ONCE(stop_level))
		stop = true;
	else if (level <= min(READ_ONCE(resume_level), READ_ONCE(stop_level) - 1))
		stop = false;

	if (stop != active) {
		int ret = set_limit(charger, stop ? 0 : saved_limit);

		if (ret) {
			pr_warn_ratelimited("cannot limit the charger: %d\n", ret);
		} else {
			active = stop;
			pr_info("charging %s at %d%%\n",
				stop ? "stopped" : "allowed", level);
		}
	}

	mutex_unlock(&cutoff_lock);
put:
	if (charger)
		power_supply_put(charger);
	if (battery)
		power_supply_put(battery);
}

static int cutoff_notify(struct notifier_block *nb, unsigned long event,
			 void *data)
{
	struct power_supply *psy = data;

	if (event == PSY_EVENT_PROP_CHANGED && (READ_ONCE(enabled) || READ_ONCE(active)) &&
	    (is_charger(psy) || !strcmp(psy->desc->name, BATTERY_NAME)))
		schedule_work(&cutoff_work);

	return NOTIFY_OK;
}

static struct notifier_block cutoff_nb = {
	.notifier_call = cutoff_notify,
};

static int param_set_enabled(const char *val, const struct kernel_param *kp)
{
	int ret = param_set_bool(val, kp);

	if (!ret && system_state >= SYSTEM_RUNNING)
		schedule_work(&cutoff_work);

	return ret;
}

static int param_set_level(const char *val, const struct kernel_param *kp)
{
	unsigned int level;
	int ret = kstrtouint(val, 0, &level);

	if (ret)
		return ret;
	/* A lower level could leave the phone without charge */
	if (level < 20 || level > 100)
		return -EINVAL;

	*(unsigned int *)kp->arg = level;
	if (system_state >= SYSTEM_RUNNING)
		schedule_work(&cutoff_work);

	return 0;
}

static const struct kernel_param_ops enabled_ops = {
	.flags	= KERNEL_PARAM_OPS_FL_NOARG,
	.set	= param_set_enabled,
	.get	= param_get_bool,
};

static const struct kernel_param_ops level_ops = {
	.set	= param_set_level,
	.get	= param_get_uint,
};

module_param_cb(enabled, &enabled_ops, &enabled, 0644);
module_param_cb(stop, &level_ops, &stop_level, 0644);
module_param_cb(resume, &level_ops, &resume_level, 0644);
module_param(active, bool, 0444);

static int __init charge_cutoff_init(void)
{
	return power_supply_reg_notifier(&cutoff_nb);
}
late_initcall(charge_cutoff_init);
