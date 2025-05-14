/* METTRE DES LOCKS POUR ACCES CONCURRENTS */
#include <linux/list.h>
#include <linux/sysfs.h>

#include "kobj_cache.h"


/* defined as externvar in kobj_cache.h */
struct kobject *ouichefs_kobj;
struct list_head kobj_cache_list;


static inline struct super_block *get_sb_from_kobj(struct kobject *kobj)
{
	struct kobj_cache *cursor;
	list_for_each_entry (cursor, &kobj_cache_list, cache) {
		if (cursor->kobj == kobj)
			return cursor->sb;
	}
	return NULL;
}

static inline struct kobj_cache *get_cache_from_sb(struct super_block *sb)
{
	struct kobj_cache *cursor;
	list_for_each_entry (cursor, &kobj_cache_list, cache) {
		if (cursor->sb == sb)
			return cursor;
	}
	return NULL;
}



static ssize_t free_blocks_show(struct kobject *partition, struct kobj_attribute *attr, char *buf)
{
	struct super_block *sb = get_sb_from_kobj(partition);
	return snprintf(buf, 16, "%u\n", /* nr_free_blocks from sb */);
}

static ssize_t use_blocks_show(struct kobject *kobj, struct kobj_attribute *attr, char *buf)
{
	struct super_block *sb = get_sb_from_kobj(partition);
	return snprintf(buf, 16, "%u\n", /* (nr_blocks - nr_free_blocks) from sb */);
}

static ssize_t sliced_blocks_show(struct kobject *kobj, struct kobj_attribute *attr, char *buf)
{
	struct super_block *sb = get_sb_from_kobj(partition);
	return snprintf(buf, 16, "%u\n", nr_blocks-nr_free_blocks);
}

static ssize_t total_free_slices_show(struct kobject *kobj, struct kobj_attribute *attr, char *buf)
{
	struct super_block *sb = get_sb_from_kobj(partition);
}

static ssize_t files_show(struct kobject *kobj, struct kobj_attribute *attr, char *buf)
{
	struct super_block *sb = get_sb_from_kobj(partition);
}

static ssize_t small_files_show(struct kobject *kobj, struct kobj_attribute *attr, char *buf)
{
	struct super_block *sb = get_sb_from_kobj(partition);
}

static ssize_t total_data_size_show(struct kobject *kobj, struct kobj_attribute *attr, char *buf)
{
	struct super_block *sb = get_sb_from_kobj(partition);
}

static ssize_t total_used_size_show(struct kobject *kobj, struct kobj_attribute *attr, char *buf)
{
	struct super_block *sb = get_sb_from_kobj(partition);
}

static ssize_t efficiency_show(struct kobject *kobj, struct kobj_attribute *attr, char *buf)
{
	struct super_block *sb = get_sb_from_kobj(partition);
}




/* __ATTR(name, rights, &read(), NULL) */
/* Je crois qu'il faut que j'enregistre les ATTR en dehors
 * et que je ne mette que leurs .attr dans le tableau */
static struct attribute *attrs[] = {
	__ATTR(free_blocks,0400,free_blocks_show,NULL),
	__ATTR(use_blocks,0400,use_blocks_show,NULL),
	__ATTR(sliced_blocks,0400,sliced_blocks_show,NULL),
	__ATTR(total_free_slices,0400,total_free_slices_show,NULL),
	__ATTR(files,0400,files_show,NULL),
	__ATTR(small_files,0400,small_files_show,NULL),
	__ATTR(total_data_size,0400,total_data_size_show,NULL),
	__ATTR(total_used_size,0400,total_used_size_show,NULL),
	__ATTR(efficiency,0400,efficiency_show,NULL),
	NULL,
};
static struct attribute_group attr_grp = { .attrs = attrs, };


struct kobj_cache *mk_partition_kobj(struct super_block *sb, const char *dev_name)
{
	struct kobj_cache *kobj = kmalloc(sizeof(struct kobj_cache),GFP_KERNEL);
	if (kobj == NULL) {
		pr_err("kmalloc() failed\n");
		goto err_kmalloc;
	}

	list_add(&kobj->cache,&kobj_cache_list);
	kobj->sb = sb;

	kobj->kobj = kobject_create_and_add(dev_name,ouichfs_kobj);
	if (IS_ERR(kobj->kobj)) {
		pr_err("kobject_create_and_add() failed\n");
		goto err_create;
	}

	if (sysfs_create_group(kobj, &attr_grp)) {
		pr_err("sysfs_create_groupe() failed\n");
		goto err_group;
	}

	return kobj;

err_group:
	kobject_put(kobj);
err_create:
	list_del(&kobj->cache);
	kfree(kobj);
err_kmalloc:
	return PTR_ERR(/*indiquer valeur d'erreur*/ 1);
}


void rm_partition_cache(struct super_block *sb)
{
	struct kobj_cache *partition_kobj = get_cache_from_sb(sb);
	list_del(partition_kobj->cache);
	kobject_put(partition_kobj->kobj);
	kfree(partition_kobj);
}


/* dans l'init du module
INIT_LIST_HEAD(&kobj_cache);
ouichefs_kobj = kobject_create_and_add("ouichefs",kernel_kobj);
if (IS_ERR(ouichfs_kobj)) {
	pr_err("kobject_create_and_add() failed\n");
	goto err_sysfs;
}



kobject_put(&ouichefs_kobj);

*/
