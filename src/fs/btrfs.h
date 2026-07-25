/*

    File: btrfs.h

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
#ifndef _BTRFS_H
#define _BTRFS_H
#ifdef __cplusplus
extern "C" {
#endif

#define BTRFS_SUPER_INFO_OFFSET (64 * 1024)
#define BTRFS_SUPER_INFO_SIZE 4096

#define BTRFS_SUPER_MIRROR_MAX 3
#define BTRFS_SUPER_MIRROR_SHIFT 12
#define BTRFS_MAGIC "_BHRfS_M"

#define BTRFS_FSID_SIZE 16
#define BTRFS_UUID_SIZE 16

#define BTRFS_CSUM_SIZE 32
#define BTRFS_SYSTEM_CHUNK_ARRAY_SIZE 2048
#define BTRFS_LABEL_SIZE 256
#define BTRFS_NAME_LEN 255

#define BTRFS_MAX_LEVEL 8

#define BTRFS_ROOT_TREE_OBJECTID 1ULL
#define BTRFS_EXTENT_TREE_OBJECTID 2ULL
#define BTRFS_CHUNK_TREE_OBJECTID 3ULL
#define BTRFS_DEV_TREE_OBJECTID 4ULL
#define BTRFS_FS_TREE_OBJECTID 5ULL
#define BTRFS_ROOT_TREE_DIR_OBJECTID 6ULL
#define BTRFS_CSUM_TREE_OBJECTID 7ULL
#define BTRFS_ORPHAN_OBJECTID (-5ULL)

#define BTRFS_FIRST_FREE_OBJECTID 256ULL
#define BTRFS_LAST_FREE_OBJECTID (-256ULL)
#define BTRFS_FIRST_CHUNK_TREE_OBJECTID 256ULL

#define BTRFS_DEV_ITEMS_OBJECTID 1ULL

/* key types */
#define BTRFS_INODE_ITEM_KEY 1
#define BTRFS_INODE_REF_KEY 12
#define BTRFS_INODE_EXTREF_KEY 13
#define BTRFS_XATTR_ITEM_KEY 24
#define BTRFS_ORPHAN_ITEM_KEY 48
#define BTRFS_DIR_ITEM_KEY 84
#define BTRFS_DIR_INDEX_KEY 96
#define BTRFS_EXTENT_DATA_KEY 108
#define BTRFS_EXTENT_CSUM_KEY 128
#define BTRFS_ROOT_ITEM_KEY 132
#define BTRFS_ROOT_BACKREF_KEY 144
#define BTRFS_ROOT_REF_KEY 156
#define BTRFS_EXTENT_ITEM_KEY 168
#define BTRFS_METADATA_ITEM_KEY 169
#define BTRFS_TREE_BLOCK_REF_KEY 176
#define BTRFS_EXTENT_DATA_REF_KEY 178
#define BTRFS_SHARED_BLOCK_REF_KEY 182
#define BTRFS_SHARED_DATA_REF_KEY 184
#define BTRFS_BLOCK_GROUP_ITEM_KEY 192
#define BTRFS_DEV_EXTENT_KEY 204
#define BTRFS_DEV_ITEM_KEY 216
#define BTRFS_CHUNK_ITEM_KEY 228

/* extent compression types */
#define BTRFS_COMPRESS_NONE 0
#define BTRFS_COMPRESS_ZLIB 1
#define BTRFS_COMPRESS_LZO 2
#define BTRFS_COMPRESS_ZSTD 3

/* extent types */
#define BTRFS_FILE_EXTENT_INLINE 0
#define BTRFS_FILE_EXTENT_REG 1
#define BTRFS_FILE_EXTENT_PREALLOC 2

/* inode flags */
#define BTRFS_INODE_NODATASUM (1U << 0)
#define BTRFS_INODE_NODATACOW (1U << 1)
#define BTRFS_INODE_READONLY (1U << 2)
#define BTRFS_INODE_NOCOMPRESS (1U << 3)
#define BTRFS_INODE_PREALLOC (1U << 4)
#define BTRFS_INODE_SYNC (1U << 5)
#define BTRFS_INODE_IMMUTABLE (1U << 6)
#define BTRFS_INODE_APPEND (1U << 7)
#define BTRFS_INODE_NODUMP (1U << 8)
#define BTRFS_INODE_NOATIME (1U << 9)
#define BTRFS_INODE_DIRSYNC (1U << 10)
#define BTRFS_INODE_COMPRESS (1U << 11)

/* directory entry types */
#define BTRFS_FT_UNKNOWN 0
#define BTRFS_FT_REG_FILE 1
#define BTRFS_FT_DIR 2
#define BTRFS_FT_CHRDEV 3
#define BTRFS_FT_BLKDEV 4
#define BTRFS_FT_FIFO 5
#define BTRFS_FT_SOCK 6
#define BTRFS_FT_SYMLINK 7

/* block group type flags */
#define BTRFS_BLOCK_GROUP_DATA (1ULL << 0)
#define BTRFS_BLOCK_GROUP_SYSTEM (1ULL << 1)
#define BTRFS_BLOCK_GROUP_METADATA (1ULL << 2)
#define BTRFS_BLOCK_GROUP_RAID0 (1ULL << 3)
#define BTRFS_BLOCK_GROUP_RAID1 (1ULL << 4)
#define BTRFS_BLOCK_GROUP_DUP (1ULL << 5)
#define BTRFS_BLOCK_GROUP_RAID10 (1ULL << 6)
#define BTRFS_BLOCK_GROUP_RAID5 (1ULL << 7)
#define BTRFS_BLOCK_GROUP_RAID6 (1ULL << 8)
#define BTRFS_BLOCK_GROUP_RAID1C3 (1ULL << 9)
#define BTRFS_BLOCK_GROUP_RAID1C4 (1ULL << 10)

#define BTRFS_BLOCK_GROUP_TYPE_MASK (BTRFS_BLOCK_GROUP_DATA | BTRFS_BLOCK_GROUP_SYSTEM | BTRFS_BLOCK_GROUP_METADATA)

#define BTRFS_BLOCK_GROUP_PROFILE_MASK                                                                                 \
  (BTRFS_BLOCK_GROUP_RAID0 | BTRFS_BLOCK_GROUP_RAID1 | BTRFS_BLOCK_GROUP_RAID1C3 | BTRFS_BLOCK_GROUP_RAID1C4 |         \
   BTRFS_BLOCK_GROUP_RAID5 | BTRFS_BLOCK_GROUP_RAID6 | BTRFS_BLOCK_GROUP_DUP | BTRFS_BLOCK_GROUP_RAID10)

/* root item flags */
#define BTRFS_ROOT_SUBVOL_RDONLY (1ULL << 0)

#define BTRFS_HEADER_FLAG_WRITTEN (1ULL << 0)
#define BTRFS_HEADER_FLAG_RELOC (1ULL << 1)

struct btrfs_dev_item {
  uint64_t devid;
  uint64_t total_bytes;
  uint64_t bytes_used;
  uint32_t io_align;
  uint32_t io_width;
  uint32_t sector_size;
  uint64_t type;
  uint64_t generation;
  uint64_t start_offset;
  uint32_t dev_group;
  uint8_t seek_speed;
  uint8_t bandwidth;
  uint8_t uuid[BTRFS_UUID_SIZE];
  uint8_t fsid[BTRFS_UUID_SIZE];
} __attribute__((gcc_struct, __packed__));

struct btrfs_super_block {
  uint8_t csum[BTRFS_CSUM_SIZE];
  uint8_t fsid[BTRFS_FSID_SIZE];
  uint64_t bytenr;
  uint64_t flags;
  uint64_t magic;
  uint64_t generation;
  uint64_t root;
  uint64_t chunk_root;
  uint64_t log_root;
  uint64_t log_root_transid;
  uint64_t total_bytes;
  uint64_t bytes_used;
  uint64_t root_dir_objectid;
  uint64_t num_devices;
  uint32_t sectorsize;
  uint32_t nodesize;
  uint32_t leafsize;
  uint32_t stripesize;
  uint32_t sys_chunk_array_size;
  uint64_t chunk_root_generation;
  uint64_t compat_flags;
  uint64_t compat_ro_flags;
  uint64_t incompat_flags;
  uint16_t csum_type;
  uint8_t root_level;
  uint8_t chunk_root_level;
  uint8_t log_root_level;
  struct btrfs_dev_item dev_item;
  char label[BTRFS_LABEL_SIZE];
  uint64_t reserved[32];
  uint8_t sys_chunk_array[BTRFS_SYSTEM_CHUNK_ARRAY_SIZE];
} __attribute__((gcc_struct, __packed__));

/* ---- btrfs tree structures ---- */

struct btrfs_key {
  uint64_t objectid;
  uint8_t type;
  uint64_t offset;
} __attribute__((gcc_struct, __packed__));

struct btrfs_disk_key {
  uint64_t objectid;
  uint8_t type;
  uint64_t offset;
} __attribute__((gcc_struct, __packed__));

struct btrfs_header {
  uint8_t csum[BTRFS_CSUM_SIZE];
  uint8_t fsid[BTRFS_FSID_SIZE];
  uint64_t bytenr;
  uint64_t flags;
  uint8_t chunk_tree_uuid[BTRFS_UUID_SIZE];
  uint64_t generation;
  uint64_t owner;
  uint32_t nritems;
  uint8_t level;
} __attribute__((gcc_struct, __packed__));

struct btrfs_item {
  struct btrfs_disk_key key;
  uint32_t offset;
  uint32_t size;
} __attribute__((gcc_struct, __packed__));

struct btrfs_leaf {
  struct btrfs_header header;
  struct btrfs_item items[];
} __attribute__((gcc_struct, __packed__));

struct btrfs_key_ptr {
  struct btrfs_disk_key key;
  uint64_t blockptr;
  uint64_t generation;
} __attribute__((gcc_struct, __packed__));

struct btrfs_node {
  struct btrfs_header header;
  struct btrfs_key_ptr ptrs[];
} __attribute__((gcc_struct, __packed__));

struct btrfs_timespec {
  uint64_t sec;
  uint32_t nsec;
} __attribute__((gcc_struct, __packed__));

struct btrfs_inode_item {
  uint64_t generation;
  uint64_t transid;
  uint64_t size;
  uint64_t nbytes;
  uint64_t block_group;
  uint32_t nlink;
  uint32_t uid;
  uint32_t gid;
  uint32_t mode;
  uint64_t rdev;
  uint64_t flags;
  uint64_t sequence;
  uint64_t reserved[4];
  struct btrfs_timespec atime;
  struct btrfs_timespec ctime;
  struct btrfs_timespec mtime;
  struct btrfs_timespec otime;
} __attribute__((gcc_struct, __packed__));

struct btrfs_dir_item {
  struct btrfs_disk_key location;
  uint64_t transid;
  uint16_t data_len;
  uint16_t name_len;
  uint8_t type;
} __attribute__((gcc_struct, __packed__));

struct btrfs_root_item {
  struct btrfs_inode_item inode;
  uint64_t generation;
  uint64_t root_dirid;
  uint64_t bytenr;
  uint64_t byte_limit;
  uint64_t bytes_used;
  uint64_t last_snapshot;
  uint64_t flags;
  uint32_t refs;
  struct btrfs_disk_key drop_progress;
  uint8_t drop_level;
  uint8_t level;
  uint64_t generation_v2;
  uint8_t uuid[BTRFS_UUID_SIZE];
  uint8_t parent_uuid[BTRFS_UUID_SIZE];
  uint8_t received_uuid[BTRFS_UUID_SIZE];
  uint64_t ctransid;
  uint64_t otransid;
  uint64_t stransid;
  uint64_t rtransid;
  struct btrfs_timespec ctime;
  struct btrfs_timespec otime;
  struct btrfs_timespec stime;
  struct btrfs_timespec rtime;
  uint64_t reserved[8];
} __attribute__((gcc_struct, __packed__));

struct btrfs_stripe {
  uint64_t devid;
  uint64_t offset;
  uint8_t dev_uuid[BTRFS_UUID_SIZE];
} __attribute__((gcc_struct, __packed__));

struct btrfs_chunk {
  uint64_t length;
  uint64_t owner;
  uint64_t stripe_len;
  uint64_t type;
  uint32_t io_align;
  uint32_t io_width;
  uint32_t sector_size;
  uint16_t num_stripes;
  uint16_t sub_stripes;
  struct btrfs_stripe stripe;
} __attribute__((gcc_struct, __packed__));

struct btrfs_file_extent_item {
  uint64_t generation;
  uint64_t ram_bytes;
  uint8_t compression;
  uint8_t encryption;
  uint16_t other_encoding;
  uint8_t type;
  uint64_t disk_bytenr;
  uint64_t disk_num_bytes;
  uint64_t offset;
  uint64_t num_bytes;
} __attribute__((gcc_struct, __packed__));

struct btrfs_inode_ref {
  uint64_t index;
  uint16_t name_len;
} __attribute__((gcc_struct, __packed__));

struct btrfs_extent_data_ref {
  uint64_t root;
  uint64_t objectid;
  uint64_t offset;
  uint32_t count;
} __attribute__((gcc_struct, __packed__));

struct btrfs_root_backup {
  uint64_t tree_root;
  uint64_t tree_root_gen;
  uint64_t chunk_root;
  uint64_t chunk_root_gen;
  uint64_t extent_root;
  uint64_t extent_root_gen;
  uint64_t fs_root;
  uint64_t fs_root_gen;
  uint64_t dev_root;
  uint64_t dev_root_gen;
  uint64_t csum_root;
  uint64_t csum_root_gen;
  uint64_t total_bytes;
  uint64_t bytes_used;
  uint64_t num_devices;
  uint64_t unused_64[4];
  uint8_t tree_root_level;
  uint8_t chunk_root_level;
  uint8_t extent_root_level;
  uint8_t fs_root_level;
  uint8_t dev_root_level;
  uint8_t csum_root_level;
  uint8_t unused_8[10];
} __attribute__((gcc_struct, __packed__));

#define BTRFS_NUM_BACKUP_ROOTS 4

/* ---- chunk map entry (in-memory) ---- */
struct btrfs_chunk_map_entry {
  uint64_t logical;
  uint64_t length;
  uint64_t physical;
  uint64_t type;
};

int check_btrfs(disk_t *disk_car, partition_t *partition);

int recover_btrfs(const disk_t *disk_car, const struct btrfs_super_block *sb, partition_t *partition, const int verbose,
                  const int dump_ind);

/* internal helpers exposed for the directory driver */
int btrfs_read_tree_block(disk_t *disk, uint64_t part_offset, uint32_t nodesize, uint64_t logical,
                          const struct btrfs_chunk_map_entry *chunk_map, int chunk_map_count, void *buf);
int btrfs_search_tree(disk_t *disk, uint64_t part_offset, uint32_t nodesize, uint64_t tree_root, uint8_t level,
                      const struct btrfs_key *key, const struct btrfs_chunk_map_entry *chunk_map, int chunk_map_count,
                      void *leaf_buf);
int btrfs_search_key_exact(disk_t *disk, uint64_t part_offset, uint32_t nodesize, uint64_t tree_root, uint8_t level,
                           const struct btrfs_key *key, const struct btrfs_chunk_map_entry *chunk_map,
                           int chunk_map_count, void *leaf_buf);
void disk_key_to_cpu(struct btrfs_key *key, const struct btrfs_disk_key *dk);
int btrfs_build_chunk_map(disk_t *disk, uint64_t part_offset, uint32_t nodesize, uint32_t sectorsize,
                          uint64_t chunk_root, uint8_t chunk_root_level, const uint8_t *sys_chunk_array,
                          uint32_t sys_chunk_array_size, struct btrfs_chunk_map_entry **map_out, int *count_out);
uint64_t btrfs_logical_to_physical(const struct btrfs_chunk_map_entry *map, int count, uint64_t logical);

#ifdef __cplusplus
} /* closing brace for extern "C" */
#endif
#endif
