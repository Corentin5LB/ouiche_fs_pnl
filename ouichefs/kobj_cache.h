#include <linux/fs.h>
#include <linux/kobject.h>
#include <linux/list.h>

/* sysfs interface for the ouich_fs virtual file system
* each mounted partition got read-only attributes in
* the sub-directory "/sys/ouichefs/<partition>" */
extern struct kobject *ouichefs_kobj;

/* cache list to link the superblock structure
 * with the corresponding kobject in sysfs */
extern struct list_head kobj_cache_list;

struct kobj_cache {
	struct super_block *sb;
	struct kobject *kobj;
	struct list_head cache;
};

struct kobj_cache *mk_partition_kobj(struct super_block *sb,
				     const char *dev_name);
void rm_partition_cache(struct super_block *sb);
void clean_cache(void);
