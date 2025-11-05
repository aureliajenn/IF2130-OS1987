#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "./header/memory/paging.h"

__attribute__((aligned(0x1000))) struct PageDirectory _paging_kernel_page_directory = {
    .table = {
        [0] = {
            .flag.present_bit       = 1,
            .flag.read_write        = 1,
            .flag.page_size         = 1,
            .lower_address          = 0,
        },
        [0x300] = {
            .flag.present_bit       = 1,
            .flag.read_write        = 1,
            .flag.page_size         = 1,
            .lower_address          = 0,
            // .flag.
        },
    }
};

static struct PageManagerState page_manager_state = {
    .page_frame_map = {
        [0]                            = true,
        [1 ... PAGE_FRAME_MAX_COUNT-1] = false
    },
    .free_page_frame_count = PAGE_FRAME_MAX_COUNT - 1
    
    // TODO: Initialize page manager state properly
};

void update_page_directory_entry(struct PageDirectory *page_dir,
                                void *physical_addr, 
                                void *virtual_addr, 
                                struct PageDirectoryEntryFlag flag) {
    // isinya
    uint32_t page_index = ((uint32_t) virtual_addr >> 22) & 0x3FF;
    page_dir->table[page_index].flag          = flag;
    page_dir->table[page_index].lower_address = ((uint32_t) physical_addr >> 22) & 0x3FF;
    flush_single_tlb(virtual_addr);
}

void flush_single_tlb(void *virtual_addr) {
    asm volatile("invlpg (%0)" : /* <Empty> */ : "b"(virtual_addr): "memory");
}



/* --- Memory Management --- */
// TODO: Implement
bool paging_allocate_check(uint32_t amount) {
    // TODO: Check whether requested amount is available

    // Hitung jumlah frame yang dibutuhkan
    uint32_t needed_frames = (amount + PAGE_FRAME_SIZE - 1) / PAGE_FRAME_SIZE;

    // Hitung jumlah frame kosong yang tersedia
    // bisa lebih cepet gini harusnya
    uint32_t free_frames = page_manager_state.free_page_frame_count;
    // ini kalo itung satu2
    // for (uint32_t i = 0; i < PAGE_FRAME_MAX_COUNT; i++) {
    //     if (!page_manager_state.page_frame_map[i])
    //         free_frames++;
    // }

    // Jika frame kosong cukup, return true
    return (free_frames >= needed_frames);

    // return true;
}


bool paging_allocate_user_page_frame(struct PageDirectory *page_dir, void *virtual_addr) {
    /**
     * TODO: Find free physical frame and map virtual frame into it
     * - Find free physical frame in page_manager_state.page_frame_map[] using any strategies
     * - Mark page_manager_state.page_frame_map[]
     * - Update page directory with user flags:
     *     > present bit    true
     *     > write bit      true
     *     > user bit       true
     *     > pagesize 4 mb  true
     */ 

    // Cari frame kosong pertama
    uint32_t frame_index = PAGE_FRAME_MAX_COUNT;
    for (uint32_t i = 0; i < PAGE_FRAME_MAX_COUNT; i++) {
        if (!page_manager_state.page_frame_map[i]) {
            frame_index = i;
            break;
        }
    }

    // Jika tidak ada frame kosong, gagal
    if (frame_index == PAGE_FRAME_MAX_COUNT)
        return false;

    // Tandai frame sebagai digunakan
    page_manager_state.page_frame_map[frame_index] = true;

    // Update jumlah frame bebas
    if (page_manager_state.free_page_frame_count > 0)
        page_manager_state.free_page_frame_count--;

    // Hitung physical address dari index frame
    uint32_t physical_addr = frame_index * PAGE_FRAME_SIZE;

    // Siapkan flag untuk user-accessible page
    struct PageDirectoryEntryFlag flag = {
        .present_bit     = 1,
        .read_write      = 1,
        .user_supervisor = 1,
        .write_through   = 0,
        .cache_disable   = 0,
        .accessed        = 0,
        .dirty           = 0,
        .page_size       = 1
    };

    // Update page directory
    update_page_directory_entry(page_dir, (void*) physical_addr, virtual_addr, flag);

    return true;
    
    // return true;
}

bool paging_free_user_page_frame(struct PageDirectory *page_dir, void *virtual_addr) {
    /* 
     * TODO: Deallocate a physical frame from respective virtual address
     * - Use the page_dir.table values to check mapped physical frame
     * - Remove the entry by setting it into 0
     */

    uint32_t page_index = ((uint32_t) virtual_addr >> 22) & 0x3FF;

    // Ambil physical frame index dari lower_address
    uint32_t frame_index = page_dir->table[page_index].lower_address;

    // Jika frame tidak teralokasi / tidak present, gagal
    if (!page_dir->table[page_index].flag.present_bit)
        return false;

    // Hapus entry dari page directory
    page_dir->table[page_index].flag.present_bit = 0;
    page_dir->table[page_index].lower_address = 0;
    flush_single_tlb(virtual_addr);

    // Tandai frame kembali kosong
    if (frame_index < PAGE_FRAME_MAX_COUNT) {
        page_manager_state.page_frame_map[frame_index] = false;
        page_manager_state.free_page_frame_count++;
    }

    return true;

    // return true;
}

