// SPDX-License-Identifier: GPL-2.0
/*
 * ouiche_fs - a simple educational filesystem for Linux
 *
 * Copyright (C) 2018 Redha Gouicem <redha.gouicem@lip6.fr>
 *
 * modified to add slice functionalities
 *
 * Copyright (C) 2025 Guillaume Regnault <guillaume.regnault@etu.sorbonne-univesite.fr>
 * Copyright (C) 2025 Corentin Leroy-Bury <corentin.leroy-bury@etu.sorbonne-universite.fr>
 * Copyright (C) 2025 Zélie Van Der Meer <zelie.van_der_meer@etu.sorbonne-universite.fr>
 */

#define pr_fmt(fmt) "%s:%s: " fmt, KBUILD_MODNAME, __func__

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/fs.h>

#include <linux/list.h>
#include <linux/kobject.h>

#include "ouichefs.h"

/*
 * Mount a ouiche_fs partition
 */
struct dentry *ouichefs_mount(struct file_system_type *fs_type, int flags,
			      const char *dev_name, void *data)
{
	struct dentry *dentry = NULL;

	/* If the sysfs interface initialization fail, the attributes
	 * can't be read from /sys/ouichefs/<partition> and the partition
	 * is not mounted */
	 if (mk_partition_kobj(dentry->d_sb,dev_name) == NULL) {
		pr_err("sysfs interface failed for %s\n", dev_name);
		return NULL;
	}

	dentry =
		mount_bdev(fs_type, flags, dev_name, data, ouichefs_fill_super);
	if (IS_ERR(dentry))
		pr_err("'%s' mount failure\n", dev_name);
	else
		pr_info("'%s' mount success\n", dev_name);

	return dentry;
}

/*
 * Unmount a ouiche_fs partition
 */
void ouichefs_kill_sb(struct super_block *sb)
{
	rm_partition_kobj(sb);
	kill_block_super(sb);

	pr_info("unmounted disk\n");
}

static struct file_system_type ouichefs_file_system_type = {
	.owner = THIS_MODULE,
	.name = "ouichefs",
	.mount = ouichefs_mount,
	.kill_sb = ouichefs_kill_sb,
	.fs_flags = FS_REQUIRES_DEV,
	.next = NULL,
};

static int __init ouichefs_init(void)
{
	int ret;

	ret = ouichefs_init_inode_cache();
	if (ret) {
		pr_err("inode cache creation failed\n");
		goto err;
	}

	ret = register_filesystem(&ouichefs_file_system_type);
	if (ret) {
		pr_err("register_filesystem() failed\n");
		goto err_inode;
	}

	/* Initialization of the sysfs interface and the kobject list*/
	ouichefs_kobj = kobject_create_and_add("ouichefs",NULL);
	if (ouichefs_kobj == NULL) {
		/* faire la gestion d'erreur */
		pr_err("kobject_create_and_add() failed\n");
	}

	INIT_LIST_HEAD(&kobj_cache_list);

	pr_info("module loaded\n");
	return 0;

err_inode:
	ouichefs_destroy_inode_cache();
err:
	return ret;
}

static void __exit ouichefs_exit(void)
{
	int ret;

	ret = unregister_filesystem(&ouichefs_file_system_type);
	if (ret)
		pr_err("unregister_filesystem() failed\n");

	ouichefs_destroy_inode_cache();

	/* Destroy the sysfs interface and the kobject list */
	rm_cache();
	kobject_put(ouichefs_kobj);

	pr_info("module unloaded\n");
}

module_init(ouichefs_init);
module_exit(ouichefs_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Redha Gouicem, <redha.gouicem@rwth-aachen.de>");
MODULE_DESCRIPTION("ouichefs, a simple educational filesystem for Linux");
