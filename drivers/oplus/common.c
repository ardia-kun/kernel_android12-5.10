// SPDX-License-Identifier: GPL-2.0-only
/*
 * OPLUS compatibility layer - shared procfs helpers.
 */

#include <linux/kernel.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/uaccess.h>

#include "oplus_compat.h"

static int oc_int_show(struct seq_file *m, void *v)
{
	struct oc_int_node *n = m->private;

	seq_printf(m, "%d\n", READ_ONCE(n->val));
	return 0;
}

static int oc_int_open(struct inode *inode, struct file *file)
{
	return single_open(file, oc_int_show, PDE_DATA(inode));
}

static ssize_t oc_int_write(struct file *file, const char __user *buf,
			    size_t count, loff_t *ppos)
{
	struct oc_int_node *n = ((struct seq_file *)file->private_data)->private;
	int val, ret;

	ret = kstrtoint_from_user(buf, count, 0, &val);
	if (ret)
		return ret;

	WRITE_ONCE(n->val, val);
	return count;
}

static const struct proc_ops oc_int_ops = {
	.proc_open	= oc_int_open,
	.proc_read	= seq_read,
	.proc_lseek	= seq_lseek,
	.proc_release	= single_release,
	.proc_write	= oc_int_write,
};

static int oc_str_show(struct seq_file *m, void *v)
{
	struct oc_str_node *n = m->private;

	seq_printf(m, "%s\n", n->val);
	return 0;
}

static int oc_str_open(struct inode *inode, struct file *file)
{
	return single_open(file, oc_str_show, PDE_DATA(inode));
}

static const struct proc_ops oc_str_ops = {
	.proc_open	= oc_str_open,
	.proc_read	= seq_read,
	.proc_lseek	= seq_lseek,
	.proc_release	= single_release,
};

int oc_create_int_nodes(struct proc_dir_entry *parent,
			struct oc_int_node *nodes, int count)
{
	int i;

	for (i = 0; i < count; i++) {
		/* OPLUS vendor kernels expose these as 0666 as well. */
		if (!proc_create_data(nodes[i].name, 0666, parent,
				      &oc_int_ops, &nodes[i]))
			return -ENOMEM;
	}
	return 0;
}

int oc_create_str_nodes(struct proc_dir_entry *parent,
			struct oc_str_node *nodes, int count)
{
	int i;

	for (i = 0; i < count; i++) {
		if (!proc_create_data(nodes[i].name, 0444, parent,
				      &oc_str_ops, &nodes[i]))
			return -ENOMEM;
	}
	return 0;
}
