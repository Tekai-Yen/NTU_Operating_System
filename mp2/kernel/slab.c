#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "spinlock.h"
#include "riscv.h"
#include "defs.h"
#include "slab.h"
#include "debug.h"
#include "list.h"

static struct slab *create_slab(struct kmem_cache *cache);

void print_kmem_cache(struct kmem_cache *cache, void (*slab_obj_printer)(void *))
{
  if (!cache)
    return;
  
  debug("[slab] Starting print_kmem_cache\n"); // 調試訊息
  
  acquire(&cache->lock);

  // 印出 kmem_cache 狀態
  int in_cache_obj_count = 0;
  if (cache->buf && cache->buf_size > 0) {
    in_cache_obj_count = cache->buf_size / cache->object_size;
  }
  
  debug("[SLAB] kmem_cache { name: %s, object_size: %d, at: %p, in_cache_obj: %d }\n", 
        cache->name, cache->object_size, cache, in_cache_obj_count);
  
  // 印出 cache 內部物件 (如果有的話)
  if (in_cache_obj_count > 0) {
    debug("[SLAB]     [ cache slabs ]\n");
    debug("[SLAB]         [ slab %p ] { freelist: %p, nxt: %p }\n", 
          cache->buf, cache->in_cache_freelist, (void *)0);
    
    debug("[slab] Cache has %d internal objects\n", in_cache_obj_count);
    
    // 最多只印出幾個物件以避免超時
    int print_count = 0;
    void *ptr = cache->in_cache_freelist;
    while (ptr) {
      debug("[slab] Processing internal obj %d at %p\n", print_count, ptr);
      void *as_ptr = *((void **)ptr);
      
      debug("[SLAB]             [ idx %d ] { addr: %p, as_ptr: %p, as_obj: {", print_count, ptr, as_ptr);
      if (slab_obj_printer) {
        slab_obj_printer(ptr);
      }
      debug("} }\n");
      
      ptr = *((void **)ptr);
      print_count++;
      if (ptr == cache->in_cache_freelist) break; // 避免循環
    }
  }

  // 印出 partial slabs
  if (!list_empty(&cache->partial)) {
    debug("[SLAB]     [ partial slabs ]\n");
    debug("[slab] Found partial slabs, printing\n");
    
    int slab_count = 0;
    struct list_head *pos;
    list_for_each(pos, &cache->partial) {
      slab_count++;
    }
    debug("[slab] Total partial slabs: %d\n", slab_count);
    
    int proc_count = 0;
    list_for_each(pos, &cache->partial) {
      
      struct slab *s = list_entry(pos, struct slab, list);
      struct list_head *next_pos = pos->next;
      struct slab *next_s = next_pos == &cache->partial ? 0 : list_entry(next_pos, struct slab, list);
      
      debug("[SLAB]         [ slab %p ] { freelist: %p, nxt: %p }\n", s, s->freelist, next_s);
      
      // 計算物件起始位置
      void *first_obj = (void*)((char*)s + sizeof(struct slab));
      uint max_objs = (PGSIZE - sizeof(struct slab)) / cache->object_size;
      
      debug("[slab] Slab at %p has max %d objects, starting at %p\n", s, max_objs, first_obj);
      
      // 找出已分配的物件 (不在freelist中的)
      //int obj_printed = 0;
      for (uint i = 0; i < max_objs; i++) { 
        void *entry_addr = (void *)((char*)first_obj + (i * cache->object_size));
        
        // 檢查物件是否在freelist中
        //int in_freelist = 0;
        void *curr = s->freelist;
        int check_count = 0;
        
        while (curr && check_count < max_objs) {
          if (curr == entry_addr) {
            //in_freelist = 1;
            break;
          }
          curr = *(void**)curr;
          check_count++;
          if (!curr || curr == s->freelist) break; // 避免循環
        }
        
        // 只印出已分配的物件
        //if (!in_freelist) {
          //obj_printed++;
          debug("[slab] Found allocated object idx %d at %p\n", i, entry_addr);
          
          debug("[SLAB]             [ idx %d ] { addr: %p, as_ptr: %p, as_obj: {", i, entry_addr, *(void**)entry_addr);
          if (slab_obj_printer) {
            slab_obj_printer(entry_addr);
          }
          debug("} }\n");
        //}
      }
      
      proc_count++;
    }
  }

  // 如果需要，也可以印出 full 和 free slabs

  debug("[SLAB] print_kmem_cache end\n");
  debug("[slab] Finished print_kmem_cache\n"); // 調試訊息

  release(&cache->lock);
}

// 創建一個新的 slab
static struct slab *create_slab(struct kmem_cache *cache)
{
    debug("[slab] Creating new slab for cache %s\n", cache->name);
    
    struct slab *s = (struct slab *)kalloc();
    if (!s) {
        debug("[slab] Failed to allocate memory for slab\n");
        return 0;
    }
    
    // 初始化 slab 資料結構
    memset(s, 0, PGSIZE);
    INIT_LIST_HEAD(&s->list);
    
    // 計算 slab 能放多少物件
    uint slab_size = PGSIZE;
    uint header_size = sizeof(struct slab);
    uint available_space = slab_size - header_size;
    uint num_objects = available_space / cache->object_size;
    
    debug("[slab] New slab at %p with space for %d objects, first obj at %p\n", 
          s, num_objects, (void*)((char*)s + header_size));
    
    // 設置 freelist 指向第一個可用物件
    s->freelist = (void*)((char*)s + header_size);
    
    // 建立 freelist 鏈結
    char *ptr = (char*)s->freelist;
    for (uint i = 0; i < num_objects - 1; i++) {
        *((void**)ptr) = ptr + cache->object_size;
        ptr += cache->object_size;
    }
    *((void**)ptr) = 0; // 最後一個指向 NULL
    
    // 將新的 slab 加入 free 串列
    list_add(&s->list, &cache->free);
    
    return s;
}

struct kmem_cache *kmem_cache_create(char *name, uint object_size)
{
    struct kmem_cache *cache = (struct kmem_cache *)kalloc();
    if (!cache){
        debug("TTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTT");
        return 0;
    }
        
    
    // 初始化基本資訊
    strncpy(cache->name, name, MP2_CACHE_MAX_NAME-1);
    cache->name[MP2_CACHE_MAX_NAME-1] = '\0';
    cache->object_size = object_size;
    initlock(&cache->lock, name);
    
    // 初始化鏈結串列
    INIT_LIST_HEAD(&cache->full);
    INIT_LIST_HEAD(&cache->partial);
    INIT_LIST_HEAD(&cache->free);
    
    // 設置內部碎裂最佳化
    uint header_size = sizeof(struct kmem_cache);
    uint available_space = PGSIZE - header_size;
    
    // 如果可用空間至少能放一個物件
    if (available_space >= object_size) {
        cache->buf = (char*)cache + header_size;
        cache->buf_size = available_space;
        cache->in_cache_freelist = cache->buf;
        
        // 建立內部 freelist
        uint num_objects = available_space / object_size;
        char *ptr = (char*)cache->buf;
        
        for (uint i = 0; i < num_objects - 1; i++) {
            *((void**)ptr) = ptr + object_size;
            ptr += object_size;
        }
        *((void**)ptr) = 0; // 最後一個指向 NULL
    } else {
        cache->buf = 0;
        cache->buf_size = 0;
        cache->in_cache_freelist = 0;
    }
    
    // 計算最大物件數
    uint max_objects = (PGSIZE - sizeof(struct slab)) / object_size;
    uint in_cache_objects = (cache->buf_size) ? (cache->buf_size / object_size) : 0;
    
    debug("[SLAB] New kmem_cache (name: %s, object size: %d bytes, at: %p, max objects per slab: %d, support in cache obj: %d) is created\n",
          cache->name, cache->object_size, cache, max_objects, in_cache_objects);
    
    if(cache == NULL)
        debug("TTTTTTTTTTTTTTTTTTTTTTTTTTTTTTT");
    return cache;
}

void kmem_cache_destroy(struct kmem_cache *cache)
{
  // TODO: Implement kmem_cache_destroy (will not be tested)
  printf("[SLAB] TODO: kmem_cache_destroy is not yet implemented \n");
}

void *kmem_cache_alloc(struct kmem_cache *cache)
{
    if (!cache)
        return 0;
        
    
    debug("[slab] Starting kmem_cache_alloc for cache %s\n", cache->name);
    acquire(&cache->lock);

    void *obj = 0;
    debug("[SLAB] Alloc request on cache %s\n", cache->name);
    
    // 1. 先嘗試從 cache 內部空間配置 (內部碎裂最佳化 - 加分)
    if (cache->in_cache_freelist) {
        debug("[slab] Using in-cache object\n");
        obj = cache->in_cache_freelist;
        cache->in_cache_freelist = *((void**)obj);
        
        // 初始化物件內容為 0
        memset(obj, 0, cache->object_size);
        
        debug("[SLAB] Object %p in slab %p (%s) is allocated and initialized\n",
              obj, cache, cache->name);
              
        release(&cache->lock);
        return obj;
    }
    
    // 2. 從 partial 串列中尋找可用 slab
    struct slab *s = 0;
    
    if (!list_empty(&cache->partial)) {
        debug("[slab] Getting slab from partial list\n");
        s = list_first_entry(&cache->partial, struct slab, list);
    }
    // 3. 若無 partial slab，則從 free 串列尋找
    else if (!list_empty(&cache->free)) {
        debug("[slab] Getting slab from free list\n");
        s = list_first_entry(&cache->free, struct slab, list);
    }
    // 4. 若無可用 slab，則創建新 slab
    else {
        debug("[slab] Creating new slab\n");
        s = create_slab(cache);
        if (!s) {
            debug("[slab] Failed to create new slab\n");
            release(&cache->lock);
            return 0;
        }
        debug("[SLAB] A new slab %p (%s) is allocated\n", s, cache->name);
    }
    
    // 從 slab freelist 分配物件
    debug("[slab] Allocating from slab %p, freelist: %p\n", s, s->freelist);
    obj = s->freelist;
    if (!obj) {
        debug("[slab] ERROR: NULL freelist in slab %p\n", s);
        release(&cache->lock);
        return 0;
    }
    
    s->freelist = *((void**)obj);
    
    // 初始化物件內容為 0
    memset(obj, 0, cache->object_size);
    
    // 更新 slab 狀態：如果沒有更多空間，移至 full 串列
    if (s->freelist == 0) {
        debug("[slab] Slab has no more free objects, moving to FULL list\n");
        list_del(&s->list);
        list_add(&s->list, &cache->full);
    }
    // 如果是從 free 串列取得的，移至 partial 串列
    else {
        // 檢查 s 是否在 free 串列中
        struct list_head *pos;
        int in_free = 0;
        
        list_for_each(pos, &cache->free) {
            if (list_entry(pos, struct slab, list) == s) {
                in_free = 1;
                break;
            }
        }
        
        if (in_free) {
            debug("[slab] Moving slab from FREE to PARTIAL list\n");
            list_del(&s->list);
            list_add(&s->list, &cache->partial);
        }
    }
    
    debug("[SLAB] Object %p in slab %p (%s) is allocated and initialized\n",
          obj, s, cache->name);
    
    release(&cache->lock);
    return obj;
}

void kmem_cache_free(struct kmem_cache *cache, void *obj)
{
    if (!cache || !obj)
        return;

    acquire(&cache->lock);
    debug("[slab] Free request for object %p in cache %s\n", obj, cache->name); // 調試訊息用小寫
    
    
    // 檢查是否為 cache 內部物件
    if (obj >= cache->buf && obj < (void*)((char*)cache->buf + cache->buf_size)) {
        debug("[SLAB] Free %p in slab %p (%s)\n", obj, cache, cache->name);
        
        // 將物件加回 in_cache_freelist
        *((void**)obj) = cache->in_cache_freelist;
        cache->in_cache_freelist = obj;
        
        debug("[SLAB] End of free\n");
        release(&cache->lock);
        return;
    }
    
    debug("[slab] Searching for slab containing object %p\n", obj); // 調試訊息
    
    // 尋找物件所屬的 slab - 簡化查找邏輯，避免潛在問題
    struct slab *s = NULL;
    uint64 obj_addr = (uint64)obj;
    uint64 page_mask = ~(PGSIZE - 1);
    uint64 slab_addr = obj_addr & page_mask;
    
    s = (struct slab *)slab_addr;
    
    debug("[slab] Found potential slab at %p\n", s);
    
    // 確認這是個有效的 slab
    int slab_found = 0;
    struct list_head *pos;
    
    // 在 full 串列中查找
    list_for_each(pos, &cache->full) {
        if (list_entry(pos, struct slab, list) == s) {
            slab_found = 1;
            debug("[slab] Slab found in FULL list\n");
            break;
        }
    }
    
    // 在 partial 串列中查找
    if (!slab_found) {
        list_for_each(pos, &cache->partial) {
            if (list_entry(pos, struct slab, list) == s) {
                slab_found = 1;
                debug("[slab] Slab found in PARTIAL list\n");
                break;
            }
        }
    }
    
    // 在 free 串列中查找
    if (!slab_found) {
        list_for_each(pos, &cache->free) {
            if (list_entry(pos, struct slab, list) == s) {
                slab_found = 1;
                debug("[slab] Slab found in FREE list\n");
                break;
            }
        }
    }
    
    if (!slab_found) {
        debug("[slab] Invalid slab - not found in any list\n");
        release(&cache->lock);
        panic("kmem_cache_free: object not found in any slab");
    }
    
    debug("[SLAB] Free %p in slab %p (%s)\n", obj, s, cache->name);
    
    // 將物件加入 freelist - 確保簡單且無循環
    *((void**)obj) = s->freelist;
    s->freelist = obj;
    
    // 檢查 slab 是否變為完全空閒
    // 簡化檢查邏輯，使用數量計算而非指針比較
    int is_empty = 0;
    int count = 0;
    uint max_objects = (PGSIZE - sizeof(struct slab)) / cache->object_size;
    void *curr = s->freelist;
    
    // 計算 freelist 中的物件數量
    while (curr && count < max_objects) {
        count++;
        curr = *((void**)curr);
        if (!curr || curr == s->freelist) break; // 避免循環或NULL指針
    }
    
    is_empty = (count == max_objects);
    debug("[slab] Slab has %d/%d free objects\n", count, max_objects);
    
    // 更新 slab 狀態 - 簡化但保持功能
    int in_full = 0, in_partial = 0;
    
    list_for_each(pos, &cache->full) {
        if (list_entry(pos, struct slab, list) == s) {
            in_full = 1;
            break;
        }
    }
    
    if (!in_full) {
        list_for_each(pos, &cache->partial) {
            if (list_entry(pos, struct slab, list) == s) {
                in_partial = 1;
                break;
            }
        }
    }
    
    if (in_full) {
        debug("[slab] Slab was in FULL list\n");
        list_del(&s->list);
        if (is_empty) {
            debug("[slab] Moving slab to FREE list\n");
            list_add(&s->list, &cache->free);
        } else {
            debug("[slab] Moving slab to PARTIAL list\n");
            list_add(&s->list, &cache->partial);
        }
    }
    else if (in_partial && is_empty) {
        debug("[slab] Slab was in PARTIAL list and is now empty\n");
        list_del(&s->list);
        list_add(&s->list, &cache->free);
    }
    
    // 檢查是否需要釋放空閒 slab
    if (is_empty) {
        int partial_count = 0, free_count = 0;
        
        list_for_each(pos, &cache->partial) partial_count++;
        list_for_each(pos, &cache->free) free_count++;
        
        int avail_slabs = partial_count + free_count;
        debug("[slab] Available slabs: %d (partial: %d, free: %d)\n", avail_slabs, partial_count, free_count);
        
        if (avail_slabs > MP2_MIN_AVAIL_SLAB) {
            struct slab *to_free = NULL;
            
            // 從 free 列表中獲取一個 slab
            if (!list_empty(&cache->free)) {
                to_free = list_first_entry(&cache->free, struct slab, list);
                list_del(&to_free->list);
                
                debug("[SLAB] slab %p (%s) is freed due to save memory\n", to_free, cache->name);
                kfree(to_free);
            }
        }
    }
    
    debug("[SLAB] End of free\n");
    release(&cache->lock);
}