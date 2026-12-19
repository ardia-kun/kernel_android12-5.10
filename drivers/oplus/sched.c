// SPDX-License-Identifier: GPL-2.0-only
/*
 * OPLUS compatibility layer - sched_assist sysctls.
 *
 * ColorOS performance services write these on scene changes (app
 * launch, scrolling, games). The values are stored only: changing the
 * scheduler itself would require hooks that break the GKI KMI.
 */

#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/sysctl.h>

#include "oplus_compat.h"

static int sched_assist_enabled;
static int sched_assist_scene;
static int slide_boost_enabled;
static int input_boost_enabled;

static struct ctl_table oc_sched_table[] = {
	{
		.procname	= "sched_assist_enabled",
		.data		= &sched_assist_enabled,
		.maxlen		= sizeof(int),
		.mode		= 0666,
		.proc_handler	= proc_dointvec,
	},
	{
		.procname	= "sched_assist_scene",
		.data		= &sched_assist_scene,
		.maxlen		= sizeof(int),
		.mode		= 0666,
		.proc_handler	= proc_dointvec,
	},
	{
		.procname	= "slide_boost_enabled",
		.data		= &slide_boost_enabled,
		.maxlen		= sizeof(int),
		.mode		= 0666,
		.proc_handler	= proc_dointvec,
	},
	{
		.procname	= "input_boost_enabled",
		.data		= &input_boost_enabled,
		.maxlen		= sizeof(int),
		.mode		= 0666,
		.proc_handler	= proc_dointvec,
	},
	{ }
};

static int __init oc_sched_init(void)
{
	if (!register_sysctl("kernel", oc_sched_table))
		return -ENOMEM;
	return 0;
}
device_initcall(oc_sched_init);
