global process_context_switch

; Function Signature: void process_context_switch(struct Context ctx);
process_context_switch:
    ; Mengambil alamat struct Context dari stack (Pass by Value)
    lea  ecx, [esp+0x04] 

    ; Setup Segment Registers (User Mode)
    mov  eax, 0x20 | 0x3
    mov  ds, ax
    mov  es, ax
    mov  fs, ax
    mov  gs, ax

    ; Setup Stack untuk IRET (SS, ESP, EFLAGS, CS, EIP)
    push eax                ; SS (User Data)
    mov  eax, [ecx+12]      ; ESP (User Stack)
    push eax 
    mov  eax, [ecx+52]      ; EFLAGS
    push eax 
    mov  eax, 0x18 | 0x3    ; CS (User Code)
    push eax 
    mov  eax, [ecx+48]      ; EIP (Instruction Pointer)
    push eax 

    ; Restore General Purpose Registers
    mov edi, [ecx]      ; EDI (Offset 0)
    mov esi, [ecx + 4]  ; ESI (Offset 4)
    mov ebp, [ecx + 8]  ; EBP (Offset 8)
    mov ebx, [ecx + 16] ; EBX (Offset 16)
    mov edx, [ecx + 20] ; EDX (Offset 20)
    
    ; [FIX] Muat EAX DULUAN sebelum ECX ditimpa!
    mov eax, [ecx + 28] ; EAX (Offset 28)
    mov ecx, [ecx + 24] ; ECX (Offset 24) - Base pointer hilang di sini

    iret