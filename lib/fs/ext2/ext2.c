/*
 * Copyright (c) 2007-2015 Travis Geiselbrecht
 *
 * Permission is hereby granted, free of charge, to any person obtaining
 * a copy of this software and associated documentation files
 * (the "Software"), to deal in the Software without restriction,
 * including without limitation the rights to use, copy, modify, merge,
 * publish, distribute, sublicense, and/or sell copies of the Software,
 * and to permit persons to whom the Software is furnished to do so,
 * subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be
 * included in all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
 * EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
 * MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
 * IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY
 * CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,
 * TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE
 * SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 */

#include <string.h>
#include <stdlib.h>
#include <malloc.h>
#include <debug.h>
#include <arch/defines.h>
#include <lib/fs.h>
#include "ext2_priv.h"

#define LOCAL_TRACE 0

static void endian_swap_superblock(struct ext2_super_block *sb)
{
    LE32SWAP(sb->s_inodes_count);
    LE32SWAP(sb->s_blocks_count);
    LE32SWAP(sb->s_r_blocks_count);
    LE32SWAP(sb->s_free_blocks_count);
    LE32SWAP(sb->s_free_inodes_count);
    LE32SWAP(sb->s_first_data_block);
    LE32SWAP(sb->s_log_block_size);
    LE32SWAP(sb->s_log_frag_size);
    LE32SWAP(sb->s_blocks_per_group);
    LE32SWAP(sb->s_frags_per_group);
    LE32SWAP(sb->s_inodes_per_group);
    LE32SWAP(sb->s_mtime);
    LE32SWAP(sb->s_wtime);
    LE16SWAP(sb->s_mnt_count);
    LE16SWAP(sb->s_max_mnt_count);
    LE16SWAP(sb->s_magic);
    LE16SWAP(sb->s_state);
    LE16SWAP(sb->s_errors);
    LE16SWAP(sb->s_minor_rev_level);
    LE32SWAP(sb->s_lastcheck);
    LE32SWAP(sb->s_checkinterval);
    LE32SWAP(sb->s_creator_os);
    LE32SWAP(sb->s_rev_level);
    LE16SWAP(sb->s_def_resuid);
    LE16SWAP(sb->s_def_resgid);
    LE32SWAP(sb->s_first_ino);
    LE16SWAP(sb->s_inode_size);
    LE16SWAP(sb->s_block_group_nr);
    LE32SWAP(sb->s_feature_compat);
    LE32SWAP(sb->s_feature_incompat);
    LE32SWAP(sb->s_feature_ro_compat);
    LE32SWAP(sb->s_algorithm_usage_bitmap);

    /* ext3 journal stuff */
    LE32SWAP(sb->s_journal_inum);
    LE32SWAP(sb->s_journal_dev);
    LE32SWAP(sb->s_last_orphan);
    LE32SWAP(sb->s_default_mount_opts);
    LE32SWAP(sb->s_first_meta_bg);
}

static void endian_swap_inode(struct ext2_inode *inode)
{
    LE16SWAP(inode->i_mode);
    LE16SWAP(inode->i_uid_low);
    LE32SWAP(inode->i_size);
    LE32SWAP(inode->i_atime);
    LE32SWAP(inode->i_ctime);
    LE32SWAP(inode->i_mtime);
    LE32SWAP(inode->i_dtime);
    LE16SWAP(inode->i_gid_low);
    LE16SWAP(inode->i_links_count);
    LE32SWAP(inode->i_blocks);
    LE32SWAP(inode->i_flags);

    // leave block pointers/symlink data alone

    LE32SWAP(inode->i_generation);
    LE32SWAP(inode->i_file_acl);
    LE32SWAP(inode->i_dir_acl);
    LE32SWAP(inode->i_faddr);

    LE16SWAP(inode->i_uid_high);
    LE16SWAP(inode->i_gid_high);
}

static void endian_swap_group_desc(struct ext2_group_desc *gd)
{
    LE32SWAP(gd->bg_block_bitmap);
    LE32SWAP(gd->bg_inode_bitmap);
    LE32SWAP(gd->bg_inode_table);
    LE16SWAP(gd->bg_free_blocks_count);
    LE16SWAP(gd->bg_free_inodes_count);
    LE16SWAP(gd->bg_used_dirs_count);
}

/* This driver never writes or replays the journal. Unknown layouts fail closed. */
status_t ext2_mount(bdev_t *dev, fscookie **cookie)
{
    int err = -1;
    unsigned int i;
    ext2_t *ext2 = calloc(1, sizeof(*ext2));
    struct ext2_super_block *sb;
    uint32_t bs, ds, incompat, ro;
    uint64_t groups;
    uint8_t desc[64];
    void *raw = NULL;

    if (!ext2)
        return -1;
    ext2->dev = dev;
    sb = &ext2->sb;
    raw = memalign(CACHE_LINE, ROUNDUP(sizeof(*sb), CACHE_LINE));
    if (!raw || bio_read(dev, raw, 1024, sizeof(*sb)) != sizeof(*sb))
        goto fail;
    memcpy(sb, raw, sizeof(*sb));
    free(raw);
    raw = NULL;
    endian_swap_superblock(sb);
    incompat = sb->s_feature_incompat;
    ro = sb->s_feature_ro_compat;
    if (sb->s_magic == EXT2_SUPER_MAGIC && (incompat & EXT3_FEATURE_INCOMPAT_RECOVER)) {
        dprintf(INFO, "ext4: journal recovery required; cleanly unmount in Linux first\n");
        goto fail;
    }
    /* filetype, extents, 64bit, flex_bg; RECOVER deliberately excluded. */
    if (sb->s_magic != EXT2_SUPER_MAGIC || sb->s_rev_level > EXT2_DYNAMIC_REV ||
        (incompat & ~EXT4_BOOT_INCOMPAT_SUPP) || (ro & ~EXT4_BOOT_RO_COMPAT_SUPP) ||
        sb->s_log_block_size > 2 || !sb->s_blocks_per_group ||
        !sb->s_inodes_per_group || !sb->s_blocks_count)
        goto fail;
    bs = EXT2_BLOCK_SIZE(*sb);
    /* bcache uses 32-bit block numbers. 64bit descriptors are supported,
     * but volumes with more than 2^32-1 blocks are explicitly rejected. */
    if ((incompat & EXT4_FEATURE_INCOMPAT_64BIT) && LE32(sb->s_blocks_count_hi))
        goto fail;
    ds = (incompat & EXT4_FEATURE_INCOMPAT_64BIT) ? LE16(sb->s_desc_size) : 32;
    if ((ds != 32 && ds != 64) || ((incompat & EXT4_FEATURE_INCOMPAT_64BIT) && ds != 64) ||
        EXT2_INODE_SIZE(*sb) < sizeof(struct ext2_inode) ||
        EXT2_INODE_SIZE(*sb) > bs ||
        (EXT2_INODE_SIZE(*sb) & (EXT2_INODE_SIZE(*sb) - 1)) ||
        sb->s_first_data_block != (bs == 1024) ||
        (uint64_t)sb->s_blocks_count * bs > (uint64_t)dev->size)
        goto fail;
    groups = ((uint64_t)sb->s_blocks_count - sb->s_first_data_block +
              sb->s_blocks_per_group - 1) / sb->s_blocks_per_group;
    if (!groups || groups > 0x7fffffffU / sizeof(*ext2->gd))
        goto fail;
    if (sb->s_blocks_per_group > bs * 8 || sb->s_inodes_per_group > bs * 8 ||
        (uint64_t)sb->s_inodes_count > groups * sb->s_inodes_per_group)
        goto fail;
    ext2->s_group_count = groups;
    ext2->gd = calloc(groups, sizeof(*ext2->gd));
    if (!ext2->gd)
        goto fail;
    for (i = 0; i < groups; i++) {
        off_t offset = (off_t)(sb->s_first_data_block + 1) * bs + (off_t)i * ds;
        if (bio_read(dev, desc, offset, ds) != (ssize_t)ds)
            goto fail;
        /* high inode-table address in a 64-byte descriptor */
        if (ds == 64 && (desc[40] || desc[41] || desc[42] || desc[43]))
            goto fail;
        memcpy(&ext2->gd[i], desc, sizeof(*ext2->gd));
        endian_swap_group_desc(&ext2->gd[i]);
        if (!ext2->gd[i].bg_inode_table ||
            (uint64_t)ext2->gd[i].bg_inode_table +
            ((uint64_t)sb->s_inodes_per_group * EXT2_INODE_SIZE(*sb) + bs - 1) / bs >
            sb->s_blocks_count)
            goto fail;
    }
    ext2->cache = bcache_create(dev, bs, 4);
    if (!ext2->cache)
        goto fail;
    err = ext2_load_inode(ext2, EXT2_ROOT_INO, &ext2->root_inode);
    if (err < 0)
        goto fail;
    *cookie = (fscookie *)ext2;
    return 0;
fail:
    free(raw);
    if (ext2->cache)
        bcache_destroy(ext2->cache);
    free(ext2->gd);
    free(ext2);
    return err < 0 ? err : -1;
}

status_t ext2_unmount(fscookie *cookie)
{
    // free it up
    ext2_t *ext2 = (ext2_t *)cookie;

    bcache_destroy(ext2->cache);
    free(ext2->gd);
    free(ext2);

    return 0;
}

static void get_inode_addr(ext2_t *ext2, inodenum_t num, blocknum_t *block, size_t *block_offset)
{
    num--;

    uint32_t group = num / ext2->sb.s_inodes_per_group;

    // calculate the start of the inode table for the group it's in
    *block = ext2->gd[group].bg_inode_table;

    // add the offset of the inode within the group
    size_t offset = (num % EXT2_INODES_PER_GROUP(ext2->sb)) * EXT2_INODE_SIZE(ext2->sb);
    *block_offset = offset % EXT2_BLOCK_SIZE(ext2->sb);
    *block += offset / EXT2_BLOCK_SIZE(ext2->sb);
}

int ext2_load_inode(ext2_t *ext2, inodenum_t num, struct ext2_inode *inode)
{
    int err;

    LTRACEF("num %d, inode %p\n", num, inode);

    if (!num || num > ext2->sb.s_inodes_count)
        return -1;

    blocknum_t bnum;
    size_t block_offset;
    get_inode_addr(ext2, num, &bnum, &block_offset);

    LTRACEF("bnum %u, offset %zd\n", bnum, block_offset);

    /* get a pointer to the cache block */
    void *cache_ptr;
    err = bcache_get_block(ext2->cache, &cache_ptr, bnum);
    if (err < 0)
        return err;

    /* copy the inode out */
    memcpy(inode, (uint8_t *)cache_ptr + block_offset, sizeof(struct ext2_inode));

    /* put the cache block */
    bcache_put_block(ext2->cache, bnum);

    /* endian swap it */
    endian_swap_inode(inode);

    LTRACEF("read inode: mode 0x%x, size %d\n", inode->i_mode, inode->i_size);

    return 0;
}

static const struct fs_api ext2_api = {
    .mount = ext2_mount,
    .unmount = ext2_unmount,
    .open = ext2_open_file,
    .stat = ext2_stat_file,
    .read = ext2_read_file,
    .close = ext2_close_file,
    .opendir = ext2_open_directory,
    .readdir = ext2_read_directory,
    .closedir = ext2_close_directory
};

void ext2_init(void)
{
    fs_register_type("ext2", &ext2_api);
}
