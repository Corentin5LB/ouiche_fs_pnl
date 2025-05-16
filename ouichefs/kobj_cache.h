#include <linux/fs.h>
#include <linux/kobject.h>
#include <linux/list.h>

/* 'sysfs' interface for the ouich_fs virtual file system
 * Each mounted partition of ouichefs got read-only attributes in
 * the sub-directory "/sys/ouichefs/<partition>" */
extern struct kobject *ouichefs_kobj;

/* cache list to link the superblock structure
 * with the corresponding kobject in sysfs */
extern struct list_head kobj_cache_list;

struct kobj_cache {
	struct super_block *sb;	/* superblock representing the partition */
	struct kobject *kobj;	/* sysfs interface of the partition */
	struct list_head cache;	/* list of partition's kobjects */
};


/* Instanciate a new kobject for the given partition represented by the
 * superblock 'sb' and add it to the kobject cache list of ouichefs */
struct kobj_cache *mk_partition_kobj(struct super_block *sb,
				     const char *dev_name);

/* Free and remove the kobject represented by the superblock 'sb' from
 * the kobject cache list and free its kobject */
void rm_partition_kobj(struct super_block *sb);

/* Free the entire cache */
void rm_cache(void);
