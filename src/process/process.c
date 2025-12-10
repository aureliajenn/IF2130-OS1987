#include "header/process/process.h"
#include "header/memory/paging.h"
#include "header/stdlib/string.h"
#include "header/cpu/gdt.h"
#include "header/text/framebuffer.h"

struct ProcessControlBlock _process_list[PROCESS_COUNT_MAX];

struct ProcessState process_manager_state = {
    .active_process_count = 0,
    .cur_idx = -1,
    .total_pid = 0,
};

#define PROCESS_FILE_BUFFER_SIZE (512 * 1024)
static uint8_t _process_file_buffer[PROCESS_FILE_BUFFER_SIZE];

struct ProcessControlBlock* process_get_current_running_pcb_pointer(void) {
    int idx = process_manager_state.cur_idx;

    if (idx < 0 || idx >= PROCESS_COUNT_MAX)
        return NULL;

    if (!_process_list[idx].metadata.active)
        return NULL;

    return &_process_list[idx];
}

void getActivePCB(struct ProcessControlBlock* ptr, int* count) {
    *count = 0;
    for (int i = 0; i < PROCESS_COUNT_MAX; i++) {
        if (_process_list[i].metadata.active) {
            ptr[*count] = _process_list[i];
            (*count)++;
        }
    }
}

int process_list_get_inactive_index() {
    for (int i = 0; i < PROCESS_COUNT_MAX; i++) {
        if (!_process_list[i].metadata.active) {
            return i;
        }
    }
    return -1;
}

uint32_t ceil_div(uint32_t a, uint32_t b) {
    if (b == 0) return 0;
    return (a + b - 1) / b;
}

bool release_memory(struct ProcessControlBlock *pcb) {
    if (!pcb) return false;
    
    struct PageDirectory* cur_pd = paging_get_current_page_directory_addr();
    
    for (uint32_t i = 0; i < pcb->memory.page_frame_used_count; i++) {
        void *addr = pcb->memory.virtual_addr_used[i];
        if (addr != NULL) {
            paging_free_user_page_frame(pcb->context.page_directory_virtual_addr, addr);
            pcb->memory.virtual_addr_used[i] = NULL;
        }
    }
    
    if (pcb->context.page_directory_virtual_addr != NULL &&
        pcb->context.page_directory_virtual_addr != cur_pd) {
        paging_free_page_directory(pcb->context.page_directory_virtual_addr);
    }
    
    pcb->memory.page_frame_used_count = 0;
    return true;
}

int process_generate_new_pid() {
    process_manager_state.total_pid++;
    return process_manager_state.total_pid;
}

void process_wait_for(uint32_t child_pid) {
    struct ProcessControlBlock* current = process_get_current_running_pcb_pointer();
    if (current == NULL) return;
    
    // Check if the child process actually exists
    bool child_exists = false;
    for (int i = 0; i < PROCESS_COUNT_MAX; i++) {
        if (_process_list[i].metadata.active && 
            _process_list[i].metadata.pid == child_pid) {
            child_exists = true;
            break;
        }
    }
    
    // Only block if child exists
    if (child_exists) {
        current->metadata.cur_state = BLOCKED;
        current->metadata.waiting_for_pid = child_pid;
    }
}

void process_unblock_waiting_for(uint32_t exited_pid) {
    for (int i = 0; i < PROCESS_COUNT_MAX; i++) {
        if (_process_list[i].metadata.active &&
            _process_list[i].metadata.cur_state == BLOCKED &&
            _process_list[i].metadata.waiting_for_pid == exited_pid) {
            
            _process_list[i].metadata.cur_state = READY;
            _process_list[i].metadata.waiting_for_pid = 0;
        }
    }
}


int32_t process_create_user_process(struct EXT2DriverRequest request) {
    if (process_manager_state.active_process_count >= PROCESS_COUNT_MAX) {
        return PROCESS_CREATE_FAIL_MAX_PROCESS_EXCEEDED;  // -1
    }
    
    if ((uint32_t)request.buf >= KERNEL_VIRTUAL_ADDRESS_BASE) {
        return PROCESS_CREATE_FAIL_INVALID_ENTRYPOINT;  // -2
    }
    
   
    uint32_t file_size = request.buffer_size;
    if (file_size > PROCESS_FILE_BUFFER_SIZE) {
        file_size = PROCESS_FILE_BUFFER_SIZE;
    }
    
    struct EXT2DriverRequest kernel_req;
    kernel_req.buf = _process_file_buffer;
    kernel_req.buffer_size = file_size;
    kernel_req.parent_inode = request.parent_inode;
    kernel_req.name_len = request.name_len;
    for (int i = 0; i < 8; i++) {
        kernel_req.name[i] = request.name[i];
    }
    
    int8_t read_result = read(&kernel_req);
    if (read_result != 0) {
        return PROCESS_CREATE_FAIL_FS_READ_FAILURE;  // -4
    }
    
    uint32_t actual_size = file_size;

    uint32_t code_pages_needed = ceil_div(actual_size, PAGE_FRAME_SIZE);
    if (code_pages_needed == 0) {
        code_pages_needed = 1;
    }
    
    uint32_t total_pages = code_pages_needed + 1;  // +1 for stack
    
    if (!paging_allocate_check(total_pages * PAGE_FRAME_SIZE) ||
        total_pages > PROCESS_PAGE_FRAME_COUNT_MAX) {
        return PROCESS_CREATE_FAIL_NOT_ENOUGH_MEMORY;  // -3
    }
    
    int32_t p_index = process_list_get_inactive_index();
    if (p_index < 0) {
        return PROCESS_CREATE_FAIL_MAX_PROCESS_EXCEEDED;
    }
    
    struct ProcessControlBlock *new_pcb = &_process_list[p_index];
    memset(new_pcb, 0, sizeof(struct ProcessControlBlock));
    
    for (int i = 0; i < 8; i++) {
        new_pcb->metadata.name[i] = request.name[i];
    }
    
    struct PageDirectory* cur_active = paging_get_current_page_directory_addr();
    
    new_pcb->context.page_directory_virtual_addr = paging_create_new_page_directory();
    if (new_pcb->context.page_directory_virtual_addr == NULL) {
        return PROCESS_CREATE_FAIL_NOT_ENOUGH_MEMORY;
    }
    
    paging_use_page_directory(new_pcb->context.page_directory_virtual_addr);
    
    uint32_t base_addr = (uint32_t)request.buf;
    
    for (uint32_t i = 0; i < total_pages; i++) {
        void* vaddr = (void*)(base_addr + i * PAGE_FRAME_SIZE);
        
        if (!paging_allocate_user_page_frame(new_pcb->context.page_directory_virtual_addr, vaddr)) {
            paging_use_page_directory(cur_active);
            release_memory(new_pcb);
            return PROCESS_CREATE_FAIL_NOT_ENOUGH_MEMORY;
        }
        
        new_pcb->memory.virtual_addr_used[i] = vaddr;
    }
    new_pcb->memory.page_frame_used_count = total_pages;
    
    // Copy file data from kernel buffer to process memory
    memcpy((void*)base_addr, _process_file_buffer, actual_size);
    
    paging_use_page_directory(cur_active);
    

    new_pcb->context.eip = (uint32_t)request.buf;
    new_pcb->context.eflags = CPU_EFLAGS_BASE_FLAG | CPU_EFLAGS_FLAG_INTERRUPT_ENABLE;
    
    uint32_t stack_top = base_addr + (total_pages * PAGE_FRAME_SIZE);
    new_pcb->context.cpu.stack.esp = stack_top - 4;
    new_pcb->context.cpu.stack.ebp = stack_top - 4;
    
    new_pcb->context.cpu.segment.ds = GDT_USER_DATA_SEGMENT_SELECTOR | 0x3;
    new_pcb->context.cpu.segment.es = GDT_USER_DATA_SEGMENT_SELECTOR | 0x3;
    new_pcb->context.cpu.segment.fs = GDT_USER_DATA_SEGMENT_SELECTOR | 0x3;
    new_pcb->context.cpu.segment.gs = GDT_USER_DATA_SEGMENT_SELECTOR | 0x3;
    
    new_pcb->context.cpu.general.eax = 0;
    new_pcb->context.cpu.general.ebx = 0;
    new_pcb->context.cpu.general.ecx = 0;
    new_pcb->context.cpu.general.edx = 0;
    new_pcb->context.cpu.index.edi = 0;
    new_pcb->context.cpu.index.esi = 0;

    int32_t new_pid = process_generate_new_pid();
    new_pcb->metadata.pid = new_pid;
    new_pcb->metadata.active = true;
    new_pcb->metadata.cur_state = READY;
    new_pcb->metadata.waiting_for_pid = 0;
    
    process_manager_state.active_process_count++;
    
    // Return the new PID (positive value indicates success)
    return new_pid;
}

bool process_destroy(uint32_t pid) {
    int slot = -1;
    
    for (int i = 0; i < PROCESS_COUNT_MAX; i++) {
        if (_process_list[i].metadata.active && 
            _process_list[i].metadata.pid == pid) {
            slot = i;
            break;
        }
    }
    
    if (slot == -1) {
        return false;
    }
    
    struct ProcessControlBlock *pcb = &_process_list[slot];
    if (memcmp(pcb->metadata.name, "clock", 5)==0) { 
        //untuk menghapus clock yang ada di background yang sudah di-terminate
        for (int col = 0; col < 80; col++) {
            framebuffer_write(24, col, ' ', 0x07, 0x00);
        }
    }
    
    // CRITICAL: Unblock any process waiting for this one BEFORE destroying!
    process_unblock_waiting_for(pid);
    
    bool mem_release_success = release_memory(pcb);
    if (!mem_release_success) {
        return false;
    }
    
    pcb->metadata.active = false;
    pcb->metadata.pid = 0;
    pcb->metadata.cur_state = READY;
    pcb->metadata.waiting_for_pid = 0;
    memset(pcb->metadata.name, 0, 8);
    
    pcb->context.eip = 0;
    pcb->context.eflags = 0;
    pcb->context.page_directory_virtual_addr = NULL;
    memset(&pcb->context.cpu, 0, sizeof(struct CPURegister));
    
    process_manager_state.active_process_count--;
    
    if (process_manager_state.cur_idx == slot) {
        process_manager_state.cur_idx = -1;
    }
    
    return true;
}