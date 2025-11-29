// src/memory/paging.c
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "header/memory/paging.h"
#include "header/stdlib/string.h"
#include "header/process/process.h"

/* Kernel page directory (aligned 4 KiB) */
__attribute__((aligned(0x1000)))
struct PageDirectory _paging_kernel_page_directory = {
    .table = {
        /* Identity mapping for first 4 MiB (PDE[0]) */
        [0] = {
            .flag.present_bit = 1,
            .flag.read_write  = 1,
            .flag.page_size   = 1,
            .lower_address    = 0, /* maps physical 0..4MiB */
            .higher_address   = 0
        },
        /* Higher half mapping placeholder (index 0x300 = 768) */
        [0x300] = {
            .flag.present_bit = 1,
            .flag.read_write  = 1,
            .flag.page_size   = 1,
            .lower_address    = 0, /* will be set by loader or kernel if needed */
            .higher_address   = 0
        }
    }
};

/* Simple frame allocator state */
static struct PageManagerState page_manager_state = {
    .page_frame_map = {
        /* Reserve frame 0 (kernel / identity) */
        [0] = false,  // user code goes here
        [1] = true,   // do NOT use frame 1
    },
    .free_page_frame_count = PAGE_FRAME_MAX_COUNT - 1
};

/* Helper: write PDE entry for a 4 MiB page */
void update_page_directory_entry(struct PageDirectory *page_dir,
                                 void *physical_addr,
                                 void *virtual_addr,
                                 struct PageDirectoryEntryFlag flag)
{
    uint32_t phys = (uint32_t) physical_addr;
    uint32_t page_index = ((uint32_t)virtual_addr >> 22) & 0x3FF; /* bits 31:22 */

    volatile struct PageDirectoryEntry *e = &page_dir->table[page_index];

    /* For 32-bit physical addresses: bits 31:22 -> lower_address (10 bits).
       bits 39:32 (higher_address) are zero on 32-bit systems (no PAE). */
    uint32_t lower = (phys >> 22) & 0x3FF;
    uint32_t higher = 0; /* 32-bit phys has no bits >31 */

    e->flag = flag;
    e->lower_address = (uint16_t)(lower & 0x3FF);
    e->higher_address = (uint16_t)(higher & 0xFF);

    flush_single_tlb(virtual_addr);
}

void flush_single_tlb(void *virtual_addr)
{
    /* invlpg (m) ; invalidate single page from TLB */
    asm volatile("invlpg (%0)" : : "b"(virtual_addr) : "memory");
}

/* --- Memory Management --- */

bool paging_allocate_check(uint32_t amount)
{
    if (amount == 0) return true;

    uint32_t needed_frames = (amount + PAGE_FRAME_SIZE - 1) / PAGE_FRAME_SIZE;
    return (page_manager_state.free_page_frame_count >= needed_frames);
}

bool paging_allocate_user_page_frame(struct PageDirectory *page_dir, void *virtual_addr)
{
    /* find first free frame (skip 0) */
    uint32_t frame_index = PAGE_FRAME_MAX_COUNT;
    for (uint32_t i = 0; i < PAGE_FRAME_MAX_COUNT; i++) {
        if (!page_manager_state.page_frame_map[i]) {
            frame_index = i;
            break;
        }
    }

    if (frame_index == PAGE_FRAME_MAX_COUNT)
        return false; /* no free frame */

    /* mark used */
    page_manager_state.page_frame_map[frame_index] = true;
    if (page_manager_state.free_page_frame_count > 0)
        page_manager_state.free_page_frame_count--;

    uint32_t physical_addr = frame_index * PAGE_FRAME_SIZE;

    struct PageDirectoryEntryFlag flag = {
        .present_bit = 1,
        .read_write = 1,
        .user_supervisor = 1,
        .write_through = 0,
        .cache_disable = 0,
        .accessed = 0,
        .dirty = 0,
        .page_size = 1
    };

    update_page_directory_entry(page_dir, (void*)physical_addr, virtual_addr, flag);
    return true;
}

bool paging_free_user_page_frame(struct PageDirectory *page_dir, void *virtual_addr)
{
    uint32_t page_index = ((uint32_t)virtual_addr >> 22) & 0x3FF;
    volatile struct PageDirectoryEntry *e = &page_dir->table[page_index];

    if (!e->flag.present_bit) {
        return false; /* not present */
    }

    /* retrieve frame index from lower_address */
    uint32_t frame_index = e->lower_address & 0x3FF;

    /* clear entry */
    e->flag.present_bit = 0;
    e->lower_address = 0;
    e->higher_address = 0;
    flush_single_tlb(virtual_addr);

    if (frame_index < PAGE_FRAME_MAX_COUNT) {
        page_manager_state.page_frame_map[frame_index] = false;
        page_manager_state.free_page_frame_count++;
    }

    return true;
}


__attribute__((aligned(0x1000))) static struct PageDirectory page_directory_list[PAGING_DIRECTORY_TABLE_MAX_COUNT] = {0};

static struct {
    bool page_directory_used[PAGING_DIRECTORY_TABLE_MAX_COUNT];
} page_directory_manager = {
    .page_directory_used = {false},
};

struct PageDirectory* paging_create_new_page_directory(void) {
    /*
     * Get & initialize empty page directory from page_directory_list
     * - Iterate page_directory_list[] & get unused page directory
     * - Mark selected page directory as used
     * - Create new page directory entry for kernel higher half with flag:
     *     > present bit    true
     *     > write bit      true
     *     > pagesize 4 mb  true
     *     > lower address  0
     * - Set page_directory.table[0x300] with kernel page directory entry
     * - Return the page directory address
     */ 
     for (uint32_t i = 0; i < PAGING_DIRECTORY_TABLE_MAX_COUNT; i++) {
        if (!page_directory_manager.page_directory_used[i]) {
            page_directory_manager.page_directory_used[i] = true;

            struct PageDirectory *pd = &page_directory_list[i];
            memset(pd, 0, sizeof(struct PageDirectory));
            pd->table[0x300] = _paging_kernel_page_directory.table[0x300];

            return pd;
        }
    }
    return NULL;
}

bool paging_free_page_directory(struct PageDirectory *page_dir) {
    /**
     * Iterate & clear page directory values
     * - Iterate page_directory_list[] & check &page_directory_list[] == page_dir
     * - If matches, mark the page directory as unusued and clear all page directory entry
     * - Return true
     */
    for (uint32_t i = 0; i < PAGING_DIRECTORY_TABLE_MAX_COUNT; i++) {
        if (&page_directory_list[i] == page_dir) {
            page_directory_manager.page_directory_used[i] = false;

            memset(&page_directory_list[i], 0, sizeof(struct PageDirectory));

            return true;
        }
    }
    return false;
}

struct PageDirectory* paging_get_current_page_directory_addr(void) {
    uint32_t current_page_directory_phys_addr;
    __asm__ volatile("mov %%cr3, %0" : "=r"(current_page_directory_phys_addr): /* <Empty> */);
    uint32_t virtual_addr_page_dir = current_page_directory_phys_addr + KERNEL_VIRTUAL_ADDRESS_BASE;
    return (struct PageDirectory*) virtual_addr_page_dir;
}

void paging_use_page_directory(struct PageDirectory *page_dir_virtual_addr) {
    uint32_t physical_addr_page_dir = (uint32_t) page_dir_virtual_addr;
    // Additional layer of check & mistake safety net
    if ((uint32_t) page_dir_virtual_addr > KERNEL_VIRTUAL_ADDRESS_BASE)
        physical_addr_page_dir -= KERNEL_VIRTUAL_ADDRESS_BASE;
    __asm__  volatile("mov %0, %%cr3" : /* <Empty> */ : "r"(physical_addr_page_dir): "memory");
}