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
#include <linux/buffer_head.h>
#include <linux/mpage.h>
#include <linux/uio.h>

#include "ouichefs.h"
#include "bitmap.h"


/*
 * Map the buffer_head passed in argument with the iblock-th block of the file
 * represented by inode. If the requested block is not allocated and create is
 * true, allocate a new block on disk and map it.
 */
static int ouichefs_file_get_block(struct inode *inode, sector_t iblock,
				   struct buffer_head *bh_result, int create)
{
	struct super_block *sb = inode->i_sb;
	struct ouichefs_sb_info *sbi = OUICHEFS_SB(sb);
	struct ouichefs_inode_info *ci = OUICHEFS_INODE(inode);
	struct ouichefs_file_index_block *index;
	struct buffer_head *bh_index;
	int ret = 0, bno;

	/* If block number exceeds filesize, fail */
	if (iblock >= OUICHEFS_BLOCK_SIZE >> 2)
		return -EFBIG;

	/* Read index block from disk */
	bh_index = sb_bread(sb, ci->index_block);
	if (!bh_index)
		return -EIO;
	index = (struct ouichefs_file_index_block *)bh_index->b_data;

	/*
	 * Check if iblock is already allocated. If not and create is true,
	 * allocate it. Else, get the physical block number.
	 */
	if (index->blocks[iblock] == 0) {
		if (!create) {
			ret = 0;
			goto brelse_index;
		}
		bno = get_free_block(sbi);
		if (!bno) {
			ret = -ENOSPC;
			goto brelse_index;
		}
		index->blocks[iblock] = bno;
		pr_info("used block no : %d\n", bno);
		inode->i_blocks++; // Augmente le nombre de bloc
		mark_buffer_dirty(bh_index);
		sync_dirty_buffer(bh_index);
	} else {
		bno = index->blocks[iblock];
	}

	/* Map the physical block to the given buffer_head */
	map_bh(bh_result, sb, bno);

brelse_index:
	brelse(bh_index);

	return ret;
}

/*
 * Called by the page cache to read a page from the physical disk and map it in
 * memory.
 */
static void ouichefs_readahead(struct readahead_control *rac)
{
	mpage_readahead(rac, ouichefs_file_get_block);
}

/*
 * Called by the page cache to write a dirty page to the physical disk (when
 * sync is called or when memory is needed).
 */
static int ouichefs_writepage(struct page *page, struct writeback_control *wbc)
{
	return block_write_full_page(page, ouichefs_file_get_block, wbc);
}

/*
 * Called by the VFS when a write() syscall occurs on file before writing the
 * data in the page cache. This functions checks if the write will be able to
 * complete and allocates the necessary blocks through block_write_begin().
 */
static int ouichefs_write_begin(struct file *file,
				struct address_space *mapping, loff_t pos,
				unsigned int len, struct page **pagep,
				void **fsdata)
{
	struct ouichefs_sb_info *sbi = OUICHEFS_SB(file->f_inode->i_sb);
	int err;
	uint32_t nr_allocs = 0;

	/* Check if the write can be completed (enough space?) */
	if (pos + len > OUICHEFS_MAX_FILESIZE)
		return -ENOSPC;
	nr_allocs = max(pos + len, file->f_inode->i_size) / OUICHEFS_BLOCK_SIZE;
	if (nr_allocs > file->f_inode->i_blocks - 1)
		nr_allocs -= file->f_inode->i_blocks - 1;
	else
		nr_allocs = 0;
	if (nr_allocs > sbi->nr_free_blocks)
		return -ENOSPC;

	/* prepare the write */
	err = block_write_begin(mapping, pos, len, pagep,
				ouichefs_file_get_block);
	/* if this failed, reclaim newly allocated blocks */
	if (err < 0) {
		pr_err("%s:%d: newly allocated blocks reclaim not implemented yet\n",
		       __func__, __LINE__);
	}
	return err;
}

/*
 * Called by the VFS after writing data from a write() syscall to the page
 * cache. This functions updates inode metadata and truncates the file if
 * necessary.
 */
static int ouichefs_write_end(struct file *file, struct address_space *mapping,
			      loff_t pos, unsigned int len, unsigned int copied,
			      struct page *page, void *fsdata)
{
	int ret;
	struct inode *inode = file->f_inode;
	struct ouichefs_inode_info *ci = OUICHEFS_INODE(inode);
	struct super_block *sb = inode->i_sb;

	/* Complete the write() */
	ret = generic_write_end(file, mapping, pos, len, copied, page, fsdata);
	if (ret < len) {
		pr_err("%s:%d: wrote less than asked... what do I do? nothing for now...\n",
		       __func__, __LINE__);
	} else {
		uint32_t nr_blocks_old = inode->i_blocks;

		/* Update inode metadata */
		inode->i_blocks = (inode->i_size / OUICHEFS_BLOCK_SIZE) + 1;
		if ((inode->i_size % OUICHEFS_BLOCK_SIZE) != 0)
			inode->i_blocks++;
		inode->i_mtime = inode->i_ctime = current_time(inode);
		mark_inode_dirty(inode);

		/* If file is smaller than before, free unused blocks */
		if (nr_blocks_old > inode->i_blocks) {
			int i;
			struct buffer_head *bh_index;
			struct ouichefs_file_index_block *index;

			/* Free unused blocks from page cache */
			truncate_pagecache(inode, inode->i_size);

			/* Read index block to remove unused blocks */
			bh_index = sb_bread(sb, ci->index_block);
			if (!bh_index) {
				pr_err("failed truncating '%s'. we just lost %llu blocks\n",
				       file->f_path.dentry->d_name.name,
				       nr_blocks_old - inode->i_blocks);
				goto end;
			}
			index = (struct ouichefs_file_index_block *)
					bh_index->b_data;

			for (i = inode->i_blocks - 1; i < nr_blocks_old - 1;
			     i++) {
				put_block(OUICHEFS_SB(sb), index->blocks[i]);
				index->blocks[i] = 0;
			}
			mark_buffer_dirty(bh_index);
			brelse(bh_index);
		}
	}
end:
	return ret;
}

const struct address_space_operations ouichefs_aops = {
	.readahead = ouichefs_readahead,
	.writepage = ouichefs_writepage,
	.write_begin = ouichefs_write_begin,
	.write_end = ouichefs_write_end
};

static int ouichefs_open(struct inode *inode, struct file *file) {
	bool wronly = (file->f_flags & O_WRONLY) != 0;
	bool rdwr = (file->f_flags & O_RDWR) != 0;
	bool trunc = (file->f_flags & O_TRUNC) != 0;

	if ((wronly || rdwr) && trunc && (inode->i_size != 0)) {
		struct super_block *sb = inode->i_sb;
		struct ouichefs_sb_info *sbi = OUICHEFS_SB(sb);
		struct ouichefs_inode_info *ci = OUICHEFS_INODE(inode);
		struct ouichefs_file_index_block *index;
		struct buffer_head *bh_index, *bh2;
		uint32_t i;

		/* Read index block from disk */
		bh_index = sb_bread(sb, ci->index_block);
		if (!bh_index)
			return -EIO;
		index = (struct ouichefs_file_index_block *)bh_index->b_data;

		if (inode->i_blocks == 1) {
			uint32_t j;
			/* Parse slices and liberate them */
			for (i = 0, j = 0; i < OUICHEFS_FILE_MAX_SLICES && j < index->nr_slice; i++) {
				if (index->slices[i] == 0)
					continue;
				ouichefs_free_slice(sb, index->slices[i]);
				j++;
			}
		} else {
			uint32_t j;
			/* Parse blocks, clean and liberate them */
			for (i = 0, j = 0; i < OUICHEFS_FILE_MAX_BLOCKS && j < inode->i_blocks; i++) {
				if (index->blocks[i] == 0)
					continue;
				j++;
				bh2 = sb_bread(sb, index->blocks[i]);
				if (!bh2)
					continue;
				memset(bh2->b_data, 0, OUICHEFS_BLOCK_SIZE);
				mark_buffer_dirty(bh2);
				brelse(bh2);
				put_block(sbi, index->blocks[i]);
			}
		}
		inode->i_size = 0;
		inode->i_blocks = 1;

		memset(bh_index->b_data, 0, OUICHEFS_BLOCK_SIZE);
		mark_buffer_dirty(bh_index);
		sync_dirty_buffer(bh_index);
		brelse(bh_index);
	}
	
	return 0;
}


/**
 * Read function with direct IO read.
 *
 * Note : only handles files with blocks.
 **/
ssize_t ouichefs_file_read(struct file *file, char __user *buf, size_t count, loff_t *pos)
{	
	// On demande directement du disque
	size_t retval = 0;
	int err = 0;
        
	struct inode *inode = file->f_inode;

	pr_debug("pos : %lld; count %ld; file size : %lld\n\n", *pos, count, inode->i_size);

	/* Test if the pointer is out of bounds */
	if (inode->i_size <= *pos)
		return 0;

	while(retval < count && *pos < inode->i_size) {
		struct buffer_head bh_block, *bh_data;
		size_t start, nb_bytes;
		sector_t file_block_id;
		bh_block.b_blocknr = 0;

		/* Search block to read */
	        file_block_id = *pos / OUICHEFS_BLOCK_SIZE;
	        err = ouichefs_file_get_block(inode, file_block_id, &bh_block, 0);
		if (err != 0) {
			return err;
		}

		/* Copy parameters */
		start = *pos % OUICHEFS_BLOCK_SIZE;
		nb_bytes = min((size_t) (inode->i_size - *pos),
			       (size_t) min((OUICHEFS_BLOCK_SIZE - start),
					    (count - retval)));
		
		/* Check block chosen is allocated, if not put 0 in */
		if (bh_block.b_blocknr == 0) {
			nb_bytes = min((size_t) (inode->i_size - *pos),
				       (size_t) min((OUICHEFS_BLOCK_SIZE - start),
						    (count - retval)));
			char z_buf[128];
			memset(z_buf, 0, 128);
			start = *pos % OUICHEFS_BLOCK_SIZE;
			
			/* Copy to user space in small segments due to stack restrictions */
			for(int i = 0, j = 0; i < BLOCK_SIZE / 128 && j < nb_bytes; i++) {
				err |= copy_to_user(&buf[retval + j], z_buf, min((size_t) 128, (size_t) (nb_bytes - j)));
				j += 128;
			}
			
		} else {
		
			/* Read bloc from disk */
			pr_debug("b_id : %llu, b_no : %llu\n", file_block_id, bh_block.b_blocknr);
			bh_data = sb_bread(inode->i_sb, bh_block.b_blocknr);
			if (!bh_data || IS_ERR(bh_data)) {
				pr_err("Read error on disk block number %llu\n", bh_block.b_blocknr);
				return -EIO;
			}
			pr_debug("buffer size : %ld\n", bh_data->b_size);

			/* Copy to user space */
			err = copy_to_user(&buf[retval],
					   &(bh_data->b_data[start]),
					   nb_bytes);
			
			/* Free read block */
			brelse(bh_data);
		}
		pr_debug("start : %lu, count : %lu, nb_bytes : %lu"
			 ", err : %d, retval : %lu\n",
			 start, count, nb_bytes, err, retval);

		/* Copy error case */
		if (err) {
			return -ENOMEM;
		}

		/* Increment the read counter and pointer */
		retval += nb_bytes;
		*pos += nb_bytes;
		
	}
	pr_debug("total read %lu\n", retval);
	return retval;
}

/**
 * Write function with direct IO write.
 *
 * Note : only handles files with blocks.
 **/
ssize_t ouichefs_file_write(struct file *file, const char __user *buf, size_t count, loff_t *pos)
{
	size_t retval = 0;
	int err = 0;
	
	struct inode *inode = file->f_inode;

	while (retval < count) {
		struct buffer_head bh_block = {0, }, *bh_data;
		size_t start, nb_bytes;
		sector_t file_block_id;

	        /* Search block to write */
		file_block_id = *pos / OUICHEFS_BLOCK_SIZE;
	        err = ouichefs_file_get_block(inode, file_block_id, &bh_block, 1);
		if (err != 0) {
			return err;
		}

	        /* Load block from disk */
		pr_debug("b_id : %llu, b_no : %llu\n", file_block_id, bh_block.b_blocknr);
		bh_data = sb_bread(inode->i_sb, bh_block.b_blocknr);
		if (!bh_data || IS_ERR(bh_data)) {
			// gestion d'erreur TODO
			pr_err("Read error on disk block number %llu\n", bh_block.b_blocknr);
			return -EIO;
		}
		pr_debug("buffer size : %ld\n", bh_data->b_size);

		/* Copy parameters */
	        start = *pos % OUICHEFS_BLOCK_SIZE;
		nb_bytes = min((bh_data->b_size - start),
			       (count - retval));

		/* Copy from user space */
		err = copy_from_user(&(((char *) bh_data->b_data)[start]),
				     &(buf[retval]), nb_bytes);
		pr_debug("start : %lu, count : %lu, nb_bytes : %lu"
			 ", err : %d, retval : %lu\n",
			 start, count, nb_bytes, err, retval);

		/* Copy error case */
		if (err) {
			brelse(bh_data);
			return -ENOMEM;
		}

		/* Write the block on the disk */
		mark_buffer_dirty(bh_data);
		sync_dirty_buffer(bh_data);
		brelse(bh_data);

		/* Increment the written counter and pointer */
		retval += nb_bytes;
		*pos += nb_bytes;

	}
	
	/* Update the file size if necessary */
	inode->i_size = max(inode->i_size, *pos);
	
	pr_debug("total written %lu\n", retval);
	return retval;
}

ssize_t ouichefs_slice_read(struct file *file, const char __user *buf, size_t count, loff_t *pos)
{
	pr_info("pos = %llu",*pos);
	size_t retval= 0;
	int err = 0;

	struct inode *inode = file->f_inode;
	struct ouichefs_sb_info *sb_info = OUICHEFS_SB(inode->i_sb);

	while(retval < count) {
		struct buffer_head *bh_data;
		size_t start, nb_bytes;
		slice_t slice;
		sector_t file_slice_id;

	        /* Search slice to read */
		file_slice_id = *pos / SLICE_SIZE;
	        err = ouichefs_file_get_slice(inode, file_slice_id, &slice, 1);
		if (err != 0) {
			return err;
		}

		start = *pos % SLICE_SIZE;
		nb_bytes = min((size_t) (inode->i_size - *pos),
			       (size_t) min((SLICE_SIZE - start),
					    (count - retval)));

	        /* Load block from disk */
		bh_data = sb_bread(inode->i_sb, ouichefs_slice_bno(slice));
		if (!bh_data || IS_ERR(bh_data)) {
			pr_err("Read error on disk block number %u\n", ouichefs_slice_bno(slice));
			return -EIO;
		}
		pr_debug("buffer size : %ld\n", bh_data->b_size);

	        /* Copy parameters */
	        start = *pos % SLICE_SIZE;
		nb_bytes = min((SLICE_SIZE - start),
			       (count - retval));

		/* Read bloc from disk */
		pr_debug("b_id : %llu, b_no : %llu\n", file_slice_id, bh_block.b_blocknr);
		bh_data = sb_bread(inode->i_sb, bh_block.b_blocknr);
		if (!bh_data || IS_ERR(bh_data)) {
			pr_err("Read error on slice number %llu\n", bh_block.b_blocknr);
			return -EIO;
		}
		pr_debug("buffer size : %ld\n", bh_data->b_size);

		/* Copy to user space */
		err = copy_to_user(&buf[retval],
					&(bh_data->b_data[start]),
					nb_bytes);
		
		/* Copy error case */
		if (err) {
			return -ENOMEM;
		}
		
		/* Free read block */
		brelse(bh_data);

		/* Increment the written counter and pointer */
		retval += nb_bytes;
		*pos += nb_bytes;
	}
	pr_info("end pos = %llu",*pos);
	pr_debug("total read %lu\n", retval);
	return retval;
}

/**
 * Write function with direct IO write.
 *
 * Note : only handles files with slices.
 **/
ssize_t ouichefs_slice_write(struct file *file, const char __user *buf, size_t count, loff_t *pos)
{
	pr_info("pos = %llu",*pos);
	size_t retval = 0;
	int err = 0;
	
	struct inode *inode = file->f_inode;
	struct ouichefs_sb_info *sb_info = OUICHEFS_SB(inode->i_sb);

	/* Limit write to a file size of 128 bytes */
	/* if (*pos + count > 128) { */
	/* 	pr_err("TOO MUCH FOR A SMALL FILE\n"); */
	/* 	return -EFBIG; */
	/* } */

	while (retval < count) {
		struct buffer_head *bh_data;
		size_t start, nb_bytes;
		slice_t slice;
		sector_t file_slice_id;

	        /* Search slice to write */
		file_slice_id = *pos / SLICE_SIZE;
	        err = ouichefs_file_get_slice(inode, file_slice_id, &slice, 1);
		if (err != 0) {
			return err;
		}

	        /* Load block from disk */
		bh_data = sb_bread(inode->i_sb, ouichefs_slice_bno(slice));
		if (!bh_data || IS_ERR(bh_data)) {
			pr_err("Read error on disk block number %u\n", ouichefs_slice_bno(slice));
			return -EIO;
		}
		pr_debug("buffer size : %ld\n", bh_data->b_size);

	        /* Copy parameters */
	        start = *pos % SLICE_SIZE;
		nb_bytes = min((SLICE_SIZE - start),
			       (count - retval));

		/* Copy from user space */
		pr_info("SLICE NO : %u\n", ouichefs_slice_sno(slice));
		err = copy_from_user(&(((char *) bh_data->b_data)[RW_SLICE(slice) + start]),
				     &(buf[retval]), nb_bytes);
		pr_info("start : %lu, count : %lu, nb_bytes : %lu"
			 ", err : %d, retval : %lu\n",
			 start, count, nb_bytes, err, retval);

	        /* Copy error case */
		if (err) {
			brelse(bh_data);
			return -ENOMEM;
		}

	        /* Write the block on the disk */
		mark_buffer_dirty(bh_data);
		sync_dirty_buffer(bh_data);
		brelse(bh_data);

	        /* Increment the written counter and pointer */
		retval += nb_bytes;
		*pos += nb_bytes;
	}

	/* Update the file size and total data size if necessary */
	sb_info->total_data_size += (*pos > inode->i_size)?(*pos - inode->i_size):0;
	inode->i_size = max(inode->i_size, *pos);
	pr_info("end pos = %llu",*pos);
	pr_debug("total write %lu\n", retval);
	return retval;
}


/**
 * ioctl() command of request number DISPLAY_BLOCK used to display the 
 * entire blocks which contains the unique slice of a 'small' file
 * @f: pointer to the file we want to display the blocks
 *
 * @return: 0 on success
 * This function works only for files smaller than 128 bytes */
long display_block(struct file *f)
{
	struct inode *inode = f->f_inode;
	struct super_block *sb = inode->i_sb;
	struct buffer_head *bh_data;
	uint32_t bno;
	slice_t slice;
	int ret = 0;

	/* Check if the file is using the slice system */
	if (inode->i_blocks != 1) {
		pr_info("File is not using slices to store data\n");
		return -EINVAL;
	}

	ret = ouichefs_file_get_slice(inode, 0, &slice, 0);
	if (ret != 0) {
		pr_err("probleme\n");
		return ret;
	}

	bno = ouichefs_slice_bno(slice);
	bh_data = sb_bread(sb, bno);
	if (!bh_data) {
		pr_err("IO ERROR BLOCK %u\n", bno);
		ret = -EIO;
		goto brelse;
	}

	/* Print the whole block content (escape special characters)
	* 32 lines * 128 ASCII characters, 1 line = 1 slice */
	pr_info("Showing content of block number %u\n", bno);
	for (int k = 0; k < 32; k++) {
		pr_info("%128pE\n", (bh_data->b_data + (128*k)));
	}
	
	brelse(bh_data);
brelse:
	return ret;
}

/**
 * ioctl() command of request number DISPLAY_BLOCK used to display the 
 * entire blocks which contains the slices of a 'small' file
 * @f: pointer to the file we want to display the blocks
 *
 * @return: 0 on success
 * If there is two slices on the same block, the block is printed twice */
 long display_file(struct file *f)
 {
	 struct inode *inode = f->f_inode;
	 struct ouichefs_inode_info *i_info = OUICHEFS_INODE(inode);
	 struct super_block *sb = inode->i_sb;
	 struct ouichefs_file_index_block *index;
	 struct buffer_head *bh_index, *bh_data;
	 uint32_t bno;
	 int ret = 0;
 
	 /* Check if the file is using the slice system */
	 if (inode->i_blocks != 1) {
		 pr_info("File is not using slices to store data\n");
		 return -EINVAL;
	 }
 
	 /* Fetch index block from disk */
	 bh_index = sb_bread(sb, i_info->index_block);
	 if (!bh_index)
		 return -EIO;
	 index = BH_INDEX(bh_index);
 
	 pr_info("nb slices : %u\n", index->nr_slice);
	 /* Go through every slice used by the file */
	 for (int i = 0, j = 0; i < OUICHEFS_FILE_MAX_SLICES && j < index->nr_slice; i++) {
		 //pr_info("slice id : %d, slice bno : %u, slice sno %u\n", i, ouichefs_slice_bno(index->slices[i]), ouichefs_slice_sno(index->slices[i]));
		 
		 /* Check if the slice is allocated */
		 if (index->slices[i] == 0)
			 continue;
 
		 /* Get the block where the i-th slice is stored */
		 bno = ouichefs_slice_bno(index->slices[i]);
		 bh_data = sb_bread(sb, bno);
		 if (!bh_data) {
			 pr_err("IO ERROR BLOCK %u\n", bno);
			 ret = -EIO;
			 goto brelse;
		 }
 
		 /* Print the whole block content (escape special characters)
		  * 32 lines * 128 ASCII characters, 1 line = 1 slice */
		 pr_info("Showing content of block number %u\n", bno);
		 for (int k = 0; k < 32; k++) {
			 pr_info("%128pE\n", (bh_data->b_data + (128*k)));
		 }
		 
		 brelse(bh_data);
		 j++;
	 }
 
 brelse:
	 brelse(bh_index);
	 return ret;
 }


long ouichefs_ioctl(struct file *f, unsigned int nr, unsigned long arg)
{
	switch (nr) {
		case DISPLAY_BLOCK: return display_block(f);
		case DISPLAY_FILE: return display_file(f);
		default: return -1;
	}
}


const struct file_operations ouichefs_file_ops = {
	.owner = THIS_MODULE,
	.open = ouichefs_open,
	.llseek = generic_file_llseek,
	.read_iter = generic_file_read_iter,
	.write_iter = generic_file_write_iter,
	.read = ouichefs_file_read,
	//.write = ouichefs_file_write,
	.write = ouichefs_slice_write,
	.unlocked_ioctl = ouichefs_ioctl,
};

