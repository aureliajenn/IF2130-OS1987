// src/scheduler/scheduler.c - FIXED VERSION WITH DEBUG
#include "header/text/kernel_text.h"
#include "header/process/process.h"
#include "header/memory/paging.h"
#include "header/cpu/interrupt.h"
#include "header/cpu/gdt.h"
#include "header/scheduler/scheduler.h"

extern struct ProcessState process_manager_state;
extern struct ProcessControlBlock _process_list[PROCESS_COUNT_MAX];

// Assembly context switch (implemented in context-switch.s)
__attribute__((noreturn)) void process_context_switch(struct Context ctx);

// Initialize scheduler: activate PIT/IRQ0
void scheduler_init(void) {
    // activate_timer_interrupt();
    
    // Start with no current process (-1 means "find first one")
    process_manager_state.cur_idx = -1;
}

// Save context to current running process PCB
void scheduler_save_context_to_current_running_pcb(struct Context ctx) {
    int idx = process_manager_state.cur_idx;
    
    // Validate index
    if (idx < 0 || idx >= PROCESS_COUNT_MAX) {
        return;
    }
    
    if (!_process_list[idx].metadata.active) {
        return;
    }
    
    // Save the context
    _process_list[idx].context = ctx;
}

// Round-robin scheduler: find next active process and context switch
__attribute__((noreturn)) void scheduler_switch_to_next_process(void) {
    // Safety check: if no processes, halt forever
    if (process_manager_state.active_process_count == 0) {
        puts("SCHEDULER: No active processes!\n", 33, 0x0C);
        for (;;) __asm__("hlt");
    }
    
    int cur = process_manager_state.cur_idx;
    int next = -1;
    
    // CRITICAL FIX: Handle initial case where cur_idx = -1
    int start_search = (cur == -1) ? 0 : ((cur + 1) % PROCESS_COUNT_MAX);
    
    // Search for next active READY process
    for (int i = 0; i < PROCESS_COUNT_MAX; i++) {
        int idx = (start_search + i) % PROCESS_COUNT_MAX;
        
        if (_process_list[idx].metadata.active) {
            // Skip BLOCKED processes
            if (_process_list[idx].metadata.cur_state != BLOCKED) {
                next = idx;
                break;
            }
        }
    }
    
    // If no process found, something is very wrong
    if (next == -1) {
        puts("SCHEDULER: No READY process found!\n", 36, 0x0C);
        for (;;) __asm__("hlt");
    }
    
    // Update current index
    process_manager_state.cur_idx = next;
    
    // Get next process context
    struct Context next_ctx = _process_list[next].context;
    
    // CRITICAL: Validate page directory before switching
    if (next_ctx.page_directory_virtual_addr == NULL) {
        puts("SCHEDULER: NULL page directory!\n", 33, 0x0C);
        for (;;) __asm__("hlt");
    }
    
    // Switch address space (this updates CR3)
    paging_use_page_directory(next_ctx.page_directory_virtual_addr);
    
    // Context switch to next process (this never returns)
    process_context_switch(next_ctx);
    
    // Should never reach here
    for (;;) __asm__("hlt");
}