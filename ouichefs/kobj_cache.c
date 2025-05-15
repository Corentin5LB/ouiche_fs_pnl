/* METTRE DES LOCKS POUR ACCES CONCURRENTS */
#include <linux/list.h>
#include <linux/sysfs.h>

#include "ouichefs.h"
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
	sector_t first_sliced_block = sb_info->s_free_sliced_blocks;
	//sector_t next_sliced_block = first_sliced_block;

	if (first_sliced_block == 0)
		return snprintf(buf, 2, "0\n");

	uint32_t count = 0;
	/*
	struct ouichefs_file_metadata sliced_info;
	do {
		count++;
		// recuperer le contenu du block de numero next_sliced_block 
		// et mettre la premiere slice dans sliced_info
		next_sliced_block = sliced_info->sl_next_block;
	} while (next_sliced_block != first_sliced_block); */
	
	return snprintf(buf, 16, "%u\n", count);
}

static ssize_t total_free_slices_show(struct kobject *partition,
				      struct kobj_attribute *attr, char *buf)
{
	struct ouichefs_sb_info *sb_info = OUICHEFS_SB(get_sb_from_kobj(partition));
	sector_t first_sliced_block = sb_info->s_free_sliced_blocks;
	//sector_t next_sliced_block = first_sliced_block;

	if (first_sliced_block == 0)
		return snprintf(buf, 2, "0\n");

	uint32_t count = 0;
	/*
	struct ouichefs_file_metadata sliced_info;
	do {
		count += sliced_info->sl_nr_free_slice;
		// recuperer le contenu du block de numero next_sliced_block 
		// et mettre la premiere slice dans sliced_info
		next_sliced_block = sliced_info->sl_next_block;
	} while (next_sliced_block != first_sliced_block); */
	
	return snprintf(buf, 16, "%u\n", count);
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
	sector_t first_sliced_block = sb_info->s_free_sliced_blocks;
	//sector_t next_sliced_block = first_sliced_block;

	if (first_sliced_block == 0)
		return snprintf(buf, 2, "0\n");

	uint32_t count = 0;
	/*
	struct ouichefs_file_metadata sliced_info;
	do {
		count += (31 - sliced_info->sl_nr_free_slice);
		// recuperer le contenu du block de numero next_sliced_block 
		// et mettre la premiere slice dans sliced_info
		next_sliced_block = sliced_info->sl_next_block;
	} while (next_sliced_block != first_sliced_block); */
	
	return snprintf(buf, 16, "%u\n", count);
}

static ssize_t total_data_size_show(struct kobject *partition,
				    struct kobj_attribute *attr, char *buf)
{
	/* Ici il faut que je recup toutes les struct inode du fs */
	return snprintf(buf, 32,"TOTAL_DATA_SIZE_SHOW");
}

static ssize_t total_used_size_show(struct kobject *partition,
				    struct kobj_attribute *attr, char *buf)
{
	/* Ici il faut que je recup toutes les struct inode du fs */
	return snprintf(buf, 32,"TOTAL_USED_SIZE_SHOW");
}

static ssize_t efficiency_show(struct kobject *partition,
			       struct kobj_attribute *attr, char *buf)
{
	/* Ici il faut que je recup toutes les struct inode du fs */
	return snprintf(buf, 32,"EFFICIENCY");
	// correspond a total_used*100 / total_data_size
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


/* Create a new kobject in /sys/ouichefs/ linked to the partition
 * represented by the superblock sb and stored in the cache */
struct kobj_cache *mk_partition_kobj(struct super_block *sb,
				     const char *dev_name)
{
	/* Creation of the cache object */
	struct kobj_cache *kobj_cache_entry = kmalloc(sizeof(struct kobj_cache),GFP_KERNEL);
	if (kobj_cache_entry == NULL) {
		pr_err("kmalloc() failed\n");
		goto err_kmalloc;
	}

	list_add(&kobj_cache_entry->cache,&kobj_cache_list);
	kobj_cache_entry->sb = sb;

	/* Creation of the /sys/ouichefs/<partition> directory and
	 * sub_files defined in attr_grp */
	 kobj_cache_entry->kobj = kobject_create_and_add(dev_name,ouichefs_kobj);
	if (IS_ERR(kobj_cache_entry->kobj)) {
		pr_err("kobject_create_and_add() failed\n");
		goto err_create;
	}
	if (sysfs_create_group(kobj_cache_entry->kobj, &attr_grp)) {
		pr_err("sysfs_create_groupe() failed\n");
		goto err_group;
	}

	return kobj_cache_entry;

err_group:
	kobject_put(kobj_cache_entry->kobj);
err_create:
	list_del(&kobj_cache_entry->cache);
	kfree(kobj_cache_entry);
err_kmalloc:
	/* Peut-etre faire une gestion plus fine d'erreurs
	 * avec differents codes de retour */
	return ERR_PTR(-1);
}


/* Destroy the /sys/ouichefs/<partition> kobject and
 * remove it from the cache 
 * DOES NOT FREE THE SUPERBLOCK */
void rm_partition_kobj(struct super_block *sb)
{
	struct kobj_cache *partition_kobj = get_cache_from_sb(sb);
	kobject_put(partition_kobj->kobj);
	list_del(&partition_kobj->cache);
	kfree(partition_kobj);
}

/* Calls an equivalent of rm_partition_cache on each
 * entry of the cache_list when the ouichefs vfs is
 * unloaded */
void rm_cache()
{
	struct kobj_cache *cursor, *temp;
	list_for_each_entry_safe (cursor, temp, &kobj_cache_list, cache) {
		list_del(&cursor->cache);
		kobject_put(cursor->kobj);
		kfree(cursor);
	}
}