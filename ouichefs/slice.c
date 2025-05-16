

#define pr_fmt(fmt) "%s:%s: " fmt, KBUILD_MODNAME, __func__

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/fs.h>
#include <linux/buffer_head.h>
#include <linux/mpage.h>
#include <linux/uio.h>

#include "ouichefs.h"
#include "bitmap.h"

/* */
int ouichefs_file_get_slice(struct inode *inode, uint32_t slice_id, slice_t *slice_result, int create)
{
	struct super_block *sb = inode->i_sb;
	struct ouichefs_inode_info *i_info = OUICHEFS_INODE(inode);
	struct ouichefs_file_index_block *index;
	struct buffer_head *bh_index;
	int ret = 0;
	slice_t slice;

	// Si le numéro de slice dépasse le nombre de slice disponible
	if (slice_id >= OUICHEFS_BLOCK_SIZE >> 2)
		return -EFBIG;

	// Lecture du bloc d'index
	bh_index = sb_bread(sb, i_info->index_block);
	if (!bh_index)
		return -EIO;
	index = (struct ouichefs_file_index_block *)bh_index->b_data;

	// Test si le bloc est déjà alloué
	if (index->blocks[slice_id] == 0) {
		if (!create) {
			ret = 0;
			slice_result = 0;
			goto brelse_index;
		}
		// Alloue la slice
		ret = ouichefs_alloc_slice(sb, &slice);
		if (ret)
			goto brelse_index;
		index->blocks[slice_id] = slice;
	}
	// Rend le résultat
	*slice_result = index->blocks[slice_id];

brelse_index:
	brelse(bh_index);
	
	return ret;
}


int ouichefs_alloc_slice(struct super_block *sb, slice_t *allocated) {
	struct ouichefs_sb_info *sb_info = OUICHEFS_SB(sb);
	struct buffer_head *bh_slice;
	struct ouichefs_file_metadata *f_meta;
	unsigned long slice_nr = 0;
	uint32_t bno = sb_info->s_free_sliced_blocks;

	/* If there is no free slice, create a new sliced block from
	 * a regular free block */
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
		/* Instanciate the metadata of the newly sliced block */
		f_meta = METADATA(bh_slice);
		f_meta->sl_magic = SLICE_MAGIC;
		f_meta->sl_bitmap = 0xFFFFFFFF;
		f_meta->sl_next_block = 0;
		f_meta->sl_nr_free_slice = 31;
	} else {
		/* Get the block from the disk */
		bh_slice = sb_bread(sb, bno);
		if (!bh_slice)
			return -EIO;
		
		f_meta = METADATA(bh_slice);
		/* If the block isn't a sliced block, remove it from the
		 * free sliced block list and recall the function */
		if (f_meta->sl_magic != SLICE_MAGIC) {
			brelse(bh_slice);
			// Ceci est causé par une corruption du disque. Irréversible.
			sb_info->s_free_sliced_blocks = 0;
			return ouichefs_alloc_slice(sb, allocated);
		}
	}
	
	/* Tests whether or not the sliced block is already full
	 * this is not supposed to happen */
	if (f_meta->sl_nr_free_slice == 0) {
		pr_err("The slice block is allready full");
		sb_info->s_free_sliced_blocks = f_meta->sl_next_block;
	        f_meta->sl_next_block = 0;
		
		/* synchronize the block with the disk */
		mark_buffer_dirty(bh_slice);
		sync_dirty_buffer(bh_slice);
		brelse(bh_slice);
		return ouichefs_alloc_slice(sb, allocated);
	}

	// Récupère une slice
	slice_nr = find_first_bit((unsigned long *)&(f_meta->sl_bitmap), 32);

	// Rend les information de la slice (numéro de bloc + numéro de slice)
	*allocated = ouichefs_to_slice(bno, slice_nr);
	

	pr_info("alloue : %d [%ld : %d]\n", *allocated, slice_nr, bno);

	/* Update the sliced block metadatas */
	sb_info->nr_free_slices--;
	f_meta->sl_nr_free_slice--;
	f_meta->sl_bitmap &= ~(1 << slice_nr);
	/* Remove the sliced block from the free_list
	 * if there is no slice left */
	if (f_meta->sl_nr_free_slice == 0) {
		sb_info->s_free_sliced_blocks = f_meta->sl_next_block;
		f_meta->sl_next_block = 0;
	}

	/* synchronize the block with the disk */
	mark_buffer_dirty(bh_slice);
	sync_dirty_buffer(bh_slice);
	brelse(bh_slice);
	return 0;
}

/* NOTE : Any corruption error is considered as and IO error */
int ouichefs_free_slice(struct super_block *sb, slice_t slice)
{
	struct ouichefs_sb_info *sb_info = OUICHEFS_SB(sb);
	struct buffer_head *bh_slice;
	struct ouichefs_file_metadata *f_meta;

	/* Get the block and slice index no */
	int bno = ouichefs_slice_bno(slice);
	int slice_nr = ouichefs_slice_sno(slice);

	/* Get the block from the disk */
        bh_slice = sb_bread(sb, bno);
	if (!bh_slice)
		goto io_err;
	f_meta = METADATA(bh_slice);

	/* Tests if the block is a sliced block or a regular block */
	if (f_meta->sl_magic != SLICE_MAGIC) {
		pr_err("Possible corruption du disque\n");
		goto io_err_brelse;
	}
	
	/* Tests if there is no slice to free */
	if (f_meta->sl_nr_free_slice == 31) {
		pr_err("Aucune slice trouvé sur le bloc\n");
		goto io_err_brelse;
	}

	if (f_meta->sl_bitmap & (1 << slice_nr)) {
		pr_err("La slice %d est déjà libre\n", slice_nr);
		goto io_err_brelse;
	}

	/* Free the slice */
	f_meta->sl_bitmap |= (1 << slice_nr);
	f_meta->sl_nr_free_slice ++;

	sb_info->nr_free_slices++;
	/* Add the sliced block to the list of partially filled blocks */
	if (f_meta->sl_nr_free_slice == 1) {

		f_meta->sl_prev_block = 0;
		f_meta->sl_next_block = 0;

		if (sb_info->s_free_sliced_blocks != 0) {
			struct buffer_head *bh_next = sb_bread(sb,
						sb_info->s_free_sliced_blocks);
			if (!bh_next) {
				pr_err("Aucun bloc précédent trouvé\n");
				goto io_err;
			}

			f_meta->sl_next_block = sb_info->s_free_sliced_blocks;
			struct ouichefs_file_metadata *f_next_meta = METADATA(bh_next);
			f_next_meta->sl_prev_block = bno;
			
			mark_buffer_dirty(bh_next);
			sync_dirty_buffer(bh_next);
			brelse(bh_next);
		}
		sb_info->s_free_sliced_blocks = bno;
	}



	/* "unslice" the block if it contains no small file */
	if (f_meta->sl_nr_free_slice == 31) {
		sb_info->nr_free_slices -= 31;
		sb_info->nr_sliced_blocks--;
		// Récrit la liste chaînée
		if (f_meta->sl_prev_block == 0) {
			sb_info->s_free_sliced_blocks = f_meta->sl_next_block;
		} else {
			// Récupère le bloc de slice précédent du disque
			struct buffer_head *bh_prev = sb_bread(sb, f_meta->sl_prev_block);
			if (!bh_prev) {
				pr_err("Aucun bloc précédent trouvé\n");
				goto io_err_brelse;
			}
			struct ouichefs_file_metadata *f_prev_meta = METADATA(bh_prev);
			if (f_prev_meta->sl_magic != SLICE_MAGIC || f_prev_meta->sl_next_block != bno) {
				pr_err("Bloc précédent corrompue\n");
				brelse(bh_prev);
				goto io_err_brelse;
			}
			
			// MAJ de la liste chaînée
			f_prev_meta->sl_next_block = f_meta->sl_next_block;
			
			// Remet le bloc en disque
			mark_buffer_dirty(bh_prev);
			sync_dirty_buffer(bh_prev);
			brelse(bh_prev);

		}
		if (f_meta->sl_next_block != 0) {
			// Récupère le bloc de slice suivante du disque
			struct buffer_head *bh_next = sb_bread(sb, f_meta->sl_next_block);
			if (!bh_next) {
				pr_err("Aucun bloc suivant trouvé\n");
				goto io_err_brelse;
			}
			struct ouichefs_file_metadata *f_next_meta = METADATA(bh_next);
			if (f_next_meta->sl_magic != SLICE_MAGIC || f_next_meta->sl_prev_block != bno) {
				pr_err("Bloc précédent corrompue\n");
				brelse(bh_next);
				goto io_err_brelse;
			}
			
			// MAJ de la liste chaînée
			f_next_meta->sl_prev_block = f_meta->sl_prev_block;
			
			// Remet le bloc en disque
			mark_buffer_dirty(bh_next);
			sync_dirty_buffer(bh_next);
			brelse(bh_next);
		}
		// Sort le bloc de l'état de slice (Peut être supprimé)
		f_meta->sl_magic = 0;
		
		// Remet le bloc en disque
		mark_buffer_dirty(bh_slice);
		sync_dirty_buffer(bh_slice);
		brelse(bh_slice);

		// Libère le bloc
		put_block(sb_info, bno);
	} else {
		// Remet le bloc en disque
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
	struct buffer_head *bh_slice, *bh_block, *bh_index;
	int ret = 0, bno_slice, bno_block, slice_no;
	struct ouichefs_file_index_block *new_index, *index;
	int pos, i;
	

	if (inode->i_size < (OUICHEFS_BLOCK_SIZE + (OUICHEFS_BLOCK_SIZE >> 1))) {
		pr_info("Tentative de changer un petit fichier en grand alors qu'il est petit.\n");
		return 0;
	}

	new_index = kmalloc(sizeof(struct ouichefs_file_index_block), GFP_KERNEL);
	// Initie le nouvelle index à 0
	memset32(&(new_index->blocks[0]), 0, (OUICHEFS_BLOCK_SIZE >> 2));

	// Récupérer l'index du fichier
	bh_index = sb_bread(sb, i_info->index_block);
	if (!bh_index) {
		pr_err("IO erreur : bloc d'index\n");
		ret = -EIO;
		goto end;
	}
	index = (struct ouichefs_file_index_block *)bh_index->b_data;

	for (pos = 0; index->blocks[pos * (NB_SLICE)] != 0; pos++) {
		// Récupérer un nouveau bloc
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

		new_index->blocks[pos] = bno_block;
		// Copie des slices dans un bloc
		for (i = 0; i < NB_SLICE && index->blocks[i + (pos * (NB_SLICE))] != 0; i++) {
			// Récupère le slice
			bno_slice = ouichefs_slice_bno(index->blocks[i + (pos * (NB_SLICE))]);
			slice_no = ouichefs_slice_sno(index->blocks[i + (pos * (NB_SLICE))]);
			bh_slice = sb_bread(sb, bno_slice);
			if (!bh_slice) {
				pr_err("IO erreur : slice\n");
				ret = -EIO;
				goto brelse_bloc;
			}
			// Copie le slice
			memcpy(&(bh_block->b_data[i*SLICE_SIZE]), &(bh_slice->b_data[slice_no]), SLICE_SIZE);
			// Remettre le slice
			brelse(bh_slice);
		}
		// MAJ du nouveau bloc
		mark_buffer_dirty(bh_block);
		sync_dirty_buffer(bh_block);
		brelse(bh_block);
		continue;
		
		// Cas d'erreur, annuler la conversion
	brelse_bloc:
		brelse(bh_block);
		goto reset_state;
	}
	
	// Libère les slices
	// CRITIQUE point de non retour!
	for (i = 0; i < (OUICHEFS_BLOCK_SIZE >> 2) && index->blocks[i] != 0; i++) {
		// On ignore l'échec de libération
	        ret = ouichefs_free_slice(sb, index->blocks[i]);
		if (ret)
			pr_err("Erreur de libération du slice %d\n", i);
	}
	
	// enregistre le nouvelle index 
	memcpy(&(index->blocks[0]), &(new_index->blocks[0]), (OUICHEFS_BLOCK_SIZE >> 2));

	mark_buffer_dirty(bh_index);
	sync_dirty_buffer(bh_index);
	brelse(bh_block);
	kfree(new_index);
	return 0;
	
reset_state:
	for (i = 0; i < (OUICHEFS_BLOCK_SIZE >> 2) && new_index->blocks[i] != 0; i++) {
		put_block(sb_info, new_index->blocks[i]);
	}
	brelse(bh_index);
end:
	kfree(new_index);
	return ret;
}
