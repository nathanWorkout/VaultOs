#include "pmm.h"
#include <stdint.h>
#include "../serial/com1.h"
#include "limine.h"
#include "paging.h"
#include "../limine_request.h"
#include "string.h"

/*
    The PMM, or Physical Memory Management, is the part of the operating system that 
    tracks which memory pages are available.

    In my programm, I implement a bootstrap phase—essentially a minimal PMM using a small, 
    static bitmap array (covering about one gigabyte) to provide just enough information to enable paging. 
    This allows me to then switch over to the final PMM, which utilizes a large bitmap array 
    located in the "higher half" of the address space. 
    It covers all physical memory and handles dynamic allocation. 
*/

extern char kernel_virt_start;
extern char kernel_virt_end;

#define BITMAP_SIZE 4096     // size of onepage bitmap
#define MAX_PAGES   (BITMAP_SIZE * 64) // 4096 * 64 = 262144 pages = 1GB

static uint64_t bootstrap_bitmap[BITMAP_SIZE];
static int      bootstrap_active = 1;

static inline int  bs_test (uint64_t p) { return (bootstrap_bitmap[p/64] >> (p%64)) & 1; } // Test if page p is allocated
static inline void bs_set  (uint64_t p) { bootstrap_bitmap[p/64] |=  (1ULL << (p%64)); }   // Mark page p as allocated
static inline void bs_clear(uint64_t p) { bootstrap_bitmap[p/64] &= ~(1ULL << (p%64)); }   // Mark page p as free

static uint64_t *full_bitmap       = NULL;
static uint64_t  full_bitmap_pages = 0;

static uint64_t bitmap_phys       = 0;
static uint64_t bitmap_page_count = 0;

static volatile int pmm_lock_flag = 0;

static inline uint64_t pmm_lock(void) {
    uint64_t rflags;
    asm volatile("pushfq; pop %0; cli" : "=r"(rflags) :: "memory");
    while (__atomic_test_and_set(&pmm_lock_flag, __ATOMIC_ACQUIRE))
        asm volatile("pause");
    return rflags;
}

static inline void pmm_unlock(uint64_t rflags) {
    __atomic_clear(&pmm_lock_flag, __ATOMIC_RELEASE);
    if (rflags & (1ULL << 9))
        asm volatile("sti" ::: "memory");
}

void pmm_init(struct limine_memmap_response *memmap /*memory map that limine give me*/) {
    /*
        We set the entire bitmap array to 1 to avoid allocating a page from the kernel itself, 
        for example - this ensures that we only allocate pages that the bootloader has marked as usable.
    */
    for (int i = 0; i < BITMAP_SIZE; i++) {
        bootstrap_bitmap[i] = 0xFFFFFFFFFFFFFFFFULL;
    }

    uint64_t ksize  = (uint64_t)&kernel_virt_end - (uint64_t)&kernel_virt_start;
    uint64_t kstart = kernel_address_request.response
                    ? kernel_address_request.response->physical_base
                    : 0;
    uint64_t kend   = kstart + ksize;
    uint64_t total_pages = 0;

    for (uint64_t i = 0; i < memmap->entry_count; i++) {
        struct limine_memmap_entry *entry = memmap->entries[i];
        if (entry->type != LIMINE_MEMMAP_USABLE) continue;

        uint64_t base   = entry->base; // physical address of the starting point of ram
        uint64_t length = entry->length; // size of ram

        if (base >= MAX_PAGES * PAGE_SIZE) continue;
        if (base + length > MAX_PAGES * PAGE_SIZE) // physical address of the end point of ram
            length = MAX_PAGES * PAGE_SIZE - base;

        uint64_t first_page = base / PAGE_SIZE;
        uint64_t count      = length / PAGE_SIZE;

        for (uint64_t p = first_page; p < first_page + count; p++) {
            bs_clear(p);
            total_pages++;
        }
    }

    uint64_t kp_start = kstart / PAGE_SIZE;
    uint64_t kp_end   = (kend + PAGE_SIZE - 1) / PAGE_SIZE;
    for (uint64_t p = kp_start; p < kp_end; p++)
        bs_set(p);

    bs_set(0);

}

// real PMM initialization, after paging is enabled and the higher half is mapped
void pmm_init_full(struct limine_memmap_response *memmap) {
    uint64_t max_addr = 0;
    for (uint64_t i = 0; i < memmap->entry_count; i++) {
        struct limine_memmap_entry *e = memmap->entries[i];
        if (e->type != LIMINE_MEMMAP_USABLE) continue;
        uint64_t end = e->base + e->length; // physical address of the end point of ram
        if (end > max_addr) max_addr = end;
    }

    uint64_t total_pages  = max_addr / PAGE_SIZE;
    uint64_t words        = (total_pages + 63) / 64;
    uint64_t bitmap_bytes = words * sizeof(uint64_t);
    bitmap_page_count     = (bitmap_bytes + PAGE_SIZE - 1) / PAGE_SIZE;

    bitmap_phys = pmm_alloc_pages_contig(bitmap_page_count);
    if (bitmap_phys == 0) {
        serial_print("[PMM]: There are no more physical pages for RAM.\n");
        return;
    }

    uint64_t *bitmap = (uint64_t *)phys_to_virt(bitmap_phys);
    memset(bitmap, 0xFF, bitmap_page_count * PAGE_SIZE);

    for (uint64_t i = 0; i < memmap->entry_count; i++) {
        struct limine_memmap_entry *e = memmap->entries[i];
        if (e->type != LIMINE_MEMMAP_USABLE) continue;
        uint64_t first = e->base / PAGE_SIZE;
        uint64_t count = e->length / PAGE_SIZE;
        for (uint64_t p = first; p < first + count && p < total_pages; p++)
            bitmap[p/64] &= ~(1ULL << (p%64));
    }

    uint64_t bs_words = words < BITMAP_SIZE ? words : BITMAP_SIZE;
    for (uint64_t i = 0; i < bs_words; i++)
        bitmap[i] |= bootstrap_bitmap[i];

    uint64_t first_bm_page = bitmap_phys / PAGE_SIZE;
    for (uint64_t p = first_bm_page; p < first_bm_page + bitmap_page_count; p++)
        bitmap[p/64] |= (1ULL << (p%64));

    bitmap[0] |= 1ULL;

    full_bitmap_pages = total_pages;
    full_bitmap       = bitmap;
}

void pmm_switch_to_full(void) {
    if (!full_bitmap) {
        //serial_print("[PMM] WARN: pmm_switch_to_full appelé sans full_bitmap\n");
        return;
    }

    bootstrap_active = 0;
    // destroy boostrap bitmap
    memset(bootstrap_bitmap, 0xFF, sizeof(bootstrap_bitmap));
}

static uint64_t alloc_page_locked(void) {
    if (full_bitmap) {
        // Full PMM
        uint64_t size = (full_bitmap_pages + 63) / 64;
        for (uint64_t i = 0; i < size; i++) {
            if (full_bitmap[i] == 0xFFFFFFFFFFFFFFFFULL) continue;
            for (int bit = 0; bit < 64; bit++) {
                uint64_t page = i * 64 + bit;
                if (page >= full_bitmap_pages) break;
                if (!(full_bitmap[i] & (1ULL << bit))) {
                    full_bitmap[i] |= (1ULL << bit);
                    return page * PAGE_SIZE;
                }
            }
        }
        serial_print("[PMM] ERROR: no more physical pages (full)\n");
        return 0;
    }

    if (!bootstrap_active) {
        serial_print("[PMM] ERROR: bootstrap destroyed, full PMM not ready\n");
        return 0;
    }

    // Bootstrap PMM
    for (int i = 0; i < BITMAP_SIZE; i++) {
        if (bootstrap_bitmap[i] == 0xFFFFFFFFFFFFFFFFULL) continue;
        for (int bit = 0; bit < 64; bit++) {
            if (!(bootstrap_bitmap[i] & (1ULL << bit))) {
                bootstrap_bitmap[i] |= (1ULL << bit);
                return (uint64_t)(i * 64 + bit) * PAGE_SIZE;
            }
        }
    }
    serial_print("[PMM] ERROR: no more physical pages (bootstrap)\n");
    return 0;
}

uint64_t pmm_alloc_page(void) {
    uint64_t f = pmm_lock();
    uint64_t page = alloc_page_locked();
    pmm_unlock(f);
    return page;
}

static void free_page_locked(uint64_t addr) {
    if (addr & (PAGE_SIZE - 1)) {
        serial_print("[PMM] ERROR: free address not aligned 0x");
        serial_print_hex(addr);
        serial_print("\n");
        return;
    }

    uint64_t page = addr / PAGE_SIZE;

    if (full_bitmap) {
        if (page >= full_bitmap_pages) {
            serial_print("[PMM] ERROR: free hors plage 0x");
            serial_print_hex(addr);
            serial_print("\n");
            return;
        }
        if (!(full_bitmap[page/64] & (1ULL << (page%64)))) {
            serial_print("[PMM] WARN: double free 0x");
            serial_print_hex(addr);
            serial_print("\n");
            return;
        }
        full_bitmap[page/64] &= ~(1ULL << (page%64));
        return;
    }

    if (page >= MAX_PAGES) {
        serial_print("[PMM] ERROR: free hors plage 0x");
        serial_print_hex(addr);
        serial_print("\n");
        return;
    }
    if (!bs_test(page)) {
        serial_print("[PMM] WARN: double free 0x");
        serial_print_hex(addr);
        serial_print("\n");
        return;
    }
    bs_clear(page);
}

void pmm_free_page(uint64_t addr) {
    uint64_t f = pmm_lock();
    free_page_locked(addr);
    pmm_unlock(f);
}

static uint64_t alloc_contig_locked(uint64_t count) {

   uint64_t *bitmap;
    uint64_t total;

    if (full_bitmap) {
        bitmap = full_bitmap;
        total = full_bitmap_pages;
    } else {
        bitmap = bootstrap_bitmap;
        total = MAX_PAGES;
    }

    uint64_t run = 0;
    uint64_t run_start = 0;

    for (uint64_t p = 1; p < total; p++) {
        if (!(bitmap[p/64] & (1ULL << (p%64)))) {
            if (run == 0) run_start = p;
            run++;
            if (run == count) {
                for (uint64_t i = run_start; i < run_start + count; i++) {
                    bitmap[i/64] |= (1ULL << (i%64));
                }
                return run_start * PAGE_SIZE;
            }
        } else {
            run = 0;
        }
    }

    return 0;
}

// allocates several consecutive pages in physical memory
uint64_t pmm_alloc_pages_contig(uint64_t count) {
    if (count == 0) return 0;
    uint64_t f = pmm_lock();
    uint64_t addr = alloc_contig_locked(count);
    pmm_unlock(f);
    return addr;
}

void pmm_free_pages_contig(uint64_t phys_addr, uint64_t count) {
    uint64_t f = pmm_lock();
    uint64_t start = phys_addr / PAGE_SIZE;
    for (uint64_t i = start; i < start + count; i++)
        free_page_locked(i * PAGE_SIZE);
    pmm_unlock(f);
}