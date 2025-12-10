#ifndef _PROCESS_H
#define _PROCESS_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#include "header/cpu/interrupt.h"
#include "header/memory/paging.h"
#include "header/filesystem/ext2.h"

#define PROCESS_NAME_LENGTH_MAX          32
#define PROCESS_PAGE_FRAME_COUNT_MAX     8
#define PROCESS_COUNT_MAX                16

#define KERNEL_RESERVED_PAGE_FRAME_COUNT 4
#define KERNEL_VIRTUAL_ADDRESS_BASE      0xC0000000

#define CPU_EFLAGS_BASE_FLAG               0x2
#define CPU_EFLAGS_FLAG_CARRY              0x1
#define CPU_EFLAGS_FLAG_PARITY             0x4
#define CPU_EFLAGS_FLAG_AUX_CARRY          0x10
#define CPU_EFLAGS_FLAG_ZERO               0x40
#define CPU_EFLAGS_FLAG_SIGN               0x80
#define CPU_EFLAGS_FLAG_TRAP               0x100
#define CPU_EFLAGS_FLAG_INTERRUPT_ENABLE   0x200
#define CPU_EFLAGS_FLAG_DIRECTION          0x400
#define CPU_EFLAGS_FLAG_OVERFLOW           0x800
#define CPU_EFLAGS_FLAG_IO_PRIVILEGE       0x3000
#define CPU_EFLAGS_FLAG_NESTED_TASK        0x4000
#define CPU_EFLAGS_FLAG_MODE               0x8000
#define CPU_EFLAGS_FLAG_RESUME             0x10000
#define CPU_EFLAGS_FLAG_VIRTUAL_8086       0x20000
#define CPU_EFLAGS_FLAG_ALIGNMENT_CHECK    0x40000
#define CPU_EFLAGS_FLAG_VINTERRUPT_FLAG    0x80000
#define CPU_EFLAGS_FLAG_VINTERRUPT_PENDING 0x100000
#define CPU_EFLAGS_FLAG_CPUID_INSTRUCTION  0x200000
#define CPU_EFLAGS_FLAG_AES_SCHEDULE_LOAD  0x40000000
#define CPU_EFLAGS_FLAG_ALTER_INSTRUCTION  0x80000000

// Return code constant for process_create_user_process()
// Now returns positive PID on success, negative on error
#define PROCESS_CREATE_FAIL_MAX_PROCESS_EXCEEDED -1
#define PROCESS_CREATE_FAIL_INVALID_ENTRYPOINT   -2
#define PROCESS_CREATE_FAIL_NOT_ENOUGH_MEMORY    -3
#define PROCESS_CREATE_FAIL_FS_READ_FAILURE      -4

typedef enum PROCESS_STATE {
    READY,
    RUNNING,
    BLOCKED,
} PROCESS_STATE;


/**
 * Contain information needed for task to be able to get interrupted and resumed later
 */
struct Context {
    struct CPURegister cpu;
    uint32_t eip;
    uint32_t eflags;
    struct PageDirectory* page_directory_virtual_addr;
};


/**
 * Structure data containing information about a process
 */
struct ProcessControlBlock {
    struct {
        PROCESS_STATE cur_state;         
        uint32_t pid;                 
        char name[8];
        bool active;
        uint32_t waiting_for_pid;    
    } metadata;

    struct Context context;

    struct {
        void    *virtual_addr_used[PROCESS_PAGE_FRAME_COUNT_MAX];
        uint32_t page_frame_used_count;
    } memory;
};

extern struct ProcessControlBlock _process_list[PROCESS_COUNT_MAX];

struct ProcessState{
    int active_process_count;
    int cur_idx;
    int total_pid;
};

extern struct ProcessState process_manager_state;

/**
 * Get currently running process PCB pointer
 * 
 * @return Will return NULL if there's no running process
 */
struct ProcessControlBlock* process_get_current_running_pcb_pointer(void);

void getActivePCB(struct ProcessControlBlock* ptr, int* count);

/**
 * Create new user process and setup the virtual address space.
 * 
 * @param request Appropriate read request for the executable
 * @return        Positive PID on success, negative error code on failure
 */
int32_t process_create_user_process(struct EXT2DriverRequest request);

/**
 * Destroy process then release page directory and process control block
 * 
 * @param pid Process ID to delete
 * @return    True if process destruction success
 */
bool process_destroy(uint32_t pid);

/**
 * Block current process waiting for child to exit
 * 
 * @param child_pid PID of process to wait for
 */
void process_wait_for(uint32_t child_pid);

/**
 * Unblock any process waiting for the given PID (called on process exit)
 * 
 * @param exited_pid PID of process that just exited
 */
void process_unblock_waiting_for(uint32_t exited_pid);

#endif