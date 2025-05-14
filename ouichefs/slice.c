

#define pr_fmt(fmt) "%s:%s: " fmt, KBUILD_MODNAME, __func__

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/fs.h>
#include <linux/buffer_head.h>
#include <linux/mpage.h>
#include <linux/uio.h>

#include "ouichefs.h"
#include "bitmap.h"

#define SLICE_BLOCK_MASK 0x07FFFFFF
#define SLICE_SLICE_MASK 0xF8000000


int alloc_slice(struct super_block *sb, uint32_t *allocated) {
	struct ouichefs_sb_info *sb_info = OUICHEFS_SB(sb);
	struct buffer_head *bh_slice;
	struct ouichefs_file_metadata *f_meta;
	int flag = 0;
	unsigned long slice_nr = 0;

	// Trouver le block libre
	uint32_t bno = sb_info->s_free_sliced_blocks;
	if (bno == 0) {
		flag |= 0b01;
		bno = get_free_block(sb_info);
		if (!bno)
			return -ENOSPC;
		
		// Lit le bloc du disque
		bh_slice = sb_bread(sb, bno);
		if (!bh_slice) {
			return -EIO;
		}
		
		// Récupérer la structure de méta-donnée
		f_meta = METADATA(bh_slice);
		if (flag & 0b01) {
			f_meta->sl_magic = SLICE_MAGIC;
			f_meta->sl_bitmap = 0xFFFFFFFF;
			f_meta->sl_next_block = 0;
			f_meta->sl_nr_free_slice = 31;
		}
	} else {
		// Lit le bloc du disque
		bh_slice = sb_bread(sb, bno);
		if (!bh_slice) {
			return -EIO;
		}
		
		// Récupérer la structure de méta-donnée
		f_meta = METADATA(bh_slice);
		
		// Cas où le bloc ne contient pas de slice
		if (f_meta->sl_magic != SLICE_MAGIC) {
			// Libére le bloc
			brelse(bh_slice);
			// Détruit la liste et redemande.
			// Ceci est causé par une corruption du disque. Irréversible.
			sb_info->s_free_sliced_blocks = 0;
			return alloc_slice(sb, allocated);
		}
	}
	
	
	
	// Test si la slice est pleine
	// Ce n'est pas sensé ce passé.
	if (f_meta->sl_nr_free_slice == 0) {
		pr_err("The slice block is allready full");
		// MAJ des données de la liste
		sb_info->s_free_sliced_blocks = f_meta->sl_next_block;
	        f_meta->sl_next_block = 0;
		
		// Synchronise le bloc
		mark_buffer_dirty(bh_slice);
		sync_dirty_buffer(bh_slice);
		brelse(bh_slice);
		return alloc_slice(sb, allocated);
	}

	// Récupère une slice
	slice_nr = find_first_bit((unsigned long *)&(f_meta->sl_bitmap), 32);

	// Rend les information de la slice (numéro de bloc + numéro de slice)
	*allocated = (bno & SLICE_BLOCK_MASK) | (((slice_nr + 1) && 0x1F) << 27);
	

	pr_info("alloue : %d [%ld : %d]\n", *allocated, slice_nr, bno);

	// Modifié les méta-données
	f_meta->sl_nr_free_slice--;
	f_meta->sl_bitmap &= ~(1 << slice_nr);
	// Test si la slice est pleine
	if (f_meta->sl_nr_free_slice == 0) {
		// MAJ des données de la liste
		sb_info->s_free_sliced_blocks = f_meta->sl_next_block;
		f_meta->sl_next_block = 0;
	}
	// Synchronise le bloc
	mark_buffer_dirty(bh_slice);
	sync_dirty_buffer(bh_slice);
	brelse(bh_slice);
	return 0;
}

/* NOTE : Toute erreur de possible corruption est considéré comme une erreur d'IO */
int free_slice(struct super_block *sb, uint32_t slice)
{
	struct ouichefs_sb_info *sb_info = OUICHEFS_SB(sb);
	struct buffer_head *bh_slice;
	struct ouichefs_file_metadata *f_meta;

	// Calcul du numéro de bloc et du numéro du slice
	int bno = slice & SLICE_BLOCK_MASK;
	int slice_nr = ((slice & SLICE_SLICE_MASK) >> 25) - 1;

	// Récupère le bloc du disque
        bh_slice = sb_bread(sb, bno);
	if (!bh_slice)
		goto io_err;
	f_meta = METADATA(bh_slice);

	// Test si le bloc contient des slice
	if (f_meta->sl_magic != SLICE_MAGIC) {
		pr_err("Possible corruption du disque\n");
		goto io_err_brelse;
	}
	
	// Test si la slice est vide.
	if (f_meta->sl_nr_free_slice == 31) {
		pr_err("Aucune slice trouvé sur le bloc\n");
		goto io_err_brelse;
	}

	if (f_meta->sl_bitmap & (1 << slice_nr)) {
		pr_err("La slice %d est déjà libre\n", slice_nr);
		goto io_err_brelse;
	}

	f_meta->sl_bitmap |= (1 << slice_nr);
	f_meta->sl_nr_free_slice ++;

	// Libère le bloc
	if (f_meta->sl_nr_free_slice == 31) {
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
