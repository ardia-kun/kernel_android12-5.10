// SPDX-License-Identifier: GPL-2.0-only
/*
 * OPLUS compatibility layer - /proc/oplusVersion project info.
 *
 * Values can be overridden on the kernel command line:
 *   oplus_compat.prj_name=22021 oplus_compat.pcb_version=4
 *   oplus_compat.operator_name=0
 */

#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/moduleparam.h>
#include <linux/proc_fs.h>

#include "oplus_compat.h"

static char *prj_name = CONFIG_OPLUS_COMPAT_PRJ_NAME;
module_param(prj_name, charp, 0444);
MODULE_PARM_DESC(prj_name, "Value of /proc/oplusVersion/prjName");

static char *pcb_version = CONFIG_OPLUS_COMPAT_PCB_VERSION;
module_param(pcb_version, charp, 0444);
MODULE_PARM_DESC(pcb_version, "Value of /proc/oplusVersion/pcbVersion");

static char *operator_name = CONFIG_OPLUS_COMPAT_OPERATOR_NAME;
module_param(operator_name, charp, 0444);
MODULE_PARM_DESC(operator_name, "Value of /proc/oplusVersion/operatorName");

static struct oc_str_node project_nodes[] = {
	{ .name = "prjName" },
	{ .name = "pcbVersion" },
	{ .name = "operatorName" },
	{ .name = "modemType",		.val = "0" },
	{ .name = "RFType",		.val = "0" },
	{ .name = "kboard",		.val = "0" },
	{ .name = "serialID",		.val = "0x00000000" },
	{ .name = "ocp",		.val = "0" },
};

static int __init oc_project_init(void)
{
	struct proc_dir_entry *dir;
	int ret;

	/* Command line parameters are parsed before initcalls run. */
	project_nodes[0].val = prj_name;
	project_nodes[1].val = pcb_version;
	project_nodes[2].val = operator_name;

	dir = proc_mkdir("oplusVersion", NULL);
	if (!dir)
		return -ENOMEM;

	ret = oc_create_str_nodes(dir, project_nodes,
				  ARRAY_SIZE(project_nodes));
	if (ret) {
		proc_remove(dir);
		return ret;
	}

	/* Older OPPO userspace still looks for the old name. */
	proc_symlink("oppoVersion", NULL, "oplusVersion");

	pr_info(OC_TAG "project %s ready\n", prj_name);
	return 0;
}
device_initcall(oc_project_init);
