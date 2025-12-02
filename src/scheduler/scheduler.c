// src/scheduler/scheduler.c
#include "header/text/kernel_text.h"
#include "header/process/process.h"
#include "header/memory/paging.h"
#include "header/cpu/interrupt.h"
#include "header/cpu/gdt.h"
#include "header/scheduler/scheduler.h"

/* gunakan process manager state dari process.c */
extern struct ProcessState process_manager_state;
extern struct ProcessControlBlock _process_list[PROCESS_COUNT_MAX];

/* assembly context switch (implemented di context-switch.s) */
__attribute__((noreturn)) void process_context_switch(struct Context ctx);

/* Inisialisasi scheduler: aktifkan PIT/IRQ0 */
void scheduler_init(void) {
    activate_timer_interrupt();
    process_manager_state.cur_idx = -1;
}

/* Simpan context ke PCB yang sedang berjalan */
void scheduler_save_context_to_current_running_pcb(struct Context ctx) {
    int idx = process_manager_state.cur_idx;
    if (idx < 0 || idx >= PROCESS_COUNT_MAX) return;
    if (!_process_list[idx].metadata.active) return;

    _process_list[idx].context = ctx;
}


/* Round-robin sederhana: cari proses aktif berikutnya dan context-switch */
__attribute__((noreturn)) void scheduler_switch_to_next_process(void) {
    if (process_manager_state.active_process_count == 0) {
        for (;;) __asm__("hlt");
    }

    int cur = process_manager_state.cur_idx;
    int next = cur;

    /* Cari next active process (skipping BLOCKED jika ada) */
    for (int i = 1; i <= PROCESS_COUNT_MAX; i++) {
        int idx = (cur + i) % PROCESS_COUNT_MAX;
        if (_process_list[idx].metadata.active &&
            _process_list[idx].metadata.cur_state != BLOCKED) {
            next = idx;
            break;
        }
    }

    process_manager_state.cur_idx = next;
    struct Context next_ctx = _process_list[next].context;

    /* switch address space terlebih dahulu */
    paging_use_page_directory(next_ctx.page_directory_virtual_addr);

    /* jump to next process (tidak pernah kembali) */
    process_context_switch(next_ctx);

    for (;;) __asm__("hlt");
}
