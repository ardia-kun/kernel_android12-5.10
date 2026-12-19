// SPDX-License-Identifier: GPL-2.0-only
/*
 * OPLUS compatibility layer - /proc/touchpanel switches.
 *
 * ColorOS writes these when entering games, rotating the screen or
 * toggling gestures. On non-OPLUS touch controllers they have no
 * hardware effect; they exist so the writes succeed.
 */

#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/proc_fs.h>

#include "oplus_compat.h"

static struct oc_int_node tp_nodes[] = {
	{ .name = "game_switch_enable" },
	{ .name = "oplus_tp_limit_enable" },
	{ .name = "oplus_tp_direction" },
	{ .name = "double_tap_enable" },
	{ .name = "gesture_enable" },
	{ .name = "fd_enable" },
	{ .name = "fp_enable" },
	{ .name = "touch_hold" },
	{ .name = "smooth_level" },
	{ .name = "sensitive_level" },
};

static int __init oc_touchpanel_init(void)
{
	struct proc_dir_entry *dir;
	int ret;

	dir = proc_mkdir("touchpanel", NULL);
	if (!dir)
		return -ENOMEM;

	ret = oc_create_int_nodes(dir, tp_nodes, ARRAY_SIZE(tp_nodes));
	if (ret)
		proc_remove(dir);
	return ret;
}
device_initcall(oc_touchpanel_init);
