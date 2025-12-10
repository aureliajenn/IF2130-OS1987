; src/crt0.s - HANDBOOK-COMPLIANT VERSION
;
; Per IF2130 handbook section 4.3.1 (Process Entrypoint & Exit):
; - _start is the true entry point
; - Sets up environment and calls main()
; - After main returns, calls exit syscall
;
; Note: ESP should already be set correctly by the kernel's context switch
; The handbook's kernel_execute_user_program sets ESP = entry_point + 0x400000 - 4
; For programs loaded at 0x0, this means ESP = 0x3FFFFC
;
; This crt0.s can optionally set ESP again for safety, but it should match
; what process.c sets in context initialization.

global _start
extern main

section .text
_start:
    ; ============================================================
    ; Stack Setup (optional - kernel context switch should have set this)
    ; 
    ; Per handbook formula: ESP = entry_point + 0x400000 - 4
    ; For entry_point = 0x0: ESP = 0x3FFFFC
    ;
    ; IMPORTANT: If process.c allocates more than 1 page, adjust this!
    ; For 1 page:  ESP = 0x400000 - 4 = 0x3FFFFC
    ; For 2 pages: ESP = 0x800000 - 4 = 0x7FFFFC
    ; ============================================================
    
    ; Uncomment ONE of these based on how many pages process.c allocates:
    
    ; Option 1: 1 page allocated (handbook default)
    ; mov esp, 0x400000 - 4      ; 0x3FFFFC
    
    ; Option 2: 2 pages allocated (safer for larger programs)
    ; mov esp, 0x800000 - 4      ; 0x7FFFFC
    
    ; For now, trust the kernel's context switch to set ESP correctly
    ; This avoids hardcoding and works regardless of page count
    mov ebp, esp            ; Set base pointer same as stack pointer
    
    ; Clear direction flag (standard C calling convention)
    cld
    
    ; Zero out registers for clean start
    xor eax, eax
    xor ebx, ebx
    xor ecx, ecx
    xor edx, edx
    xor esi, esi
    xor edi, edi
    
    ; Call main function
    call main
    
    ; ============================================================
    ; Exit syscall (per handbook section 4.3.1)
    ; "Buatlah syscall exit yang melakukan terminasi proses"
    ; 
    ; After main returns:
    ; - EAX contains return value from main
    ; - Call exit syscall to terminate process
    ; ============================================================
    mov ebx, eax            ; Save return code from main
    mov eax, 10             ; Syscall number for exit (adjust if different)
    int 0x30                ; Trigger syscall interrupt
    
    ; Should never reach here, but halt just in case
.hang:
    hlt
    jmp .hang
