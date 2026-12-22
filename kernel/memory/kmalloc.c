#include "kmalloc.h"
#include "paging.h"
#include "pmm.h"
#include "string.h"
#include "kernel_panic.h"

typedef struct BlockHeader {
  uint32_t magic;
  uint32_t cls;
  uint64_t pages;
} BlockHeader;

typedef struct FreeBlock {
  struct FreeBlock *next;
} FreeBlock;

#define KMALLOC_MAGIC     0xDEADFA11U
#define KMALLOC_LARGE     0xFFFFFFFFU
#define HEADER_SIZE       sizeof(BlockHeader)
#define KMALLOC_MIN_SHIFT 5
#define KMALLOC_CLASSES   7

static FreeBlock *free_lists[KMALLOC_CLASSES];

static inline uint64_t kmalloc_lock(void) {
  uint64_t rflags;
  asm volatile("pushfq; pop %0; cli" : "=r"(rflags) :: "memory");
  return rflags;
}

static inline void kmalloc_unlock(uint64_t rflags) {
  if (rflags & (1ULL << 9))
    asm volatile("sti" ::: "memory");
}

static int size_class(uint64_t total) {
  for (int c = 0; c < KMALLOC_CLASSES; c++)
    if ((1ULL << (KMALLOC_MIN_SHIFT + c)) >= total)
      return c;
  return -1;
}

static int refill(int cls) {
  uint64_t phys = pmm_alloc_page();
  if (!phys)
    return -1;
  uint64_t block = 1ULL << (KMALLOC_MIN_SHIFT + cls);
  uint8_t *page = (uint8_t *)phys_to_virt(phys);
  for (uint64_t off = 0; off + block <= PAGE_SIZE; off += block) {
    FreeBlock *b = (FreeBlock *)(page + off);
    b->next = free_lists[cls];
    free_lists[cls] = b;
  }
  return 0;
}

void *kmalloc(uint64_t size) {
  if (size == 0)
    return NULL;

  uint64_t total = size + HEADER_SIZE;
  int cls = size_class(total);

  if (cls >= 0) {
    uint64_t f = kmalloc_lock();
    if (!free_lists[cls] && refill(cls) != 0) {
      kmalloc_unlock(f);
      return NULL;
    }
    FreeBlock *b = free_lists[cls];
    free_lists[cls] = b->next;
    kmalloc_unlock(f);

    memset(b, 0, 1ULL << (KMALLOC_MIN_SHIFT + cls));
    BlockHeader *hdr = (BlockHeader *)b;
    hdr->magic = KMALLOC_MAGIC;
    hdr->cls = (uint32_t)cls;
    hdr->pages = 0;
    return (void *)((uint8_t *)hdr + HEADER_SIZE);
  }

  uint64_t pages = (total + PAGE_SIZE - 1) / PAGE_SIZE;
  uint64_t phys = pmm_alloc_pages_contig(pages);
  if (!phys)
    return NULL;

  uint64_t virt = phys_to_virt(phys);
  memset((void *)virt, 0, pages * PAGE_SIZE);

  BlockHeader *hdr = (BlockHeader *)virt;
  hdr->magic = KMALLOC_MAGIC;
  hdr->cls = KMALLOC_LARGE;
  hdr->pages = pages;

  return (void *)(virt + HEADER_SIZE);
}

void kfree(void *ptr) {
  if (!ptr)
    return;

  BlockHeader *hdr = (BlockHeader *)((uint64_t)ptr - HEADER_SIZE);

  if (hdr->magic != KMALLOC_MAGIC)
    kernel_panic_msg("kfree: corrupted block header or double free");

  hdr->magic = 0;

  if (hdr->cls == KMALLOC_LARGE) {
    pmm_free_pages_contig(virt_to_phys((uint64_t)hdr), hdr->pages);
    return;
  }

  if (hdr->cls >= KMALLOC_CLASSES)
    kernel_panic_msg("kfree: invalid size class");

  uint32_t cls = hdr->cls;
  uint64_t f = kmalloc_lock();
  FreeBlock *b = (FreeBlock *)hdr;
  b->next = free_lists[cls];
  free_lists[cls] = b;
  kmalloc_unlock(f);
}
