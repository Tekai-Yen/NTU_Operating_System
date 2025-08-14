#pragma once

#include "spinlock.h"
#include "types.h"
#include "list.h"
#include "fs.h"
#include "sleeplock.h"

// struct run {
//   struct run *next;
// };

/**
 * struct slab - Represents a slab in the slab allocator.
 * @freelist: Linked list of free objects.
 */

struct run {
  struct run *next;
};

struct slab {
  void *freelist;         // 使用 void* 替代 struct run*
  struct list_head list;  // 用於管理 slab 的鏈結
};

/**
 * struct kmem_cache - Represents a cache of slabs.
 * @name: Cache name (e.g., "file").
 * @object_size: Size of a single object.
 * @lock: Lock for cache management.
 */
struct kmem_cache {
  char name[MP2_CACHE_MAX_NAME];
  uint object_size;          // 單一物件大小
  struct spinlock lock;      // 同步鎖
  
  // Linux 風格的鏈結串列
  struct list_head full;     // 已滿 slabs
  struct list_head partial;  // 部分使用 slabs
  struct list_head free;     // 空閒 slabs
  
  // 內部碎裂最佳化 (加分項目)
  void *buf;                 // kmem_cache 內部可用空間起始位置
  uint buf_size;             // 可用內部空間大小
  void *in_cache_freelist;   // 內部 freelist
};

/**
 * kmem_cache_create - Create a new slab cache.
 * @name: The name of the cache.
 * @object_size: The size of each object in the cache.
 *
 * Return: A pointer to the new cache.
 */
struct kmem_cache *kmem_cache_create(char *name, uint object_size);

/**
 * kmem_cache_destroy - Destroy a slab cache.
 * @cache: The cache to be destroyed.
 */
void kmem_cache_destroy(struct kmem_cache *cache);

/**
 * kmem_cache_alloc - Allocate an object from a slab cache.
 * @cache: The cache to allocate from.
 *
 * Return: A pointer to the allocated object.
 */
void *kmem_cache_alloc(struct kmem_cache *cache);

/**
 * kmem_cache_free - Free an object back to its slab cache.
 * @cache: The cache to free to.
 * @obj: The object to free.
 */
void kmem_cache_free(struct kmem_cache *cache, void *obj);

/**
 * print_kmem_cache - Print the details of a kmem_cache.
 * @cache: The cache to print.
 * @print_fn: Function to print each object in the cache. If NULL (0) is given, will skip object printing part.
 */
void print_kmem_cache(struct kmem_cache *cache, void (*print_fn)(void *));
