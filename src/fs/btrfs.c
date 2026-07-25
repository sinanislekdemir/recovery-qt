/*

    File: btrfs.c

    Copyright (C) 2011 Christophe GRENIER <grenier@cgsecurity.org>
    Modified 2026 by Sinan Islekdemir <sinan@islekdemir.com>
  
    This software is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation; either version 2 of the License, or
    (at your option) any later version.
  
    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.
  
    You should have received a copy of the GNU General Public License along
    with this program; if not, write the Free Software Foundation, Inc., 51
    Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.

 */
#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include <stdio.h>
#ifdef HAVE_STDLIB_H
#include <stdlib.h>
#endif
#ifdef HAVE_STRING_H
#include <string.h>
#endif
#include "types.h"
#include "common.h"
#include "btrfs.h"
#include "fnctdsk.h"
#include "log.h"
#include "guid_cpy.h"

static int test_btrfs(const struct btrfs_super_block *sb);

static void set_btrfs_info(const struct btrfs_super_block *sb, partition_t *partition) {
  partition->upart_type = UP_BTRFS;
  partition->blocksize = le32(sb->dev_item.sector_size);
  set_part_name(partition, sb->label, sizeof(sb->label));
  snprintf(partition->info, sizeof(partition->info), "btrfs blocksize=%u", partition->blocksize);
  if (le64(sb->bytenr) != partition->part_offset + BTRFS_SUPER_INFO_OFFSET) {
    strcat(partition->info, " Backup superblock");
  }
}

int check_btrfs(disk_t *disk_car, partition_t *partition) {
  unsigned char *buffer = (unsigned char *)MALLOC(BTRFS_SUPER_INFO_SIZE);
  if (disk_car->pread(disk_car, buffer, BTRFS_SUPER_INFO_SIZE, partition->part_offset + BTRFS_SUPER_INFO_OFFSET) !=
      BTRFS_SUPER_INFO_SIZE) {
    free(buffer);
    return 1;
  }
  if (test_btrfs((struct btrfs_super_block *)buffer) != 0) {
    free(buffer);
    return 1;
  }
  set_btrfs_info((struct btrfs_super_block *)buffer, partition);
  free(buffer);
  return 0;
}

int recover_btrfs(const disk_t *disk, const struct btrfs_super_block *sb, partition_t *partition, const int verbose,
                  const int dump_ind) {
  if (test_btrfs(sb) != 0)
    return 1;
  if (dump_ind != 0) {
    if (partition != NULL && disk != NULL)
      log_info("\nbtrfs magic value at %u/%u/%u\n", offset2cylinder(disk, partition->part_offset),
               offset2head(disk, partition->part_offset), offset2sector(disk, partition->part_offset));
    dump_log(sb, BTRFS_SUPER_INFO_SIZE);
  }
  if (partition == NULL)
    return 0;
  set_btrfs_info(sb, partition);
  partition->part_type_i386 = P_LINUX;
  partition->part_type_mac = PMAC_LINUX;
  partition->part_type_sun = PSUN_LINUX;
  partition->part_type_gpt = GPT_ENT_TYPE_LINUX_DATA;
  partition->part_size = (uint64_t)le64(sb->dev_item.total_bytes);
  guid_cpy(&partition->part_uuid, (const efi_guid_t *)&sb->fsid);
  if (verbose > 0) {
    log_info("\n");
  }
  partition->sborg_offset = BTRFS_SUPER_INFO_OFFSET;
  partition->sb_size = BTRFS_SUPER_INFO_SIZE;
  if (verbose > 0) {
    if (disk == NULL)
      log_info("recover_btrfs: part_size %lu\n",
               (long unsigned)(partition->part_size / le32(sb->dev_item.sector_size)));
    else
      log_info("recover_btrfs: part_size %lu\n", (long unsigned)(partition->part_size / disk->sector_size));
  }
  return 0;
}

static int test_btrfs(const struct btrfs_super_block *sb) {
  if (memcmp(&sb->magic, BTRFS_MAGIC, 8) != 0)
    return 1;
  if (le32(sb->dev_item.sector_size) == 0)
    return 1;
  return 0;
}

/* ====== tree walker ====== */

int btrfs_read_tree_block(disk_t *disk, uint64_t part_offset, uint32_t nodesize, uint64_t logical,
                          const struct btrfs_chunk_map_entry *chunk_map, int chunk_map_count, void *buf) {
  uint64_t physical = btrfs_logical_to_physical(chunk_map, chunk_map_count, logical);
  if (disk->pread(disk, buf, nodesize, part_offset + physical) != (int)nodesize) {
    log_error("btrfs: failed to read tree block at logical=%lu physical=%lu\n", (unsigned long)logical,
              (unsigned long)physical);
    return 1;
  }
  {
    const struct btrfs_header *hdr = (const struct btrfs_header *)buf;
    if (le64(hdr->bytenr) != logical) {
      log_error("btrfs: tree block bytenr mismatch: expected=%lu got=%lu\n", (unsigned long)logical,
                (unsigned long)le64(hdr->bytenr));
      return 1;
    }
  }
  return 0;
}

static int btrfs_keycmp(const struct btrfs_key *a, const struct btrfs_key *b) {
  if (a->objectid < b->objectid)
    return -1;
  if (a->objectid > b->objectid)
    return 1;
  if (a->type < b->type)
    return -1;
  if (a->type > b->type)
    return 1;
  if (a->offset < b->offset)
    return -1;
  if (a->offset > b->offset)
    return 1;
  return 0;
}

void disk_key_to_cpu(struct btrfs_key *key, const struct btrfs_disk_key *dk) {
  key->objectid = le64(dk->objectid);
  key->type = dk->type;
  key->offset = le64(dk->offset);
}

int btrfs_search_tree(disk_t *disk, uint64_t part_offset, uint32_t nodesize, uint64_t tree_root, uint8_t level,
                      const struct btrfs_key *key, const struct btrfs_chunk_map_entry *chunk_map, int chunk_map_count,
                      void *leaf_buf) {
  uint64_t cur_block;
  unsigned char *node_buf;
  int depth;

  (void)level;
  cur_block = tree_root;
  node_buf = (unsigned char *)MALLOC(nodesize);
  if (!node_buf)
    return -1;

  depth = 0;
  while (1) {
    if (depth > BTRFS_MAX_LEVEL) {
      log_error("btrfs: exceeded max tree depth searching key (%lu,%u,%lu)\n", (unsigned long)key->objectid, key->type,
                (unsigned long)key->offset);
      free(node_buf);
      return -1;
    }
    if (btrfs_read_tree_block(disk, part_offset, nodesize, cur_block, chunk_map, chunk_map_count, node_buf) != 0) {
      free(node_buf);
      return -1;
    }
    {
      const struct btrfs_header *hdr = (const struct btrfs_header *)node_buf;
      (void)hdr;
      if (hdr->level == 0) {
        const struct btrfs_leaf *leaf = (const struct btrfs_leaf *)node_buf;
        uint32_t nritems = le32(leaf->header.nritems);
        uint32_t lo = 0;
        uint32_t hi = nritems;
        while (lo < hi) {
          uint32_t mid = (lo + hi) / 2;
          struct btrfs_key item_key;
          disk_key_to_cpu(&item_key, &leaf->items[mid].key);
          if (btrfs_keycmp(key, &item_key) <= 0) {
            hi = mid;
          } else {
            lo = mid + 1;
          }
        }
        memcpy(leaf_buf, node_buf, nodesize);
        free(node_buf);
        if (lo > nritems)
          return (int)nritems;
        return (int)lo;
      } else {
        const struct btrfs_node *node = (const struct btrfs_node *)node_buf;
        uint32_t nritems = le32(node->header.nritems);
        uint32_t lo = 0;
        uint32_t hi = nritems;
        while (lo < hi) {
          uint32_t mid = (lo + hi) / 2;
          struct btrfs_key ptr_key;
          disk_key_to_cpu(&ptr_key, &node->ptrs[mid].key);
          if (btrfs_keycmp(key, &ptr_key) < 0) {
            hi = mid;
          } else {
            lo = mid + 1;
          }
        }
        if (lo == 0) {
          cur_block = le64(node->ptrs[0].blockptr);
        } else {
          cur_block = le64(node->ptrs[lo - 1].blockptr);
        }
      }
    }
    depth++;
  }
}

int btrfs_search_key_exact(disk_t *disk, uint64_t part_offset, uint32_t nodesize, uint64_t tree_root, uint8_t level,
                           const struct btrfs_key *key, const struct btrfs_chunk_map_entry *chunk_map,
                           int chunk_map_count, void *leaf_buf) {
  int slot =
      btrfs_search_tree(disk, part_offset, nodesize, tree_root, level, key, chunk_map, chunk_map_count, leaf_buf);
  if (slot < 0)
    return -1;
  {
    const struct btrfs_leaf *leaf = (const struct btrfs_leaf *)leaf_buf;
    uint32_t nritems = le32(leaf->header.nritems);
    if ((uint32_t)slot >= nritems)
      return -1;
    {
      struct btrfs_key item_key;
      disk_key_to_cpu(&item_key, &leaf->items[slot].key);
      if (btrfs_keycmp(key, &item_key) != 0)
        return -1;
    }
  }
  return slot;
}

/* ====== chunk map ====== */

static int add_chunk_map_entry(struct btrfs_chunk_map_entry **map, int *count, int *capacity, uint64_t logical,
                               uint64_t length, uint64_t physical, uint64_t type) {
  struct btrfs_chunk_map_entry *new_map;
  if (*count >= *capacity) {
    int new_cap = (*capacity == 0) ? 32 : *capacity * 2;
    new_map = (struct btrfs_chunk_map_entry *)realloc(*map, (size_t)new_cap * sizeof(struct btrfs_chunk_map_entry));
    if (!new_map) {
      log_error("btrfs: failed to allocate chunk map\n");
      return 1;
    }
    *map = new_map;
    *capacity = new_cap;
  }
  (*map)[*count].logical = logical;
  (*map)[*count].length = length;
  (*map)[*count].physical = physical;
  (*map)[*count].type = type;
  (*count)++;
  log_info("btrfs: chunk[%d] logical=%lu length=%lu physical=%lu type=0x%lx\n", *count - 1, (unsigned long)logical,
           (unsigned long)length, (unsigned long)physical, (unsigned long)type);
  return 0;
}

int btrfs_build_chunk_map(disk_t *disk, uint64_t part_offset, uint32_t nodesize, uint32_t sectorsize,
                          uint64_t chunk_root, uint8_t chunk_root_level, const uint8_t *sys_chunk_array,
                          uint32_t sys_chunk_array_size, struct btrfs_chunk_map_entry **map_out, int *count_out) {
  int capacity = 0;
  int count = 0;
  struct btrfs_chunk_map_entry *map = NULL;
  const uint8_t *cur;
  const uint8_t *end;

  log_info("btrfs: struct sizes header=%zu item=%zu disk_key=%zu chunk=%zu stripe=%zu\n", sizeof(struct btrfs_header),
           sizeof(struct btrfs_item), sizeof(struct btrfs_disk_key), sizeof(struct btrfs_chunk),
           sizeof(struct btrfs_stripe));
  *count_out = 0;

  cur = sys_chunk_array;
  end = sys_chunk_array + sys_chunk_array_size;
  while (cur + (int)sizeof(struct btrfs_disk_key) + (int)sizeof(struct btrfs_chunk) <= end) {
    const struct btrfs_disk_key *dkey = (const struct btrfs_disk_key *)cur;
    const struct btrfs_chunk *chunk;
    uint8_t key_type = dkey->type;
    uint16_t num_stripes;

    if (key_type != BTRFS_CHUNK_ITEM_KEY)
      break;
    chunk = (const struct btrfs_chunk *)(cur + sizeof(struct btrfs_disk_key));
    num_stripes = le16(chunk->num_stripes);
    log_info("btrfs: sys_chunk[%d] objectid=%lu offset=%lu length=%lu stripe_offset=%lu num_stripes=%u\n", count,
             (unsigned long)le64(dkey->objectid), (unsigned long)le64(dkey->offset), (unsigned long)le64(chunk->length),
             (unsigned long)le64(chunk->stripe.offset), num_stripes);
    if (num_stripes == 0)
      break;
    {
      uint32_t entry_size = (uint32_t)(sizeof(struct btrfs_disk_key) + sizeof(struct btrfs_chunk) +
                                       (num_stripes - 1) * sizeof(struct btrfs_stripe));
      if (cur + entry_size > end)
        break;
      if (add_chunk_map_entry(&map, &count, &capacity, le64(dkey->offset), le64(chunk->length),
                              le64(chunk->stripe.offset), le64(chunk->type)) != 0) {
        free(map);
        return 1;
      }
      cur += entry_size;
    }
  }

  log_info("btrfs: sys_chunk_array parsed %d entries\n", count);

  if (chunk_root != 0 && chunk_root_level < BTRFS_MAX_LEVEL && count > 0) {
    log_info("btrfs: reading chunk tree at root=%lu level=%u\n", (unsigned long)chunk_root, chunk_root_level);
    struct btrfs_key search_key;
    unsigned char *leaf;
    int item_idx;

    leaf = (unsigned char *)MALLOC(nodesize);
    if (!leaf) {
      log_error("btrfs: failed to allocate buffer for chunk tree\n");
      free(map);
      return 1;
    }

    search_key.objectid = BTRFS_FIRST_CHUNK_TREE_OBJECTID;
    search_key.type = BTRFS_CHUNK_ITEM_KEY;
    search_key.offset = 0;

    item_idx =
        btrfs_search_tree(disk, part_offset, nodesize, chunk_root, chunk_root_level, &search_key, map, count, leaf);
    if (item_idx >= 0) {
      const struct btrfs_leaf *l = (const struct btrfs_leaf *)leaf;
      uint32_t nritems = le32(l->header.nritems);
      uint32_t i;
      log_info("btrfs: chunk_tree leaf nritems=%u level=%u bytenr=%lu\n", nritems, l->header.level,
               (unsigned long)le64(l->header.bytenr));
      for (i = (uint32_t)item_idx; i < nritems; i++) {
        struct btrfs_key ik;
        disk_key_to_cpu(&ik, &l->items[i].key);
        if (ik.type == BTRFS_DEV_ITEM_KEY)
          continue;
        if (ik.type != BTRFS_CHUNK_ITEM_KEY)
          break;
        {
          uint32_t data_off = le32(l->items[i].offset);
          uint32_t data_size = le32(l->items[i].size);
          const unsigned char *data = (const unsigned char *)leaf + sizeof(struct btrfs_header) + data_off;
          log_info("btrfs: chunk_tree item[%u] objectid=%lu key=(%lu,%u,%lu) data_off=%u data_size=%u\n", i,
                   (unsigned long)ik.objectid, (unsigned long)ik.objectid, ik.type, (unsigned long)ik.offset, data_off,
                   data_size);
          if (data_size >= sizeof(struct btrfs_chunk)) {
            const struct btrfs_chunk *chunk = (const struct btrfs_chunk *)data;
            uint64_t chunk_type = le64(chunk->type);
            uint64_t chunk_length = le64(chunk->length);
            uint64_t stripe_phys = le64(chunk->stripe.offset);
            uint64_t profile = chunk_type & BTRFS_BLOCK_GROUP_PROFILE_MASK;
            uint16_t num_stripes = le16(chunk->num_stripes);
            if (chunk_length == 0 || chunk_length > (uint64_t)1 << 50 || stripe_phys > (uint64_t)1 << 50) {
              log_info("btrfs: skipping invalid chunk entry length=%lu phys=%lu\n", (unsigned long)chunk_length,
                       (unsigned long)stripe_phys);
              continue;
            }
            if (profile == 0 || profile == BTRFS_BLOCK_GROUP_DUP) {
              if (num_stripes >= 1 && data_size >= sizeof(struct btrfs_chunk)) {
                if (add_chunk_map_entry(&map, &count, &capacity, ik.offset, chunk_length, stripe_phys, chunk_type) !=
                    0) {
                  free(leaf);
                  free(map);
                  return 1;
                }
              }
            }
          }
        }
      }
    }
    free(leaf);
  }

  log_info("btrfs: built chunk map with %d entries\n", count);
  *map_out = map;
  *count_out = count;
  return 0;
}

uint64_t btrfs_logical_to_physical(const struct btrfs_chunk_map_entry *map, int count, uint64_t logical) {
  int i;
  if (!map || count == 0)
    return logical;
  for (i = 0; i < count; i++) {
    if (logical >= map[i].logical && logical < map[i].logical + map[i].length) {
      return map[i].physical + (logical - map[i].logical);
    }
  }
  return logical;
}
