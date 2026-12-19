/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef _OPLUS_COMPAT_H
#define _OPLUS_COMPAT_H

#include <linux/proc_fs.h>
#include <linux/types.h>

#define OC_TAG "oplus_compat: "

/* A procfs file holding one integer that userspace may read and write. */
struct oc_int_node {
	const char *name;
	int val;
};

/* A procfs file holding one read-only string. */
struct oc_str_node {
	const char *name;
	const char *val;
};

int oc_create_int_nodes(struct proc_dir_entry *parent,
			struct oc_int_node *nodes, int count);
int oc_create_str_nodes(struct proc_dir_entry *parent,
			struct oc_str_node *nodes, int count);

#endif /* _OPLUS_COMPAT_H */
