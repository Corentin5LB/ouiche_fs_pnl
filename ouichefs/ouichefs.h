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

#ifndef _OUICHEFS_H
#define _OUICHEFS_H

#include <linux/fs.h>
#include <linux/kobject.h>
#include <linux/list.h>

#define OUICHEFS_MAGIC 0x48434957

#define OUICHEFS_SB_BLOCK_NR 0

#define OUICHEFS_BLOCK_SIZE (1 << 12) /* 4 KiB */
#define OUICHEFS_MAX_FILESIZE (1 << 22) /* 4 MiB */
#define OUICHEFS_FILENAME_LEN 28
#define OUICHEFS_MAX_SUBFILES 128

/*
 * ouiche_fs partition layout
 *
 * +---------------+
 * |  superblock   |  1 block
 * +---------------+
 * |  inode store  |  sb->nr_istore_blocks blocks
 * +---------------+
 * | ifree bitmap  |  sb->nr_ifree_blocks blocks
 * +---------------+
 * | bfree bitmap  |  sb->nr_bfree_blocks blocks
 * +---------------+
 * |    data       |
 * |      blocks   |  rest of the blocks
 * +---------------+
 *
 */

/* contains the slice number and the block number of the slice */
typedef uint32_t slice_t;

struct ouichefs_inode {
	uint32_t i_mode; /* File mode */
	uint32_t i_uid; /* Owner id */
	uint32_t i_gid; /* Group id */
	uint32_t i_size; /* Size in bytes */
	uint32_t i_ctime; /* Inode change time (sec)*/
	uint64_t i_nctime; /* Inode change time (nsec) */
	uint32_t i_atime; /* Access time (sec) */
	uint64_t i_natime; /* Access time (nsec) */
	uint32_t i_mtime; /* Modification time (sec) */
	uint64_t i_nmtime; /* Modification time (nsec) */
	uint32_t i_blocks; /* Block count */
	uint32_t i_nlink; /* Hard links count */
	uint32_t index_block; /* Block with list of blocks for this file */
};

struct ouichefs_inode_info {
	uint32_t index_block;
	struct inode vfs_inode;
};

#define OUICHEFS_INODES_PER_BLOCK \
	(OUICHEFS_BLOCK_SIZE / sizeof(struct ouichefs_inode))



/*******************************************************************************
				SUPERBLOCK
*******************************************************************************/


struct ouichefs_sb_info {
	uint32_t magic; /* Magic number */

	uint32_t nr_blocks; /* Total number of blocks (incl sb & inodes) */
	uint32_t nr_inodes; /* Total number of inodes */

	uint32_t nr_istore_blocks; /* Number of inode store blocks */
	uint32_t nr_ifree_blocks; /* Number of inode free bitmap blocks */
	uint32_t nr_bfree_blocks; /* Number of block free bitmap blocks */

	uint32_t nr_sliced_blocks; /* Total number of sliced blocks */
	
	uint32_t nr_free_inodes; /* Number of free inodes */
	uint32_t nr_free_blocks; /* Number of free blocks */
	uint64_t nr_free_slices; /* Number of free slices */

	uint32_t nr_small_files; /* Number of small files */
	uint64_t total_data_size; /* Total number of used bytes */
	
        uint32_t list_free_sliced_blocks; /* In-memory next partialy filled block */

	unsigned long *ifree_bitmap; /* In-memory free inodes bitmap */
	unsigned long *bfree_bitmap; /* In-memory free blocks bitmap */
};

#define OUICHEFS_FILE_MAX_BLOCKS (OUICHEFS_BLOCK_SIZE >> 2)
#define OUICHEFS_FILE_MAX_SLICES (OUICHEFS_BLOCK_SIZE >> 2) - 1

struct ouichefs_file_index_block {
	/* A file is either made of multiple slices or multiple blocks */
	union {
		uint32_t blocks[OUICHEFS_FILE_MAX_BLOCKS]; /* List of blocks in the file */
		struct {
			uint32_t nr_slice; /* Number of slices in the file */
			slice_t  slices[OUICHEFS_FILE_MAX_SLICES]; /* List of slices in the file */
		};
	};
};

struct ouichefs_dir_block {
	struct ouichefs_file {
		uint32_t inode; /* The file's corresponding inode */
		char filename[OUICHEFS_FILENAME_LEN]; /* The name of the file */
	} files[OUICHEFS_MAX_SUBFILES]; /* List of files in the directory */
};

/* superblock functions */
int ouichefs_fill_super(struct super_block *sb, void *data, int silent);

/* inode functions */
int ouichefs_init_inode_cache(void);
void ouichefs_destroy_inode_cache(void);
struct inode *ouichefs_iget(struct super_block *sb, unsigned long ino);

/* file functions */
extern const struct file_operations ouichefs_file_ops;
extern const struct file_operations ouichefs_dir_ops;
extern const struct address_space_operations ouichefs_aops;

/* Getters for superbock and inode */
#define OUICHEFS_SB(sb) (sb->s_fs_info)
#define OUICHEFS_INODE(inode) \
	(container_of(inode, struct ouichefs_inode_info, vfs_inode))



/*******************************************************************************
				SLICES
*******************************************************************************/


#define SLICE_SIZE (1 << 7)
#define NB_SLICE OUICHEFS_BLOCK_SIZE / SLICE_SIZE
#define SLICE_MAGIC 0xDEADBEEF
#define MAX_SMALL_FILE_SIZE (NB_SLICE - 2) * SLICE_SIZE


/* Structure representing the metadatas of a sliced block
 * which are located in the first slice of the block */
struct ouichefs_slice_metadata {
	uint32_t sl_magic; /* Magic number, in case of corruption */
	
	uint32_t sl_bitmap; /* Bitmap of used/unused slices in the block */
	uint32_t sl_nr_free_slice; /* Number of free slices on the block */

	/* Doubly linked-list of all the sliced blocks */
	uint32_t sl_next_block; /* Next sliced block */
	uint32_t sl_prev_block; /* Previous sliced block */
};


/* Masks for the helper functions */
#define SLICE_BLOCK_MASK 0x07FFFFFF
#define SLICE_SLICE_MASK 0x1F
#define SLICE_SLICE_SHIFT 27


/**
 * Helper function to create a slice
 * @bno: block number
 * @sno: slice number in the block
 *
 * @return: the encoded slice
 **/
static inline slice_t ouichefs_to_slice(uint32_t bno, uint32_t sno)
{
	return (bno & SLICE_BLOCK_MASK) | ((sno & SLICE_SLICE_MASK) << SLICE_SLICE_SHIFT);
}

/**
 * Helper function to read the block number from the slice
 * @slice: the encoded slice
 *
 * @return: the block number
 **/
static inline uint32_t ouichefs_slice_bno(slice_t slice)
{
	return slice & SLICE_BLOCK_MASK;
}

/**
 * Helper function to read the slice number from the slice
 * @slice: the encoded slice
 *
 * @return: the slice number
 **/
static inline uint32_t ouichefs_slice_sno(slice_t slice)
{
	return (slice >> SLICE_SLICE_SHIFT) & SLICE_SLICE_MASK;
}


#define RW_SLICE(slice_t) ((ouichefs_slice_sno(slice_t) + 1) * SLICE_SIZE)


/* slice functions */
int ouichefs_file_get_slice(struct inode *inode, uint32_t slice_id, slice_t *slice_result, int create);
int ouichefs_alloc_slice(struct super_block *sb, slice_t *allocated);
int ouichefs_free_slice(struct super_block *sb, slice_t slice);
int ouichefs_small_file_to_large(struct inode *inode);
int ouichefs_large_file_to_small(struct inode *inode);
/* Slice defragmentation */
int defrag_file(struct super_block *sb, struct inode *inode);
int defrag_all_files(struct super_block *sb);


/* Buffer head macro conversion */
#define BH_INDEX(buffer_head) \
	((struct ouichefs_file_index_block *) (buffer_head)->b_data)
#define BH_METADATA(buffer_head) \
	((struct ouichefs_slice_metadata *) (buffer_head)->b_data)
#define BH_SLICE_DATA(buffer_head, sno)		\
	&(((char *) (buffer_head)->b_data)[SLICE_SIZE * (sno)])


/* IO control to display all the blocks containing the slices of a file */
#define DISPLAY_BLOCK _IO(0x88, 'B')
#define DISPLAY_FILE _IO(0x88, 'F')
#define DEFRAG_FILE _IO(0x88, 'D')


/*******************************************************************************
				SYSFS INTERFACE
*******************************************************************************/


/* kobject parent in /sys/ouichefs/ of the partition kobjects */
extern struct kobject *ouichefs_kobj;

/* List of each kobject representing a ouichefs mounted partition 
 * used to get the superblock structure from the kobject and vice-versa */
extern struct list_head kobj_cache_list;

struct kobj_cache {
	struct super_block *sb;	/* superblock representing the partition */
	struct kobject *kobj;	/* sysfs interface of the partition */
	struct list_head cache;	/* list of partition's kobjects */
};

/* Instanciate a new kobject in /sys/ouichefs/ representing a 
 * partition and add it to the kobject list of ouichefs */
struct kobj_cache *mk_partition_kobj(struct super_block *sb, const char *dev_name);

/* Free and remove the kobject representing the superblock in the sysfs
 * interface from the kobject cache list. */
void rm_partition_kobj(struct super_block *sb);

/* Calls an equivalent of rm_partition_cache() on each entry of the
 * cache_list when ouichefs is unloaded from the kernel. */
void rm_cache(void);

#endif /* _OUICHEFS_H */
