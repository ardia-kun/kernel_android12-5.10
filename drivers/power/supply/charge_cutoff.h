/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __CHARGE_CUTOFF_H
#define __CHARGE_CUTOFF_H

#include <linux/power_supply.h>

#ifdef CONFIG_CHARGE_CUTOFF
bool charge_cutoff_set_property(struct power_supply *psy,
				enum power_supply_property psp,
				const union power_supply_propval *val, int *ret);
#else
static inline bool charge_cutoff_set_property(struct power_supply *psy,
				enum power_supply_property psp,
				const union power_supply_propval *val, int *ret)
{
	return false;
}
#endif

#endif
