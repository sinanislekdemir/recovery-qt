/*

    File: btrfs_dir.c

    Copyright (C) 2026 Sinan Islekdemir <sinan@islekdemir.com>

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
#ifdef HAVE_ERRNO_H
#include <errno.h>
#endif

#include <zlib.h>
#include <zstd.h>
#include <lzo/lzo1x.h>

#include "types.h"
#include "common.h"
#include "dir.h"
#include "btrfs.h"
#include "btrfs_inc.h"
#include "btrfs_dir.h"
#include "log.h"
#include "setdate.h"

#define BTRFS_READ_BUF_SIZE (1024 * 1024)

static void dir_partition_btrfs_close(dir_data_t *dir_data);
static int btrfs_get_dir(disk_t *disk_car, const partition_t *partition, dir_data_t *dir_data,
                         const unsigned long int inode, file_info_t *dir_list);
static copy_file_t btrfs_copy_file(disk_t *disk_car, const partition_t *partition, dir_data_t *dir_data,
                                   const file_info_t *file);

static unsigned int btrfs_dir_type_to_mode(uint8_t type) {
  switch (type) {
  case BTRFS_FT_REG_FILE:
    return LINUX_S_IFREG;
  case BTRFS_FT_DIR:
    return LINUX_S_IFDIR;
  case BTRFS_FT_CHRDEV:
    return LINUX_S_IFCHR;
  case BTRFS_FT_BLKDEV:
    return LINUX_S_IFBLK;
  case BTRFS_FT_FIFO:
    return LINUX_S_IFIFO;
  case BTRFS_FT_SOCK:
    return LINUX_S_IFSOCK;
  case BTRFS_FT_SYMLINK:
    return LINUX_S_IFLNK;
  default:
    return 0;
  }
}

static int btrfs_decompress_zlib(const unsigned char *src, unsigned int src_len, unsigned char *dst, uint64_t dst_len) {
  z_stream strm;
  int ret;
  memset(&strm, 0, sizeof(strm));
  strm.next_in = (Bytef *)src;
  strm.avail_in = src_len;
  strm.next_out = dst;
  strm.avail_out = (uInt)dst_len;
  ret = inflateInit2(&strm, 15 + 32);
  if (ret != Z_OK)
    return 1;
  ret = inflate(&strm, Z_FINISH);
  inflateEnd(&strm);
  if (ret != Z_STREAM_END || strm.total_out != dst_len)
    return 1;
  return 0;
}

static int btrfs_decompress_zstd(const unsigned char *src, unsigned int src_len, unsigned char *dst, uint64_t dst_len) {
  size_t out = ZSTD_decompress(dst, (size_t)dst_len, src, (size_t)src_len);
  if (ZSTD_isError(out) || out != (size_t)dst_len)
    return 1;
  return 0;
}

static int btrfs_decompress_lzo(const unsigned char *src, unsigned int src_len, unsigned char *dst, uint64_t dst_len) {
  lzo_uint out_len = (lzo_uint)dst_len;
  unsigned char wrkmem[LZO1X_MEM_DECOMPRESS];
  int ret = lzo1x_decompress_safe(src, (lzo_uint)src_len, dst, &out_len, wrkmem);
  if (ret != LZO_E_OK || out_len != (lzo_uint)dst_len)
    return 1;
  return 0;
}

static int btrfs_decompress_pages(const unsigned char *compressed_data, uint64_t compressed_size, uint8_t compression,
                                  unsigned char *decompressed_data, uint64_t decompressed_size, uint32_t sectorsize) {
  uint64_t remaining_out;
  uint64_t page;
  uint64_t max_pages;

  if (compression == BTRFS_COMPRESS_NONE) {
    memcpy(decompressed_data, compressed_data, (size_t)decompressed_size);
    return 0;
  }

  remaining_out = decompressed_size;
  page = 0;
  max_pages = (decompressed_size + sectorsize - 1) / sectorsize;

  while (remaining_out > 0 && page < max_pages) {
    uint64_t disk_off = page * sectorsize;
    uint64_t page_out = (remaining_out > sectorsize) ? sectorsize : remaining_out;
    const unsigned char *page_src;
    unsigned int page_src_len;

    if (disk_off >= compressed_size) {
      memset(decompressed_data + page * sectorsize, 0, (size_t)page_out);
      remaining_out -= page_out;
      page++;
      continue;
    }

    page_src = compressed_data + disk_off;
    page_src_len =
        (unsigned int)((compressed_size - disk_off > sectorsize) ? sectorsize : (compressed_size - disk_off));

    switch (compression) {
    case BTRFS_COMPRESS_ZLIB:
      if (btrfs_decompress_zlib(page_src, page_src_len, decompressed_data + page * sectorsize, page_out) != 0)
        return 1;
      break;
    case BTRFS_COMPRESS_LZO:
      if (btrfs_decompress_lzo(page_src, page_src_len, decompressed_data + page * sectorsize, page_out) != 0)
        return 1;
      break;
    case BTRFS_COMPRESS_ZSTD:
      if (btrfs_decompress_zstd(page_src, page_src_len, decompressed_data + page * sectorsize, page_out) != 0)
        return 1;
      break;
    default:
      return 1;
    }
    remaining_out -= page_out;
    page++;
  }
  return 0;
}

static void dir_partition_btrfs_close(dir_data_t *dir_data) {
  struct btrfs_dir_struct *ls = (struct btrfs_dir_struct *)dir_data->private_dir_data;
  if (ls) {
    free(ls->chunk_map);
    free(ls);
  }
}

static void add_file_entry(file_info_t *list, const char *name, uint16_t name_len, uint64_t ino, uint32_t mode,
                           uint64_t size, uint64_t atime_sec, uint64_t mtime_sec, uint64_t ctime_sec,
                           unsigned int status) {
  file_info_t *new_file;
  new_file = (file_info_t *)MALLOC(sizeof(*new_file));
  new_file->name = (char *)MALLOC((size_t)name_len + 1);
  memcpy(new_file->name, name, name_len);
  new_file->name[name_len] = '\0';
  new_file->st_ino = (uint32_t)ino;
  new_file->st_mode = mode;
  new_file->st_uid = 0;
  new_file->st_gid = 0;
  new_file->st_size = size;
  new_file->td_atime = (time_t)atime_sec;
  new_file->td_mtime = (time_t)mtime_sec;
  new_file->td_ctime = (time_t)ctime_sec;
  new_file->status = status;
  td_list_add_tail(&new_file->list, &list->list);
}

static void read_inode_metadata(disk_t *disk_car, const partition_t *partition, uint32_t nodesize,
                                uint64_t fs_tree_root, const struct btrfs_chunk_map_entry *chunk_map,
                                int chunk_map_count, uint64_t ino, uint32_t *mode_out, uint64_t *size_out,
                                uint64_t *atime_out, uint64_t *mtime_out, uint64_t *ctime_out, uint32_t *nlink_out) {
  struct btrfs_key inode_key;
  unsigned char *inode_leaf;
  int inode_slot;

  inode_key.objectid = ino;
  inode_key.type = BTRFS_INODE_ITEM_KEY;
  inode_key.offset = 0;

  inode_leaf = (unsigned char *)MALLOC(nodesize);
  if (!inode_leaf)
    return;

  inode_slot = btrfs_search_key_exact(disk_car, partition->part_offset, nodesize, fs_tree_root, 0, &inode_key,
                                      chunk_map, chunk_map_count, inode_leaf);
  if (inode_slot >= 0) {
    const struct btrfs_leaf *il = (const struct btrfs_leaf *)inode_leaf;
    struct btrfs_key ik;
    disk_key_to_cpu(&ik, &il->items[inode_slot].key);
    if (ik.objectid == ino && ik.type == BTRFS_INODE_ITEM_KEY &&
        le32(il->items[inode_slot].size) >= sizeof(struct btrfs_inode_item)) {
      const struct btrfs_inode_item *ii =
          (const struct btrfs_inode_item *)((const unsigned char *)inode_leaf + sizeof(struct btrfs_header) +
                                            le32(il->items[inode_slot].offset));
      *mode_out = le32(ii->mode);
      *size_out = le64(ii->size);
      *atime_out = le64(ii->atime.sec);
      *mtime_out = le64(ii->mtime.sec);
      *ctime_out = le64(ii->ctime.sec);
      *nlink_out = le32(ii->nlink);
    }
  }
  free(inode_leaf);
}

static int btrfs_get_dir(disk_t *disk_car, const partition_t *partition, dir_data_t *dir_data,
                         const unsigned long int inode, file_info_t *dir_list) {
  struct btrfs_dir_struct *ls = (struct btrfs_dir_struct *)dir_data->private_dir_data;
  unsigned char *leaf;
  struct btrfs_key search_key;
  int slot;

  leaf = (unsigned char *)MALLOC(ls->nodesize);
  if (!leaf)
    return -1;

  search_key.objectid = (uint64_t)inode;
  search_key.type = BTRFS_DIR_INDEX_KEY;
  search_key.offset = 0;

  slot = btrfs_search_tree(disk_car, partition->part_offset, ls->nodesize, ls->fs_tree_root, 0, &search_key,
                           ls->chunk_map, ls->chunk_map_count, leaf);
  if (slot >= 0) {
    const struct btrfs_leaf *l = (const struct btrfs_leaf *)leaf;
    uint32_t nritems = le32(l->header.nritems);
    uint32_t i;
    for (i = (uint32_t)slot; i < nritems; i++) {
      struct btrfs_key ik;
      disk_key_to_cpu(&ik, &l->items[i].key);
      if (ik.objectid != (uint64_t)inode || ik.type != BTRFS_DIR_INDEX_KEY)
        break;
      {
        uint32_t data_off = le32(l->items[i].offset);
        uint32_t data_size = le32(l->items[i].size);
        uint32_t cur = 0;
        while (cur + sizeof(struct btrfs_dir_item) <= data_size) {
          const struct btrfs_dir_item *di =
              (const struct btrfs_dir_item *)((const unsigned char *)leaf + sizeof(struct btrfs_header) + data_off +
                                              cur);
          uint16_t name_len = le16(di->name_len);
          uint16_t data_len = le16(di->data_len);
          uint32_t total_len = (uint32_t)(sizeof(struct btrfs_dir_item) + name_len + data_len);
          if (cur + total_len > data_size)
            break;
          {
            const char *name = (const char *)((const unsigned char *)di + sizeof(struct btrfs_dir_item));
            uint64_t child_ino = le64(di->location.objectid);
            uint8_t dir_type = di->type;
            uint32_t mode = btrfs_dir_type_to_mode(dir_type);
            uint64_t size = 0;
            uint64_t atime_sec = 0;
            uint64_t mtime_sec = 0;
            uint64_t ctime_sec = 0;
            uint32_t nlink = 1;
            unsigned int status = 0;

            read_inode_metadata(disk_car, partition, ls->nodesize, ls->fs_tree_root, ls->chunk_map, ls->chunk_map_count,
                                child_ino, &mode, &size, &atime_sec, &mtime_sec, &ctime_sec, &nlink);
            if (nlink == 0)
              status = FILE_STATUS_DELETED;

            add_file_entry(dir_list, name, name_len, child_ino, mode, size, atime_sec, mtime_sec, ctime_sec, status);
          }
          cur += total_len;
        }
      }
    }
  }
  free(leaf);

  {
    struct btrfs_key orphan_key;
    unsigned char *orphan_leaf;
    int orphan_slot;

    orphan_leaf = (unsigned char *)MALLOC(ls->nodesize);
    if (orphan_leaf) {
      orphan_key.objectid = BTRFS_ORPHAN_OBJECTID;
      orphan_key.type = BTRFS_ORPHAN_ITEM_KEY;
      orphan_key.offset = 0;

      orphan_slot = btrfs_search_tree(disk_car, partition->part_offset, ls->nodesize, ls->fs_tree_root, 0, &orphan_key,
                                      ls->chunk_map, ls->chunk_map_count, orphan_leaf);
      if (orphan_slot >= 0) {
        const struct btrfs_leaf *ol = (const struct btrfs_leaf *)orphan_leaf;
        uint32_t nritems = le32(ol->header.nritems);
        uint32_t i;
        for (i = (uint32_t)orphan_slot; i < nritems; i++) {
          struct btrfs_key ok;
          disk_key_to_cpu(&ok, &ol->items[i].key);
          if (ok.type != BTRFS_ORPHAN_ITEM_KEY)
            break;
          {
            uint64_t orphan_ino = ok.offset;
            add_file_entry(dir_list, "<orphan>", 8, orphan_ino, LINUX_S_IFREG, 0, 0, 0, 0, FILE_STATUS_DELETED);
          }
        }
      }
      free(orphan_leaf);
    }
  }

  /* on first call (root directory), scan for deleted files from old roots + nlink==0 */
  if (!ls->deleted_scan_done && inode == (unsigned long)BTRFS_FIRST_FREE_OBJECTID) {
    int old_idx;

    ls->deleted_scan_done = 1;

    /* try listing root directory from each old FS tree */
    for (old_idx = 0; old_idx < ls->old_root_count; old_idx++) {
      struct btrfs_key search_key;
      unsigned char *old_leaf;
      int slot;

      old_leaf = (unsigned char *)MALLOC(ls->nodesize);
      if (!old_leaf)
        break;

      search_key.objectid = BTRFS_FIRST_FREE_OBJECTID;
      search_key.type = BTRFS_DIR_INDEX_KEY;
      search_key.offset = 0;

      slot = btrfs_search_tree(disk_car, partition->part_offset, ls->nodesize, ls->old_fs_roots[old_idx], 0,
                               &search_key, ls->chunk_map, ls->chunk_map_count, old_leaf);
      if (slot >= 0) {
        const struct btrfs_leaf *l = (const struct btrfs_leaf *)old_leaf;
        uint32_t nritems = le32(l->header.nritems);
        uint32_t i;
        for (i = (uint32_t)slot; i < nritems; i++) {
          struct btrfs_key ik;
          disk_key_to_cpu(&ik, &l->items[i].key);
          if (ik.objectid != (uint64_t)BTRFS_FIRST_FREE_OBJECTID || ik.type != BTRFS_DIR_INDEX_KEY)
            break;
          {
            uint32_t data_off = le32(l->items[i].offset);
            uint32_t data_size = le32(l->items[i].size);
            uint32_t cur = 0;
            while (cur + sizeof(struct btrfs_dir_item) <= data_size) {
              const struct btrfs_dir_item *di =
                  (const struct btrfs_dir_item *)((const unsigned char *)old_leaf + sizeof(struct btrfs_header) +
                                                  data_off + cur);
              uint16_t name_len = le16(di->name_len);
              uint16_t data_len = le16(di->data_len);
              uint32_t total_len = (uint32_t)(sizeof(struct btrfs_dir_item) + name_len + data_len);
              if (cur + total_len > data_size)
                break;
              {
                const char *name = (const char *)((const unsigned char *)di + sizeof(struct btrfs_dir_item));
                uint64_t child_ino = le64(di->location.objectid);
                uint8_t dir_type = di->type;
                uint32_t mode = btrfs_dir_type_to_mode(dir_type);
                uint64_t size = 0;
                uint64_t atime_sec = 0;
                uint64_t mtime_sec = 0;
                uint64_t ctime_sec = 0;
                uint32_t nlink = 1;

                read_inode_metadata(disk_car, partition, ls->nodesize, ls->old_fs_roots[old_idx], ls->chunk_map,
                                    ls->chunk_map_count, child_ino, &mode, &size, &atime_sec, &mtime_sec, &ctime_sec,
                                    &nlink);
                /* only add as deleted if inode does NOT exist in current tree */
                {
                  struct btrfs_key exist_key;
                  unsigned char *exist_leaf;
                  int exist_slot;
                  exist_key.objectid = child_ino;
                  exist_key.type = BTRFS_INODE_ITEM_KEY;
                  exist_key.offset = 0;
                  exist_leaf = (unsigned char *)MALLOC(ls->nodesize);
                  if (exist_leaf) {
                    exist_slot =
                        btrfs_search_key_exact(disk_car, partition->part_offset, ls->nodesize, ls->fs_tree_root, 0,
                                               &exist_key, ls->chunk_map, ls->chunk_map_count, exist_leaf);
                    free(exist_leaf);
                    if (exist_slot >= 0) {
                      /* file still exists in current tree — not deleted */
                      cur += total_len;
                      continue;
                    }
                  }
                }
                add_file_entry(dir_list, name, name_len, child_ino, mode, size, atime_sec, mtime_sec, ctime_sec,
                               FILE_STATUS_DELETED);
              }
              cur += total_len;
            }
          }
        }
      }
      free(old_leaf);
    }
  }

  return 0;
}

static copy_file_t btrfs_copy_file(disk_t *disk_car, const partition_t *partition, dir_data_t *dir_data,
                                   const file_info_t *file) {
  const struct btrfs_dir_struct *ls = (const struct btrfs_dir_struct *)dir_data->private_dir_data;
  FILE *f_out;
  char *new_file;
  copy_file_t error = CP_OK;
  unsigned char *leaf;
  unsigned char *read_buf;
  unsigned char *decomp_buf;
  struct btrfs_key search_key;
  int slot;

  f_out = fopen_local(&new_file, dir_data->local_dir, dir_data->current_directory);
  if (!f_out) {
    log_critical("Can't create file %s: %s\n", new_file, strerror(errno));
    free(new_file);
    return CP_CREATE_FAILED;
  }

  read_buf = (unsigned char *)MALLOC(BTRFS_READ_BUF_SIZE);
  decomp_buf = (unsigned char *)MALLOC(ls->sectorsize);
  leaf = (unsigned char *)MALLOC(ls->nodesize);
  if (!read_buf || !decomp_buf || !leaf) {
    free(leaf);
    free(decomp_buf);
    free(read_buf);
    free(new_file);
    fclose(f_out);
    return CP_NOMEM;
  }

  search_key.objectid = (uint64_t)file->st_ino;
  search_key.type = BTRFS_EXTENT_DATA_KEY;
  search_key.offset = 0;

  /* try current tree, then old trees for deleted files */
  {
    uint64_t tree_roots[BTRFS_NUM_BACKUP_ROOTS + 1];
    int root_count = 1;
    int root_idx;
    tree_roots[0] = ls->fs_tree_root;
    for (root_idx = 0; root_idx < ls->old_root_count && root_count < (int)(sizeof(tree_roots) / sizeof(tree_roots[0]));
         root_idx++)
      tree_roots[root_count++] = ls->old_fs_roots[root_idx];

    for (root_idx = 0; root_idx < root_count; root_idx++) {
      slot = btrfs_search_tree(disk_car, partition->part_offset, ls->nodesize, tree_roots[root_idx], 0, &search_key,
                               ls->chunk_map, ls->chunk_map_count, leaf);
      if (slot >= 0) {
        const struct btrfs_leaf *test_l = (const struct btrfs_leaf *)leaf;
        uint32_t test_nritems = le32(test_l->header.nritems);
        if ((uint32_t)slot < test_nritems) {
          struct btrfs_key test_key;
          disk_key_to_cpu(&test_key, &test_l->items[slot].key);
          if (test_key.objectid == search_key.objectid && test_key.type == search_key.type &&
              test_key.offset >= search_key.offset) {
            log_info("btrfs: copy_file ino=%u found extent in tree_root=%lu slot=%d\n", file->st_ino,
                     (unsigned long)tree_roots[root_idx], slot);
            break;
          }
        }
      }
      slot = -1;
    }
  }
  if (slot >= 0) {
    const struct btrfs_leaf *l = (const struct btrfs_leaf *)leaf;
    uint32_t nritems = le32(l->header.nritems);
    uint32_t i;
    uint64_t file_offset = 0;
    for (i = (uint32_t)slot; i < nritems && error == CP_OK; i++) {
      struct btrfs_key ik;
      disk_key_to_cpu(&ik, &l->items[i].key);
      log_info("btrfs: copy_file ino=%u item[%u] key=(%lu,%u,%lu) data_size=%u\n", file->st_ino, i,
               (unsigned long)ik.objectid, ik.type, (unsigned long)ik.offset, le32(l->items[i].size));
      if (ik.objectid != (uint64_t)file->st_ino || ik.type != BTRFS_EXTENT_DATA_KEY)
        break;
      {
        uint32_t data_off = le32(l->items[i].offset);
        uint32_t data_size = le32(l->items[i].size);
        const struct btrfs_file_extent_item *ei = NULL;
        if (data_size >= sizeof(struct btrfs_file_extent_item)) {
          ei = (const struct btrfs_file_extent_item *)((const unsigned char *)leaf + sizeof(struct btrfs_header) +
                                                       data_off);
        }
        if (!ei)
          continue;
        {
          uint8_t extent_type = ei->type;
          uint64_t extent_offset = le64(ei->offset);
          uint64_t extent_num_bytes = le64(ei->num_bytes);
          log_info("btrfs: copy_file ino=%u extent offset=%lu num_bytes=%lu type=%u compression=%u disk_bytenr=%lu\n",
                   file->st_ino, (unsigned long)extent_offset, (unsigned long)extent_num_bytes, extent_type,
                   ei->compression, (unsigned long)le64(ei->disk_bytenr));

          if (extent_offset > file_offset) {
            fseek(f_out, (long)extent_offset, SEEK_SET);
            file_offset = extent_offset;
          }

          if (extent_type == BTRFS_FILE_EXTENT_INLINE) {
            uint64_t inline_size;
            const unsigned char *inline_data;
            if (data_size <= sizeof(struct btrfs_file_extent_item))
              continue;
            inline_size = (uint64_t)(data_size - sizeof(struct btrfs_file_extent_item));
            if (inline_size > extent_num_bytes)
              inline_size = extent_num_bytes;
            inline_data = (const unsigned char *)leaf + sizeof(struct btrfs_header) + data_off +
                          sizeof(struct btrfs_file_extent_item);
            if (fwrite(inline_data, 1, (size_t)inline_size, f_out) != (size_t)inline_size) {
              error = CP_NOSPACE;
              break;
            }
            file_offset += inline_size;
          } else if (extent_type == BTRFS_FILE_EXTENT_REG) {
            uint64_t disk_bytenr = le64(ei->disk_bytenr);
            uint64_t disk_num_bytes = le64(ei->disk_num_bytes);
            uint8_t compression = ei->compression;

            if (disk_bytenr == 0) {
              fseek(f_out, (long)(extent_offset + extent_num_bytes), SEEK_SET);
              file_offset = extent_offset + extent_num_bytes;
            } else if (extent_num_bytes > 0) {
              uint64_t physical = btrfs_logical_to_physical(ls->chunk_map, ls->chunk_map_count, disk_bytenr);
              uint64_t bytes_left = disk_num_bytes;
              uint64_t pos = 0;

              while (bytes_left > 0) {
                uint64_t chunk = (bytes_left > BTRFS_READ_BUF_SIZE) ? BTRFS_READ_BUF_SIZE : bytes_left;
                if (disk_car->pread(disk_car, read_buf + pos, (unsigned int)chunk,
                                    partition->part_offset + physical + pos) != (int)chunk) {
                  error = CP_READ_FAILED;
                  break;
                }
                pos += chunk;
                bytes_left -= chunk;
              }
              if (error != CP_OK)
                break;

              if (compression != BTRFS_COMPRESS_NONE) {
                unsigned char *decomp_full = (unsigned char *)MALLOC((size_t)extent_num_bytes);
                if (!decomp_full) {
                  error = CP_NOMEM;
                  break;
                }
                if (btrfs_decompress_pages(read_buf, disk_num_bytes, compression, decomp_full, extent_num_bytes,
                                           ls->sectorsize) != 0) {
                  free(decomp_full);
                  log_error("btrfs: decompression failed for inode %u, type=%u, disk_num_bytes=%lu\n", file->st_ino,
                            compression, (unsigned long)disk_num_bytes);
                  error = CP_READ_FAILED;
                  break;
                }
                if (fwrite(decomp_full, 1, (size_t)extent_num_bytes, f_out) != (size_t)extent_num_bytes) {
                  free(decomp_full);
                  error = CP_NOSPACE;
                  break;
                }
                free(decomp_full);
              } else {
                if (fwrite(read_buf, 1, (size_t)extent_num_bytes, f_out) != (size_t)extent_num_bytes) {
                  error = CP_NOSPACE;
                  break;
                }
              }
              file_offset += extent_num_bytes;
            }
          } else if (extent_type == BTRFS_FILE_EXTENT_PREALLOC) {
            if (extent_offset + extent_num_bytes > file_offset)
              file_offset = extent_offset + extent_num_bytes;
          }
        }
      }
    }
  }

  free(leaf);
  free(decomp_buf);
  free(read_buf);

  if (error == CP_OK) {
    set_date(new_file, file->td_atime, file->td_mtime);
    (void)set_mode(new_file, file->st_mode);
  }
  fclose(f_out);
  free(new_file);
  return error;
}

dir_partition_t dir_partition_btrfs_init(disk_t *disk_car, const partition_t *partition, dir_data_t *dir_data,
                                         const int verbose) {
  unsigned char *sb_buf;
  const struct btrfs_super_block *sb;
  struct btrfs_dir_struct *ls;
  uint32_t nodesize;
  uint32_t sectorsize;
  uint64_t chunk_root;
  uint8_t chunk_root_level;
  uint64_t root_tree_root;
  uint64_t fs_tree_root = 0;
  const struct btrfs_root_backup *backups;
  int backup_idx;
  uint8_t root_tree_level;
  int chunk_map_count = 0;
  struct btrfs_chunk_map_entry *chunk_map = NULL;

  sb_buf = (unsigned char *)MALLOC(BTRFS_SUPER_INFO_SIZE);
  if (!sb_buf) {
    log_error("btrfs: failed to allocate superblock buffer\n");
    return DIR_PART_EIO;
  }

  if (disk_car->pread(disk_car, sb_buf, BTRFS_SUPER_INFO_SIZE, partition->part_offset + BTRFS_SUPER_INFO_OFFSET) !=
      BTRFS_SUPER_INFO_SIZE) {
    log_error("btrfs: failed to read superblock at offset=%lu\n",
              (unsigned long)(partition->part_offset + BTRFS_SUPER_INFO_OFFSET));
    free(sb_buf);
    return DIR_PART_EIO;
  }

  sb = (const struct btrfs_super_block *)sb_buf;
  if (memcmp(&sb->magic, BTRFS_MAGIC, 8) != 0) {
    log_error("btrfs: superblock magic mismatch\n");
    free(sb_buf);
    return DIR_PART_EIO;
  }

  sectorsize = le32(sb->sectorsize);
  nodesize = le32(sb->nodesize);
  chunk_root = le64(sb->chunk_root);
  chunk_root_level = sb->chunk_root_level;
  root_tree_root = le64(sb->root);
  root_tree_level = sb->root_level;

  log_info("btrfs: sectorsize=%u nodesize=%u chunk_root=%lu root=%lu root_level=%u chunk_root_level=%u "
           "sys_chunk_array_size=%u\n",
           sectorsize, nodesize, (unsigned long)chunk_root, (unsigned long)root_tree_root, root_tree_level,
           chunk_root_level, le32(sb->sys_chunk_array_size));

  if (sectorsize == 0 || nodesize == 0 || nodesize > BTRFS_READ_BUF_SIZE) {
    log_error("btrfs: invalid sectorsize=%u or nodesize=%u\n", sectorsize, nodesize);
    free(sb_buf);
    return DIR_PART_EIO;
  }

  if (btrfs_build_chunk_map(disk_car, partition->part_offset, nodesize, sectorsize, chunk_root, chunk_root_level,
                            sb->sys_chunk_array, le32(sb->sys_chunk_array_size), &chunk_map, &chunk_map_count) != 0) {
    log_error("btrfs: failed to build chunk map\n");
    free(sb_buf);
    return DIR_PART_EIO;
  }

  {
    struct btrfs_key root_key;
    unsigned char *root_leaf;
    int root_slot;

    root_key.objectid = BTRFS_FS_TREE_OBJECTID;
    root_key.type = BTRFS_ROOT_ITEM_KEY;
    root_key.offset = 0;

    root_leaf = (unsigned char *)MALLOC(nodesize);
    if (!root_leaf) {
      log_error("btrfs: failed to allocate root leaf buffer\n");
      free(chunk_map);
      free(sb_buf);
      return DIR_PART_EIO;
    }

    root_slot = btrfs_search_key_exact(disk_car, partition->part_offset, nodesize, root_tree_root, root_tree_level,
                                       &root_key, chunk_map, chunk_map_count, root_leaf);
    if (root_slot < 0) {
      log_error("btrfs: FS_TREE root item not found in root tree (root=%lu)\n", (unsigned long)root_tree_root);
      free(root_leaf);
      free(chunk_map);
      free(sb_buf);
      return DIR_PART_EIO;
    }

    {
      const struct btrfs_leaf *rl = (const struct btrfs_leaf *)root_leaf;
      const struct btrfs_item *item = &rl->items[root_slot];
      if (le32(item->size) >= sizeof(struct btrfs_root_item)) {
        const struct btrfs_root_item *ri =
            (const struct btrfs_root_item *)((const unsigned char *)root_leaf + sizeof(struct btrfs_header) +
                                             le32(item->offset));
        fs_tree_root = le64(ri->bytenr);
        log_info("btrfs: found FS_TREE at logical=%lu\n", (unsigned long)fs_tree_root);
      } else {
        log_error("btrfs: root item too small: size=%u expected=%zu\n", le32(item->size),
                  sizeof(struct btrfs_root_item));
      }
    }

    free(root_leaf);
  }

  if (fs_tree_root == 0) {
    log_error("btrfs: failed to locate FS_TREE root\n");
    free(chunk_map);
    free(sb_buf);
    return DIR_PART_EIO;
  }

  ls = (struct btrfs_dir_struct *)MALLOC(sizeof(*ls));
  ls->dir_list = NULL;
  ls->disk = disk_car;
  ls->partition = partition;
  ls->dir_data = dir_data;
  ls->root_tree_bytenr = root_tree_root;
  ls->fs_tree_root = fs_tree_root;
  ls->nodesize = nodesize;
  ls->sectorsize = sectorsize;
  ls->chunk_map = chunk_map;
  ls->chunk_map_count = chunk_map_count;
  ls->deleted_scan_done = 0;

  /* parse backup roots from superblock before freeing it */
  ls->old_root_count = 0;
  backups = (const struct btrfs_root_backup *)(sb_buf + sizeof(struct btrfs_super_block));
  for (backup_idx = 0; backup_idx < BTRFS_NUM_BACKUP_ROOTS; backup_idx++) {
    uint64_t old_fs_root = le64(backups[backup_idx].fs_root);
    if (old_fs_root != 0 && old_fs_root != fs_tree_root) {
      log_info("btrfs: backup root[%d] fs_root=%lu\n", backup_idx, (unsigned long)old_fs_root);
      if (ls->old_root_count < BTRFS_NUM_BACKUP_ROOTS)
        ls->old_fs_roots[ls->old_root_count++] = old_fs_root;
    }
  }

  free(sb_buf);

  strncpy(dir_data->current_directory, "/", sizeof(dir_data->current_directory));
  dir_data->current_inode = BTRFS_FIRST_FREE_OBJECTID;
  dir_data->param = FLAG_LIST_DELETED;
  dir_data->verbose = verbose;
  dir_data->capabilities = CAPA_LIST_DELETED;
  dir_data->get_dir = &btrfs_get_dir;
  dir_data->copy_file = &btrfs_copy_file;
  dir_data->close = &dir_partition_btrfs_close;
  dir_data->local_dir = NULL;
  dir_data->private_dir_data = ls;

  return DIR_PART_OK;
}
