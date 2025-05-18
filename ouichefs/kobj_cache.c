/* METTRE DES LOCKS POUR ACCES CONCURRENTS */
#include <linux/buffer_head.h>
#include <linux/list.h>
#include <linux/sysfs.h>

#include "ouichefs.h"


/* defined as externvar in kobj_cache.h */
struct kobject *ouichefs_kobj;
struct list_head kobj_cache_list;


/* Returns the superblock linked to the given kobject from the cache */
static inline struct super_block *get_sb_from_kobj(struct kobject *kobj)
{
	struct kobj_cache *cursor;
	list_for_each_entry (cursor, &kobj_cache_list, cache) {
		if (cursor->kobj == kobj)
			return cursor->sb;
	}
	return NULL;
}

/* Returns the cache structure linked to the given superblock from the cache */
static inline struct kobj_cache *get_cache_from_sb(struct super_block *sb)
{
	struct kobj_cache *cursor;
	list_for_each_entry (cursor, &kobj_cache_list, cache) {
		if (cursor->sb == sb)
			return cursor;
	}
	return NULL;
}


/* The following functions are used to show the attributes of the sysfs
 * interface with :
 *	free_blocks : number of free blocks
 *	used_blocks : number of used blocks (sliced or not)
 *	sliced_blocks : number of partially filled blocks
 *	total_free_slices : total number of free slices (from sliced blocks)
 *	files : total number of files
 *	small_files : total number of files smaller than 128 bytes
 *	total_data_size : sum of data size in the vfs (in bytes)
 *	total_used_size : sum of used block size (in bytes)
 *	efficiency : ratio % between total_data_size and total_used_size */


static ssize_t free_blocks_show(struct kobject *partition,
				struct kobj_attribute *attr, char *buf)
{
	struct ouichefs_sb_info *sb_info = OUICHEFS_SB(get_sb_from_kobj(partition));
	return snprintf(buf, 16, "%u\n", sb_info->nr_free_blocks);
}

static ssize_t use_blocks_show(struct kobject *partition,
			       struct kobj_attribute *attr, char *buf)
{
	struct ouichefs_sb_info *sb_info = OUICHEFS_SB(get_sb_from_kobj(partition));
	return snprintf(buf, 16, "%u\n", sb_info->nr_blocks -
					 sb_info->nr_free_blocks);
}

static ssize_t sliced_blocks_show(struct kobject *partition,
				  struct kobj_attribute *attr, char *buf)
{
	struct ouichefs_sb_info *sb_info = OUICHEFS_SB(get_sb_from_kobj(partition));
	return snprintf(buf, 16, "%u\n", sb_info->nr_sliced_blocks);
}

static ssize_t total_free_slices_show(struct kobject *partition,
				      struct kobj_attribute *attr, char *buf)
{
	struct ouichefs_sb_info *sb_info = OUICHEFS_SB(get_sb_from_kobj(partition));
	return snprintf(buf, 16, "%llu\n", sb_info->nr_free_slices);
}

static ssize_t files_show(struct kobject *partition,
			  struct kobj_attribute *attr, char *buf)
{
	struct ouichefs_sb_info *sb_info = OUICHEFS_SB(get_sb_from_kobj(partition));
	return snprintf(buf, 16, "%u\n", sb_info->nr_inodes -
					 sb_info->nr_free_inodes);
}

static ssize_t small_files_show(struct kobject *partition,
				struct kobj_attribute *attr, char *buf)
{
	struct ouichefs_sb_info *sb_info = OUICHEFS_SB(get_sb_from_kobj(partition));
	return snprintf(buf, 16, "%u\n",sb_info->nr_small_files);
}

static ssize_t total_data_size_show(struct kobject *partition,
				    struct kobj_attribute *attr, char *buf)
{
	struct ouichefs_sb_info *sb_info = OUICHEFS_SB(get_sb_from_kobj(partition));
	return snprintf(buf, 32, "%llu\n",sb_info->total_data_size);
}

static ssize_t total_used_size_show(struct kobject *partition,
				    struct kobj_attribute *attr, char *buf)
{
	struct ouichefs_sb_info *sb_info = OUICHEFS_SB(get_sb_from_kobj(partition));
	uint64_t used_size = ((sb_info->nr_blocks - sb_info->nr_free_blocks) * OUICHEFS_BLOCK_SIZE)
			     - (sb_info->nr_free_slices * SLICE_SIZE);
	return snprintf(buf, 32,"%llu\n",used_size);
}

static ssize_t efficiency_show(struct kobject *partition,
			       struct kobj_attribute *attr, char *buf)
{
	struct ouichefs_sb_info *sb_info = OUICHEFS_SB(get_sb_from_kobj(partition));
	uint64_t used_size = ((sb_info->nr_blocks - sb_info->nr_free_blocks) * OUICHEFS_BLOCK_SIZE)
			     - (sb_info->nr_free_slices * SLICE_SIZE);
	uint64_t efficiency = (sb_info->total_data_size * 10000) / used_size;
	return snprintf(buf, 32,"%llu.%llu\n",efficiency/100,efficiency%100);
}


/* __ATTR(name, rights, &read(), NULL) */

/* verifier si on peut pas simplifier plutot que de faire 2 fois des trucs la */
static struct kobj_attribute
	free_blocks = __ATTR(free_blocks,0400,free_blocks_show,NULL),
	use_blocks = __ATTR(use_blocks,0400,use_blocks_show,NULL),
	sliced_blocks = __ATTR(sliced_blocks,0400,sliced_blocks_show,NULL),
	total_free_slices = __ATTR(total_free_slices,0400,
				   total_free_slices_show,NULL),
	files = __ATTR(files,0400,files_show,NULL),
	small_files = __ATTR(small_files,0400,small_files_show,NULL),
	total_data_size = __ATTR(total_data_size,0400,
				 total_data_size_show,NULL),
	total_used_size = __ATTR(total_used_size,0400,
				 total_used_size_show,NULL),
	efficiency = __ATTR(efficiency,0400,efficiency_show,NULL);

static struct attribute *attrs[] = {
	&free_blocks.attr,
	&use_blocks.attr,
	&sliced_blocks.attr,
	&total_free_slices.attr,
	&files.attr,
	&small_files.attr,
	&total_data_size.attr,
	&total_used_size.attr,
	&efficiency.attr,
	NULL,
};
static struct attribute_group attr_grp = { .attrs = attrs, };


/**
 * Instanciate a new kobject in /sys/ouichefs/ representing a 
 * partition and add it to the kobject list of ouichefs
 * @sb : pointer to the super_block of the partition
 * @dev_name : name of the partition
 
 * @return : kobj_cache containing the newly allocated kobject */
struct kobj_cache *mk_partition_kobj(struct super_block *sb,
				     const char *dev_name)
{
	int err = -ENOMEM;
	/* Creation of the cache object */
	struct kobj_cache *kobj_cache_entry = kmalloc(sizeof(struct kobj_cache),GFP_KERNEL);
	if (kobj_cache_entry == NULL) {
		pr_err("kmalloc() failed\n");
		goto err_kmalloc;
	}

	/* Creation of the /sys/ouichefs/<partition> directory and
	 * sub files defined in attr_grp */
	kobj_cache_entry->kobj = kobject_create_and_add(dev_name,ouichefs_kobj);
	if (kobj_cache_entry->kobj == NULL) {
		pr_err("kobject_create_and_add() failed\n");
		goto err_create;
	}
	err = sysfs_create_group(kobj_cache_entry->kobj, &attr_grp);
	if (err != 0) {
		pr_err("sysfs_create_groupe() failed\n");
		goto err_group;
	}

	kobj_cache_entry->sb = sb;
	list_add(&kobj_cache_entry->cache,&kobj_cache_list);
	return kobj_cache_entry;

err_group:
	kobject_put(kobj_cache_entry->kobj);
err_create:
	kfree(kobj_cache_entry);
err_kmalloc:
	return ERR_PTR(err);
}


/**
 * Free and remove the kobject representing the superblock in the sysfs
 * interface from the kobject cache list.
 * @sb : pointer to the super_block
 *
 * Note : does not have any side-effect on the superblock */
void rm_partition_kobj(struct super_block *sb)
{
	struct kobj_cache *partition_kobj = get_cache_from_sb(sb);
	if (partition_kobj == NULL) {
		pr_err("kobject not found !\n");
		return;
	}
	kobject_put(partition_kobj->kobj);
	list_del(&partition_kobj->cache);
	kfree(partition_kobj);
}

/**
 * Calls an equivalent of rm_partition_cache() on each entry of the
 * cache_list when ouichefs is unloaded from the kernel. */
void rm_cache()
{
	struct kobj_cache *cursor, *temp;
	list_for_each_entry_safe (cursor, temp, &kobj_cache_list, cache) {
		list_del(&cursor->cache);
		kobject_put(cursor->kobj);
		kfree(cursor);
	}
}
