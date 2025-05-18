/* SPDX-License-Identifier: GPL-2.0 */
/*
 * ouiche_fs - a simple educational filesystem for Linux
 *
 * Copyright (C) 2018 Redha Gouicem <redha.gouicem@lip6.fr>
 */
#ifndef _OUICHEFS_H
#define _OUICHEFS_H

#include <linux/fs.h>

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

struct ouichefs_file_index_block {
	uint32_t nr_slice;
	union {
		uint32_t blocks[(OUICHEFS_BLOCK_SIZE >> 2) - 1];
		slice_t  slices[(OUICHEFS_BLOCK_SIZE >> 2) - 1];
	};
};

struct ouichefs_dir_block {
	struct ouichefs_file {
		uint32_t inode;
		char filename[OUICHEFS_FILENAME_LEN];
	} files[OUICHEFS_MAX_SUBFILES];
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


/* Modification à partir d'ICI */

#define SLICE_SIZE (1 << 7)
#define NB_SLICE OUICHEFS_BLOCK_SIZE / SLICE_SIZE
#define SLICE_MAGIC 0xDEADBEEF

#define MAX_SMALL_FILE_SIZE (NB_SLICE - 1) * SLICE_SIZE

/* Structure representing the metadatas of a sliced block
 * located in the first slice of the block */
struct ouichefs_file_metadata {
	uint32_t sl_magic; /* Nombre magic, cas de corruption */
	
	uint32_t sl_bitmap; /* Champs de bits d'utilisation des slice */
	uint32_t sl_nr_free_slice; /* Number of free slices on this block */

	/* Doubly linked-list of all the sliced blocks */
	sector_t sl_next_block; /* Next sliced block */
	uint32_t sl_prev_block; /* Previous sliced block */
};

#define BH_INDEX(buffer_head) \
	((struct ouichefs_file_index_block *) (buffer_head)->b_data)
#define BH_METADATA(buffer_head) \
	((struct ouichefs_file_metadata *) (buffer_head)->b_data)
#define BH_SLICE_DATA(buffer_head, sno)		\
	&(((char *) (buffer_head)->b_data)[SLICE_SIZE * (sno)])


/* slice handler */

#define SLICE_BLOCK_MASK 0x07FFFFFF
#define SLICE_SLICE_MASK 0x1F
#define SLICE_SLICE_SHIFT 27

static inline slice_t ouichefs_to_slice(uint32_t bno, uint32_t sno)
{
	return (bno & SLICE_BLOCK_MASK) | ((sno & SLICE_SLICE_MASK) << SLICE_SLICE_SHIFT);
}

static inline uint32_t ouichefs_slice_bno(slice_t slice)
{
	return slice & SLICE_BLOCK_MASK;
}

static inline uint32_t ouichefs_slice_sno(slice_t slice)
{
	return (slice >> SLICE_SLICE_SHIFT) & SLICE_SLICE_MASK;
}

/* slice functions */
int ouichefs_file_get_slice(struct inode *inode, uint32_t slice_id, slice_t *slice_result, int create);
int ouichefs_alloc_slice(struct super_block *sb, slice_t *allocated);
int ouichefs_free_slice(struct super_block *sb, slice_t slice);
int ouichefs_small_file_to_large(struct inode *inode);
int ouichefs_large_file_to_small(struct inode *inode);

#define DISPLAY_BLOCK _IO(0x88, 'D')

#endif /* _OUICHEFS_H */
