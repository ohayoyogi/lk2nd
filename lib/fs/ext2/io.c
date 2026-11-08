/*
 * Copyright (c) 2007 Travis Geiselbrecht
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
#include <debug.h>
#include "ext2_priv.h"

#define LOCAL_TRACE 0

int ext2_read_block(ext2_t *ext2, void *buf, blocknum_t bnum)
{
    return bcache_read_block(ext2->cache, buf, bnum);
}

int ext2_get_block(ext2_t *ext2, void **ptr, blocknum_t bnum)
{
    return bcache_get_block(ext2->cache, ptr, bnum);
}

int ext2_put_block(ext2_t *ext2, blocknum_t bnum)
{
    return bcache_put_block(ext2->cache, bnum);
}

static int ext2_calculate_block_pointer_pos(ext2_t *ext2, blocknum_t block_to_find, uint32_t *level, uint32_t pos[])
{
    uint32_t block_ptr_per_block, block_ptr_per_2nd_block;

    // XXX optimize this

    // See if it's in the direct blocks
    if (block_to_find < EXT2_NDIR_BLOCKS) {
        *level = 0;
        pos[0] = block_to_find;
        return 0;
    }

    block_ptr_per_block = EXT2_ADDR_PER_BLOCK(ext2->sb);
    block_to_find -= EXT2_NDIR_BLOCKS;
    // See if it's in the first indirect block
    if (block_to_find < block_ptr_per_block) {
        *level = 1;
        pos[0] = EXT2_IND_BLOCK;
        pos[1] = block_to_find;
        return 0;
    }

    block_to_find -= block_ptr_per_block;
    block_ptr_per_2nd_block = block_ptr_per_block * block_ptr_per_block;
    // See if it's in the second indirect block
    if (block_to_find < (block_ptr_per_2nd_block)) {
        *level = 2;
        pos[0] = EXT2_DIND_BLOCK;
        pos[1] = block_to_find / block_ptr_per_block;
        pos[2] = block_to_find % block_ptr_per_block;
        return 0;
    }

    block_to_find -= block_ptr_per_2nd_block;
    // See if it's in the third indirect block
    if (block_to_find < (block_ptr_per_2nd_block * block_ptr_per_block)) {
        *level = 3;
        pos[0] = EXT2_TIND_BLOCK;
        pos[1] = block_to_find / block_ptr_per_2nd_block;
        pos[2] = (block_to_find % block_ptr_per_2nd_block) / block_ptr_per_block;
        pos[3] = (block_to_find % block_ptr_per_2nd_block) % block_ptr_per_block;
        return 0;
    }

    // The block requested must be too big.
    return -1;
}

// This function returns a pointer to the cache block that corresponds to the indirect block pointer.
int ext2_get_indirect_block_pointer_cache_block(ext2_t *ext2, struct ext2_inode *inode, blocknum_t **cache_block, uint32_t level, uint32_t pos[], uint *block_loaded)
{
    uint32_t current_level = 0;
    uint current_block = 0, last_block;
    blocknum_t *block = NULL;
    int err;

    if ((level > 3) || (level == 0)) {
        err = -1;
        goto error;
    }

    // Dig down into the indirect blocks. When done, current_block should point to the target.
    while (current_level < level) {
        if (current_level == 0) {
            // read the direct block, simulates a prior loop
            current_block = LE32(inode->i_block[pos[0]]);
        }

        if (current_block == 0) {
            err = 1;
            goto error;
        }

        last_block = current_block;
        current_level++;
        *block_loaded = current_block;

        err = ext2_get_block(ext2, (void **)(void *)&block, current_block);
        if (err < 0) {
            goto error;
        }

        if (current_level < level) {
            current_block = LE32(block[pos[current_level]]);
            ext2_put_block(ext2, last_block);
        }
    }

    *cache_block = block;
    return 0;

error:
    *cache_block = NULL;
    *block_loaded = 0;
    return err;
}

/* translate a file block to a physical block */
static blocknum_t legacy_block(ext2_t *ext2, struct ext2_inode *inode, uint fileblock)
{
    int err;
    blocknum_t block;

    LTRACEF("inode %p, fileblock %u\n", inode, fileblock);

    uint32_t pos[4];
    uint32_t level = 0;
    if (ext2_calculate_block_pointer_pos(ext2, fileblock, &level, pos) < 0)
        return (blocknum_t)-1;

    LTRACEF("level %d, pos 0x%x 0x%x 0x%x 0x%x\n", level, pos[0], pos[1], pos[2], pos[3]);

    if (level == 0) {
        /* direct block, just return it directly */
        block = LE32(inode->i_block[fileblock]);
    } else {
        /* at least one level of indirection, get a pointer to the final indirect block table and dereference it */
        blocknum_t *ind_table;
        blocknum_t phys_block;
        err = ext2_get_indirect_block_pointer_cache_block(ext2, inode, &ind_table, level, pos, &phys_block);
        if (err < 0)
            return (blocknum_t)-1;
        if (err > 0)
            return 0;

        /* dereference the final entry in the final table */
        block = LE32(ind_table[pos[level]]);
        LTRACEF("block %u, indirect_block %u\n", block, phys_block);

        /* release the ref on the cache block */
        ext2_put_block(ext2, phys_block);
    }

    LTRACEF("returning %u\n", block);

    return block;
}

/* Parse little-endian extent records without relying on structure alignment. */
static uint16_t ex16(const uint8_t *p)
{
    return p[0] | (uint16_t)p[1] << 8;
}

static uint32_t ex32(const uint8_t *p)
{
    return ex16(p) | (uint32_t)ex16(p + 2) << 16;
}

/* 0 is a hole, UINT32_MAX is an error (not a valid block on supported volumes). */
static blocknum_t extent_block(ext2_t *fs, struct ext2_inode *inode, uint32_t logical)
{
    const uint8_t *node = (const uint8_t *)inode->i_block;
    uint8_t *buffer = NULL;
    size_t size = sizeof(inode->i_block);
    unsigned int depth = ex16(node + 6), expected = depth;
    blocknum_t result = (blocknum_t)-1;

    if (depth > 5)
        return result;
    for (;;) {
        unsigned int count = ex16(node + 2), max = ex16(node + 4), i;
        const uint8_t *chosen = NULL;
        uint32_t previous = 0;
        if (ex16(node) != EXT4_EXT_MAGIC || ex16(node + 6) != expected ||
            !max || max > (size - 12) / 12 || count > max)
            break;
        for (i = 0; i < count; i++) {
            const uint8_t *record = node + 12 + i * 12;
            uint32_t start = ex32(record);
            if (i && start <= previous)
                goto out;
            previous = start;
            if (start <= logical)
                chosen = record;
        }
        if (!chosen) {
            result = 0;
            break;
        }
        if (!expected) {
            uint32_t start = ex32(chosen), length = ex16(chosen + 4);
            uint32_t blocks = length > 32768 ? length - 32768 : length;
            uint32_t physical = ex32(chosen + 8);
            if (!length)
                break;
            if (logical - start >= blocks || length > 32768) {
                result = 0;
                break;
            }
            if (ex16(chosen + 6) || !physical ||
                (uint64_t)physical + blocks > fs->sb.s_blocks_count)
                break;
            result = physical + logical - start;
            break;
        }
        uint32_t child = ex32(chosen + 4);
        if (ex16(chosen + 8) || !child || child >= fs->sb.s_blocks_count)
            break;
        if (!buffer) {
            buffer = malloc(EXT2_BLOCK_SIZE(fs->sb));
            if (!buffer)
                break;
        }
        if (ext2_read_block(fs, buffer, child) < 0)
            break;
        node = buffer;
        size = EXT2_BLOCK_SIZE(fs->sb);
        expected--;
    }
out:
    free(buffer);
    return result;
}

static blocknum_t file_block_to_fs_block(ext2_t *fs, struct ext2_inode *inode, uint fileblock)
{
    if (inode->i_flags & EXT4_EXTENTS_FL)
        return extent_block(fs, inode, fileblock);
    return legacy_block(fs, inode, fileblock);
}

ssize_t ext2_read_inode(ext2_t *fs, struct ext2_inode *inode, void *buf,
                        off_t offset, size_t len)
{
    off_t size = ext2_file_len(fs, inode);
    size_t done = 0, bs = EXT2_BLOCK_SIZE(fs->sb);
    uint8_t *temp;
    if (offset < 0 || size < 0)
        return -1;
    if (offset >= size)
        return 0;
    if (len > (uint64_t)(size - offset))
        len = size - offset;
    temp = malloc(bs);
    if (!temp)
        return -1;
    while (done < len) {
        uint64_t logical = (uint64_t)offset / bs;
        size_t within = offset % bs;
        size_t amount = MIN(len - done, bs - within);
        blocknum_t physical;
        if (logical > 0xffffffffU)
            goto fail;
        physical = file_block_to_fs_block(fs, inode, logical);
        if (physical == (blocknum_t)-1 || physical >= fs->sb.s_blocks_count)
            goto fail;
        if (!physical)
            memset(temp, 0, bs);
        else if (ext2_read_block(fs, temp, physical) < 0)
            goto fail;
        memcpy((uint8_t *)buf + done, temp + within, amount);
        done += amount;
        offset += amount;
    }
    free(temp);
    return done;
fail:
    free(temp);
    return -1;
}
