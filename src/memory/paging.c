// src/memory/paging.c - FIXED VERSION WITH SAFETY CHECKS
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
            .lower_address    = 0,
            .higher_address   = 0
        },
        /* Higher half mapping (index 0x300 = 768) - maps to physical 0x0 */
        [0x300] = {
            .flag.present_bit = 1,
            .flag.read_write  = 1,
            .flag.page_size   = 1,
            .lower_address    = 0,
            .higher_address   = 0
        }
    }
};

/* Simple frame allocator state */
static struct PageManagerState page_manager_state = {
    .page_frame_map = {
        [0] = true,   // Reserve frame 0 (kernel identity mapping)
        [1] = true,   // Reserve frame 1 (avoid conflicts)
        [2] = true,   // Reserve frame 2 (kernel stack/data)
        [3] = true,   // Reserve frame 3 (additional kernel space)
        // Frames 4-31 available for user processes (28 frames = 112 MB)
    },
    .free_page_frame_count = PAGE_FRAME_MAX_COUNT - 4
};

/* Helper: write PDE entry for a 4 MiB page */
void update_page_directory_entry(struct PageDirectory *page_dir,
                                 void *physical_addr,
                                 void *virtual_addr,
                                 struct PageDirectoryEntryFlag flag)
{
    if (!page_dir) return;
    
    uint32_t phys = (uint32_t) physical_addr;
    uint32_t page_index = ((uint32_t)virtual_addr >> 22) & 0x3FF;
    
    volatile struct PageDirectoryEntry *e = &page_dir->table[page_index];
    
    // For 4MB pages: lower_address is bits 31:22 of physical address
    uint32_t lower = (phys >> 22) & 0x3FF;
    
    e->flag = flag;
    e->lower_address = (uint16_t)lower;
    e->higher_address = 0;  // Not used in 32-bit non-PAE
    
    flush_single_tlb(virtual_addr);
}

void flush_single_tlb(void *virtual_addr)
{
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
    if (!page_dir) return false;
    
    // Find first free frame (skip reserved frames 0-3)
    uint32_t frame_index = PAGE_FRAME_MAX_COUNT;
    for (uint32_t i = 4; i < PAGE_FRAME_MAX_COUNT; i++) {
        if (!page_manager_state.page_frame_map[i]) {
            frame_index = i;
            break;
        }
    }
    
    if (frame_index == PAGE_FRAME_MAX_COUNT)
        return false;
    
    // Mark frame as used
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
    if (!page_dir) return false;
    
    uint32_t page_index = ((uint32_t)virtual_addr >> 22) & 0x3FF;
    volatile struct PageDirectoryEntry *e = &page_dir->table[page_index];
    
    if (!e->flag.present_bit) {
        return false;
    }
    
    uint32_t frame_index = e->lower_address & 0x3FF;
    
    // Clear entry
    e->flag.present_bit = 0;
    e->lower_address = 0;
    e->higher_address = 0;
    flush_single_tlb(virtual_addr);
    
    // Free frame (but don't free reserved frames 0-3)
    if (frame_index >= 4 && frame_index < PAGE_FRAME_MAX_COUNT) {
        page_manager_state.page_frame_map[frame_index] = false;
        page_manager_state.free_page_frame_count++;
    }
    
    return true;
}

/* Page directory pool */
__attribute__((aligned(0x1000))) 
static struct PageDirectory page_directory_list[PAGING_DIRECTORY_TABLE_MAX_COUNT] = {0};

static struct {
    bool page_directory_used[PAGING_DIRECTORY_TABLE_MAX_COUNT];
} page_directory_manager = {
    .page_directory_used = {false},
};

struct PageDirectory* paging_create_new_page_directory(void) {
    // Find unused page directory
    for (uint32_t i = 0; i < PAGING_DIRECTORY_TABLE_MAX_COUNT; i++) {
        if (!page_directory_manager.page_directory_used[i]) {
            page_directory_manager.page_directory_used[i] = true;
            
            struct PageDirectory *pd = &page_directory_list[i];
            
            // CRITICAL: Clear ALL entries first
            memset(pd, 0, sizeof(struct PageDirectory));
            
            // Copy kernel higher-half mapping (PDE[768])
            // This MUST be present for kernel code to work
            pd->table[0x300] = _paging_kernel_page_directory.table[0x300];
            
            return pd;
        }
    }
    
    return NULL;  // No free page directory
}

bool paging_free_page_directory(struct PageDirectory *page_dir) {
    if (!page_dir) return false;
    
    // Find this page directory in the pool
    for (uint32_t i = 0; i < PAGING_DIRECTORY_TABLE_MAX_COUNT; i++) {
        if (&page_directory_list[i] == page_dir) {
            page_directory_manager.page_directory_used[i] = false;
            
            // Clear the entire page directory
            memset(&page_directory_list[i], 0, sizeof(struct PageDirectory));
            
            return true;
        }
    }
    
    return false;
}

struct PageDirectory* paging_get_current_page_directory_addr(void) {
    uint32_t current_page_directory_phys_addr;
    __asm__ volatile("mov %%cr3, %0" : "=r"(current_page_directory_phys_addr): /* <Empty> */);
    
    // Convert physical to virtual (add kernel base)
    uint32_t virtual_addr_page_dir = current_page_directory_phys_addr + KERNEL_VIRTUAL_ADDRESS_BASE;
    
    return (struct PageDirectory*) virtual_addr_page_dir;
}

void paging_use_page_directory(struct PageDirectory *page_dir_virtual_addr) {
    if (!page_dir_virtual_addr) return;
    
    uint32_t physical_addr_page_dir = (uint32_t) page_dir_virtual_addr;
    
    // CRITICAL FIX: Check if address is in kernel virtual space
    // If virtual address >= 0xC0000000, subtract kernel base to get physical
    if (physical_addr_page_dir >= KERNEL_VIRTUAL_ADDRESS_BASE) {
        physical_addr_page_dir -= KERNEL_VIRTUAL_ADDRESS_BASE;
    }
    
    // SAFETY CHECK: Ensure physical address is valid (aligned to 4KB)
    if ((physical_addr_page_dir & 0xFFF) != 0) {
        // Address not aligned! This would cause a fault
        return;
    }
    
    // Load CR3 with physical address
    __asm__ volatile("mov %0, %%cr3" : /* <Empty> */ : "r"(physical_addr_page_dir): "memory");
}