// SPDX-License-Identifier: GPL-2.0
/*
 * ouiche_fs - a simple educational filesystem for Linux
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


/**
 * Get the slice number of the i-th slice of a file
 * @inode: pointer to the file's inode structure
 * @slice_id: index of the wanted slice within the file
 * @slice_result: pointer to result, contains the slice number
 *		  when the function returns (0 on failure)
 * @create: if the slice is not allocated, 1 = create, 0 = don't create
 *
 * @return: 0 on success */
int ouichefs_file_get_slice(struct inode *inode, uint32_t slice_id, slice_t *slice_result, int create)
{
	struct super_block *sb = inode->i_sb;
	struct ouichefs_inode_info *i_info = OUICHEFS_INODE(inode);
	struct ouichefs_file_index_block *index;
	struct buffer_head *bh_index;
	int ret = 0;
	slice_t slice;

	/* if the slice number is greater than the number of possible slices */
	if (slice_id > OUICHEFS_BLOCK_SIZE >> 2)
		return -EFBIG;

	/* Get the index block of the file */
	bh_index = sb_bread(sb, i_info->index_block);
	if (!bh_index)
		return -EIO;
	index = BH_INDEX(bh_index);


	pr_info("nb_slices : %u\n", index->nr_slice);
	/* If the slice is not already allocated, allocate a new
	 * slice for the file if the option create is enabled */
	if (index->slices[slice_id] == 0 && create) {
		ret = ouichefs_alloc_slice(sb, &slice);
		if (ret)
			goto brelse_index;
		index->slices[slice_id] = slice;
		index->nr_slice++;
		mark_buffer_dirty(bh_index);
		sync_dirty_buffer(bh_index);
	}

	*slice_result = index->slices[slice_id];

brelse_index:
	brelse(bh_index);
	return ret;
}


/**
 * Add a sliced block in the list of partially filled blocks
 * @sb: pointer to the superblock of the partition
 * @f_meta: pointer to the metadata of the sliced block
 * @block_no: id of the sliced block
 *
 * @return: 0 on success */
static int add_slice(struct super_block *sb, struct ouichefs_slice_metadata *f_meta, int block_no)
{
	struct ouichefs_sb_info *sb_info = OUICHEFS_SB(sb);
	struct buffer_head *bh_other;
	struct ouichefs_slice_metadata *other_meta;
	int bno = sb_info->list_free_sliced_blocks;

	/* Check if the list of partially filled block is not empty */
	if (bno) {
		/* Fetch next partially filled block metadata */
		bh_other = sb_bread(sb, bno);
		if (!bh_other) {
			return -EIO;
		}
		other_meta = BH_METADATA(bh_other);
		if (other_meta->sl_magic != SLICE_MAGIC) {
			brelse(bh_other);
			return -EIO;
		}
		/* Link the block with the previous one */
		other_meta->sl_prev_block = block_no;
		/* Synchronize block */
		mark_buffer_dirty(bh_other);
		sync_dirty_buffer(bh_other);
		brelse(bh_other);
	}
	/* Link superblock and the new block */
	f_meta->sl_next_block = bno;
	f_meta->sl_prev_block = 0; // Not necessary if the block is not corrupted
	sb_info->list_free_sliced_blocks = block_no;

	return 0;
}


/**
 * Remove the sliced block from the list of partially filled block
 * @sb: pointer to the superblock of the partition
 * @f_meta: pointer to the metadata of the sliced block
 *
 * @return: 0 on success
 */
static int release_slice(struct super_block *sb, struct ouichefs_slice_metadata *f_meta)
{
	struct ouichefs_sb_info *sb_info = OUICHEFS_SB(sb);
	struct buffer_head *bh_other;
	struct ouichefs_slice_metadata *other_meta;
	int bno;
	int ret = 0;

	/* Remove from previous block in the list */
	bno = f_meta->sl_prev_block;
	if (bno) {
		/* Fetch next block metadata */
		bh_other = sb_bread(sb, bno);
		if (!bh_other) {
			ret = -EIO;
			goto next;
		}
		other_meta = BH_METADATA(bh_other);
		if (other_meta->sl_magic != SLICE_MAGIC) {
			brelse(bh_other);
			ret = -EIO;
			goto next;
		}
		/* Remove the link */
		other_meta->sl_next_block = f_meta->sl_next_block;
		/* Synchronize block */
		mark_buffer_dirty(bh_other);
		sync_dirty_buffer(bh_other);
		brelse(bh_other);
	} else {
		/* Remove link */
		sb_info->list_free_sliced_blocks = f_meta->sl_next_block;
	}
next:
	/* Remove from next block in the list */
	bno = f_meta->sl_next_block;
	if (bno) {
		/* Fetch next block metadata */
		bh_other = sb_bread(sb, bno);
		if (!bh_other) {
			ret = -EIO;
			goto end;
		}
		other_meta = BH_METADATA(bh_other);
		if (other_meta->sl_magic != SLICE_MAGIC) {
			brelse(bh_other);
			ret = -EIO;
			goto end;
		}
		/* Remove the link */
		other_meta->sl_prev_block = f_meta->sl_prev_block;
		/* Synchronize block */
		mark_buffer_dirty(bh_other);
		sync_dirty_buffer(bh_other);
		brelse(bh_other);
	}
end:
	return ret;
}


/**
 * Allocate a new slice from the sliced blocks
 * @sb: pointer to the superblock of the partition
 * @allocated: pointer to the slice_t which contains the newly allocated
 *	       slice after the end of the function
 *
 * @return: 0 on success
 */
int ouichefs_alloc_slice(struct super_block *sb, slice_t *allocated)
{
	struct ouichefs_sb_info *sb_info = OUICHEFS_SB(sb);
	struct buffer_head *bh_slice;
	struct ouichefs_slice_metadata *f_meta;
	uint32_t bno = sb_info->list_free_sliced_blocks;
	unsigned long slice_nr = 0;
	int ret = 0;

	/* If there is no partially filled block, create a new
	 * sliced block from a regular free block */
	if (bno == 0) {
		bno = get_free_block(sb_info);
		if (!bno)
			return -ENOSPC;
		
		/* Get the block from the disk */
		bh_slice = sb_bread(sb, bno);
		if (!bh_slice)
			return -EIO;
		
		sb_info->nr_sliced_blocks++;
		sb_info->nr_free_slices += 31;
		sb_info->list_free_sliced_blocks = bno;
		/* Instanciate the metadata of the newly sliced block */
		f_meta = BH_METADATA(bh_slice);
		f_meta->sl_magic = SLICE_MAGIC;
		f_meta->sl_bitmap = 0xFFFFFFFF;
		f_meta->sl_next_block = 0;
		f_meta->sl_prev_block = 0;
		f_meta->sl_nr_free_slice = 31;
	} else {
		/* Get the block from the disk */
		bh_slice = sb_bread(sb, bno);
		if (!bh_slice)
			return -EIO;
		
		f_meta = BH_METADATA(bh_slice);
		/* If the block isn't a sliced block, remove it from the
		 * free sliced block list and recall the function */
		if (f_meta->sl_magic != SLICE_MAGIC) {
			brelse(bh_slice);
			// Caused by a disk corruption
			sb_info->list_free_sliced_blocks = 0;
			return ouichefs_alloc_slice(sb, allocated);
		}
	}
	
	/* Tests whether or not the sliced block is already full
	 * this is not supposed to happen */
	if (f_meta->sl_nr_free_slice == 0) {
		pr_err("The slice block is already full\n");

		/* Remove from the list of partially filled sliced blocks */
		ret = release_slice(sb, f_meta);
		if (ret) {
			brelse(bh_slice);
			return ret;
		}
	        
		/* synchronize the block with the disk */
		mark_buffer_dirty(bh_slice);
		sync_dirty_buffer(bh_slice);
		brelse(bh_slice);

		return ouichefs_alloc_slice(sb, allocated);
	}

	/* Get the first free slice of the sliced block */
	slice_nr = find_first_bit((unsigned long *)&(f_meta->sl_bitmap), 32);
	*allocated = ouichefs_to_slice(bno, slice_nr);
	sb_info->nr_free_slices--;
	
	pr_info("allocated : %d [%ld : %d]\n", *allocated, slice_nr, bno);

	/* Update the sliced block metadatas */
	f_meta->sl_nr_free_slice--;
	f_meta->sl_bitmap &= ~(1 << slice_nr);
	/* Remove the sliced block from the free_list
	 * if there is no slice left */
	if (f_meta->sl_nr_free_slice == 0) {
		ret = release_slice(sb, f_meta);
		if (ret) {
			brelse(bh_slice);
			return ret;
		}
		release_slice(sb, f_meta);

		sb_info->nr_sliced_blocks--;
	}

	/* synchronize the block with the disk */
	mark_buffer_dirty(bh_slice);
	sync_dirty_buffer(bh_slice);
	brelse(bh_slice);
	return 0;
}


/**
 * Free a previously allocated slice
 * @sb: pointer to the superblock of the partition
 * @allocated: index of the slice in the partition
 *
 * @return: 0 on success
 * NOTE : any corruption error is considered as an IO error */
int ouichefs_free_slice(struct super_block *sb, slice_t slice)
{
	struct ouichefs_sb_info *sb_info = OUICHEFS_SB(sb);
	struct buffer_head *bh_slice;
	struct ouichefs_slice_metadata *f_meta;

	/* Get the block and slice index no */
	int bno = ouichefs_slice_bno(slice);
	int slice_nr = ouichefs_slice_sno(slice);

	/* Get the block from the disk */
        bh_slice = sb_bread(sb, bno);
	if (!bh_slice)
		goto io_err;
	f_meta = BH_METADATA(bh_slice);

	/* Tests if the sliced block is corrupted */
	if (f_meta->sl_magic != SLICE_MAGIC) {
		pr_err("Possible corruption du disque\n");
		goto io_err_brelse;
	}
	
	/* Tests if there is no slice to free */
	if (f_meta->sl_nr_free_slice == 31) {
		pr_err("No slice found on the block : the block will return to regular\n");

		/* Remove link */
	        release_slice(sb, f_meta);
		
		/* synchronize the block with the disk */
		memset((char *)f_meta, 0 , OUICHEFS_BLOCK_SIZE);
		mark_buffer_dirty(bh_slice);
		sync_dirty_buffer(bh_slice);
		brelse(bh_slice);
		
		/* Free the block */
		put_block(sb_info, bno);
		
		goto io_err_brelse;
	}

	/* Tests if the slice is already free */
	if (f_meta->sl_bitmap & (1 << slice_nr)) {
		pr_err("Slice %d already free\n", slice_nr);
		goto io_err_brelse;
	}

	/* Free the slice */
	sb_info->nr_free_slices++;
	f_meta->sl_nr_free_slice++;
	f_meta->sl_bitmap |= (1 << slice_nr);

	/* Update the list of partially filled blocks */
	if (f_meta->sl_nr_free_slice == 1) {
		sb_info->nr_sliced_blocks++;
		if (add_slice(sb, f_meta, bno))
			goto io_err;
	}

	/* If the block is entirely free (contains no small file)
	 * turn the sliced block back to a regular block */
	if (f_meta->sl_nr_free_slice == 31) {
		sb_info->nr_free_slices -= 31;
		sb_info->nr_sliced_blocks--;

		/* Remove link */
		release_slice(sb, f_meta);
		
		/* synchronize the block with the disk */
		memset((char *)f_meta, 0 , OUICHEFS_BLOCK_SIZE);
		mark_buffer_dirty(bh_slice);
		sync_dirty_buffer(bh_slice);
		brelse(bh_slice);

	        /* Free the block */
		put_block(sb_info, bno);
	} else {
		memset(&(bh_slice->b_data[(slice_nr+1) * SLICE_SIZE]), 0, SLICE_SIZE);
		/* synchronize the block with the disk */
		mark_buffer_dirty(bh_slice);
		sync_dirty_buffer(bh_slice);
		brelse(bh_slice);
	}
	return 0;

io_err_brelse:
	brelse(bh_slice);
io_err:
	return -EIO;
}


int ouichefs_small_file_to_large(struct inode *inode)
{
	struct super_block *sb = inode->i_sb;
	struct ouichefs_sb_info *sb_info = OUICHEFS_SB(sb);
	struct ouichefs_inode_info *i_info = OUICHEFS_INODE(inode);
	struct buffer_head *bh_slice, *bh_block = NULL, *bh_index;
	int ret = 0, bno_block;
	struct ouichefs_file_index_block *new_index, *index;
	uint32_t pos, i, j, nb;
	uint32_t b_id, prev_b_id = 0;
	uint32_t cpt_b = 0;
	

	if (inode->i_blocks == 1) {
		pr_info("Tentatove de changer un grand fichier en grand fichier. REFUSÉ!!!\n");
		return 0;
	}
	if (inode->i_size < MAX_SMALL_FILE_SIZE) {
		pr_info("Tentative de changer un petit fichier en grand alors qu'il est petit.\n");
		return 0;
	}

	new_index = kmalloc(sizeof(struct ouichefs_file_index_block), GFP_KERNEL);
	// Initie le nouvelle index à 0
	memset(new_index, 0, OUICHEFS_BLOCK_SIZE);

	// Récupérer l'index du fichier
	bh_index = sb_bread(sb, i_info->index_block);
	if (!bh_index) {
		pr_err("IO erreur : bloc d'index\n");
	        kfree(new_index);
		return -EIO;
	}
	index = (struct ouichefs_file_index_block *)bh_index->b_data;

	for (pos = 0, nb = 0; pos < OUICHEFS_FILE_MAX_SLICES && nb < index->nr_slice; pos++) {
		if (index->slices[pos] == 0)
			continue;

		// vérifier si on pass à un nuveau block
		b_id = pos / NB_SLICE;
		if (b_id != prev_b_id) {
			mark_buffer_dirty(bh_block);
			brelse(bh_block);
			bh_block = NULL;
		}
		// Si on a pas de block en récup un nouveau
		if (!bh_block) {
			bno_block = get_free_block(sb_info);
			if (!bno_block) {
				pr_err("Pas de bloc libre\n");
				ret = -ENOSPC;
				goto reset_state;
			}
			bh_block = sb_bread(sb, bno_block);
			if (!bh_block) {
				pr_err("IO erreur : nouveau bloc\n");
				put_block(sb_info, bno_block);
				ret = -EIO;
				goto reset_state;
			}
			new_index->blocks[b_id] = bno_block;
			cpt_b++;
		}
		// charger le slice
		bh_slice = sb_bread(sb, ouichefs_slice_bno(index->slices[pos]));
		if (!bh_slice) {
			pr_err("IO erreur slice\n");
			brelse(bh_block);
			ret = -EIO;
			goto reset_state;
		}

		// copier les données
		uint32_t block_start = pos % SLICE_SIZE;
		uint32_t slice_start = (ouichefs_slice_sno(index->slices[pos]) + 1) * SLICE_SIZE;
		memcpy(&(bh_block->b_data[block_start]), &(bh_slice->b_data[slice_start]), SLICE_SIZE);

		// release slice
		brelse(bh_slice);
	}
	mark_buffer_dirty(bh_block);
	brelse(bh_block);

	// CRITIQUE point de non retour !!!
	// libère les slices
	for (i = 0, j = 0; i < OUICHEFS_FILE_MAX_SLICES && j < index->nr_slice; i++) {
		if (index->slices[i] == 0)
			continue;
		if (ouichefs_free_slice(sb, index->slices[i]))
			pr_err("Erreur de libération du slice %u, IGNORÉ\n", i);
		j++;
	}

	// enregistre nouvelle index
	memcpy((char *) index, (char *) new_index, OUICHEFS_BLOCK_SIZE);

	mark_buffer_dirty(bh_index);
	sync_dirty_buffer(bh_index);
	brelse(bh_index);
	kfree(new_index);

	inode->i_blocks = cpt_b + 1;
	
	return 0;

reset_state:
	for (i = 0, j = 0; i < OUICHEFS_FILE_MAX_BLOCKS && j < cpt_b; i++) {
		if (new_index->blocks[i] == 0)
			continue;
		bh_block = sb_bread(sb, new_index->blocks[i]);
		if (!bh_block)
			continue; // On ne peu pas s'arreter
		memset(bh_block->b_data, 0, OUICHEFS_BLOCK_SIZE);
		mark_buffer_dirty(bh_index);
		brelse(bh_block);
		put_block(sb_info, new_index->blocks[i]);
	}
	brelse(bh_index);
	kfree(new_index);
	return ret;
}


int defrag_file(struct super_block *sb, struct inode *inode)
{
	struct ouichefs_sb_info *sb_info = OUICHEFS_SB(sb);
	struct ouichefs_inode_info *i_info = OUICHEFS_INODE(inode);
	struct buffer_head *bh_index, *bh_slice, *bh_new_slice;
	struct ouichefs_file_index_block *index;
	struct ouichefs_slice_metadata *sl_meta;
	uint32_t i, j;
	int ret = 0;
	// fetch index
	bh_index = sb_bread(sb, i_info->index_block);
	if (!bh_index) {
		pr_err("Could not read index of inode\n");
		return -EIO;
	}
	index = BH_INDEX(bh_index);
	// parse slices
	for (i = 0, j = 0; i < OUICHEFS_FILE_MAX_SLICES && j < index->nr_slice; i++) {
		// skip not allocated slices
		if (index->slices[i] == 0)
			continue;
		j++;
		// check sliced block is not first in list (avoid reading blocks)
		if (ouichefs_slice_bno(index->slices[i]) == sb_info->list_free_sliced_blocks)
			continue;
		// fetch slice. Ignore IO errors
		bh_slice = sb_bread(sb, ouichefs_slice_bno(index->slices[i]));
		if (!bh_slice)
			continue;
		sl_meta = BH_METADATA(bh_slice);
		// file is corrupted if slice magic not present
		if (sl_meta->sl_magic != SLICE_MAGIC) {
			pr_err("Corrupted slice block in inode\n");
			brelse(bh_slice);
			ret = -EIO;
			break;
		}
		// sliced block is full not optimization needed
		if (sl_meta->sl_nr_free_slice == 0) {
			brelse(bh_slice);
			continue;
		}
		// get new slice. Ignore IO errors
		slice_t alloc;
		if (ouichefs_alloc_slice(sb, &alloc)) {
			brelse(bh_slice);
			continue;
		}
		bh_new_slice = sb_bread(sb, ouichefs_slice_bno(alloc));
		if (!bh_new_slice) {
			brelse(bh_slice);
			continue;
		}
		// copy data
		memcpy(&(bh_new_slice->b_data[RW_SLICE(alloc)]), &(bh_slice->b_data[RW_SLICE(index->slices[i])]), SLICE_SIZE);
		// free old slice. Ignore free errors
		brelse(bh_slice);
		ouichefs_free_slice(sb, index->slices[i]);
		// give new slice to index
		index->slices[i] = alloc;
		// save new slice
		mark_buffer_dirty(bh_new_slice);
		sync_dirty_buffer(bh_new_slice);
		brelse(bh_new_slice);
	}
	// save new index
	mark_buffer_dirty(bh_index);
	sync_dirty_buffer(bh_index);
	brelse(bh_index);
	return ret;
}


int defrag_all_files(struct super_block *sb)
{
	struct ouichefs_sb_info *sb_info = OUICHEFS_SB(sb);
	struct inode *inode;
	uint64_t i, j;
	unsigned long mask = 0x01;

	// parse all inodes
	for (i = 0, j = sb_info->nr_blocks - sb_info->nr_free_inodes; i < sb_info->nr_inodes && j > 0; i++) {
		// Get next inode
		if (i % 64)
			mask = 0x00000001;
		else
			mask = mask << 1;
		// pass inode if not present
		if (!(sb_info->ifree_bitmap[i / 64] & mask))
			continue;
		j--;

		// Inode information
		inode = ouichefs_iget(sb, i);
		// test is file and is small file
		if (!S_ISREG(inode->i_mode))
			continue;
		if (inode->i_blocks != 1)
			continue;
		defrag_file(sb, inode);
	}
	return 0;
}
