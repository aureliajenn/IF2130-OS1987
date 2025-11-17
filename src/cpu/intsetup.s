extern main_interrupt_handler
global isr_stub_table

call_generic_handler:
    push ds
    push es
    push fs
    push gs
    pushad

    push eax
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    pop eax

    call main_interrupt_handler

    popad
    pop gs
    pop fs
    pop es
    pop ds

    add esp, 8
    sti
    iret

%macro no_error_code_interrupt_handler 1
interrupt_handler_%1:
    push dword 0
    push dword %1
    jmp call_generic_handler
%endmacro

%macro error_code_interrupt_handler 1
interrupt_handler_%1:
    push dword %1
    jmp call_generic_handler
%endmacro

; 0–31 exceptions
no_error_code_interrupt_handler 0
no_error_code_interrupt_handler 1
no_error_code_interrupt_handler 2
no_error_code_interrupt_handler 3
no_error_code_interrupt_handler 4
no_error_code_interrupt_handler 5
no_error_code_interrupt_handler 6
no_error_code_interrupt_handler 7
error_code_interrupt_handler    8
no_error_code_interrupt_handler 9
error_code_interrupt_handler    10
error_code_interrupt_handler    11
error_code_interrupt_handler    12
error_code_interrupt_handler    13
error_code_interrupt_handler    14
no_error_code_interrupt_handler 15
no_error_code_interrupt_handler 16
error_code_interrupt_handler    17
no_error_code_interrupt_handler 18
no_error_code_interrupt_handler 19
no_error_code_interrupt_handler 20
no_error_code_interrupt_handler 21
no_error_code_interrupt_handler 22
no_error_code_interrupt_handler 23
no_error_code_interrupt_handler 24
no_error_code_interrupt_handler 25
no_error_code_interrupt_handler 26
no_error_code_interrupt_handler 27
no_error_code_interrupt_handler 28
no_error_code_interrupt_handler 29
error_code_interrupt_handler    30
no_error_code_interrupt_handler 31

; 32–63 IRQs
%assign i 32
%rep 32
no_error_code_interrupt_handler i
%assign i i+1
%endrep

; table only contains 64 entries
isr_stub_table:
%assign i 0
%rep 64
    dd interrupt_handler_%+i
%assign i i+1
%endrep
