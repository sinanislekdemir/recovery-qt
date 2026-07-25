/*

    File: btrfs_inc.h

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
#ifndef _BTRFS_INC_H
#define _BTRFS_INC_H
#ifdef __cplusplus
extern "C" {
#endif

#include "btrfs.h"

struct btrfs_dir_struct {
  file_info_t *dir_list;
  disk_t *disk;
  const partition_t *partition;
  dir_data_t *dir_data;
  uint64_t root_tree_bytenr;
  uint64_t fs_tree_root;
  uint64_t old_fs_roots[BTRFS_NUM_BACKUP_ROOTS];
  int old_root_count;
  uint32_t nodesize;
  uint32_t sectorsize;
  struct btrfs_chunk_map_entry *chunk_map;
  int chunk_map_count;
  int deleted_scan_done;
};

#ifdef __cplusplus
} /* closing brace for extern "C" */
#endif
#endif
