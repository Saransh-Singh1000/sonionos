[bits 16]
[org 0x7C00]

jmp short start
kernel_chunks: dw 8

start:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7C00
    mov [boot_drive], dl

    in al, 0x92
    or al, 2
    out 0x92, al

    lgdt [gdt32_desc]
    mov edi, 0x100000       ; destination physical address = 1 MB
    mov cx, [kernel_chunks]
.read_loop:
    push cx
    push edi
    mov word [dap + 2], 64
    mov si, dap
    mov ah, 0x42
    mov dl, [boot_drive]
    int 0x13
    jc disk_err
    add dword [dap + 8], 64
    pop edi

    ; Copy 32KB in true 32-bit Protected Mode (works on WHPX, TCG, and real hardware!)
    mov eax, cr0
    or eax, 1
    mov cr0, eax
    jmp dword 0x08:.pm_copy

[bits 32]
.pm_copy:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov esi, 0x20000
    mov ecx, 8192
    rep movsd
    jmp dword 0x18:.rm_back

[bits 16]
.rm_back:
    mov ax, 0x20
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov eax, cr0
    and al, 0xFE
    mov cr0, eax
    jmp word 0x0000:.rm_resume
.rm_resume:
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    pop cx
    loop .read_loop

    ; Enter 32-bit Protected Mode and jump to 0x100000 (_start32)
    mov eax, cr0
    or eax, 1
    mov cr0, eax
    jmp dword 0x08:pm32_entry

disk_err:
    mov ax, 0x0E45
    int 0x10
    cli
    hlt

[bits 32]
pm32_entry:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    mov esp, 0x90000
    jmp 0x100000

boot_drive: db 0
dap:
    db 0x10, 0
    dw 64, 0x0000, 0x2000   ; bounce buffer at 0x2000:0000 (0x20000)
    dq 1

gdt32:
    dq 0
    dq 0x00CF9A000000FFFF   ; 0x08: 32-bit flat code
    dq 0x00CF92000000FFFF   ; 0x10: 32-bit flat data
    dq 0x00009A000000FFFF   ; 0x18: 16-bit code
    dq 0x000092000000FFFF   ; 0x20: 16-bit data
gdt32_desc:
    dw gdt32_desc - gdt32 - 1
    dd gdt32

times 510 - ($ - $$) db 0
dw 0xAA55