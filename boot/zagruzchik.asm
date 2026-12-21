bits 16
org 0x7C00

start:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7000

    mov [boot_drive], dl

    mov ax, 0xB800
    mov es, ax
    mov byte [es:0], 'C'
    mov byte [es:1], 0x07

    mov cx, 16
    mov dword [dap_lba], 1
    mov ax, 0x0800

read_loop:
    push cx
    push ax

    mov bx, 0xB800
    mov es, bx
    mov byte [es:0], '1'
    mov byte [es:1], 0x0E

    xor bx, bx
    mov ds, bx
    mov es, ax
    mov word [dap_off], 0x0000
    mov [dap_seg], ax
    mov word [dap_cnt], 16

    mov si, dap
    mov dl, [boot_drive]
    mov ah, 0x42
    int 0x13
    jc disk_error_pop

    pop ax
    pop cx

    add ax, 0x0200
    add dword [dap_lba], 16
    loop read_loop

    mov ax, 0xB800
    mov es, ax
    mov byte [es:0], '2'
    mov byte [es:1], 0x0B

    xor ax, ax
    mov ds, ax
    mov es, ax
    mov sp, 0x6C00

    mov dword [0x7A00], 'VBE2'
    mov ax, 0x4F00
    mov di, 0x7A00
    int 0x10
    cmp ax, 0x004F
    jne vbe_error

    mov si, [0x7A00 + 0x0E]
    mov gs, [0x7A00 + 0x10]

    mov ax, gs
    or ax, si
    jz vbe_error

find_mode_loop:
    mov cx, [gs:si]
    add si, 2
    cmp cx, 0xFFFF
    je vbe_error

    push si
    push gs

    xor ax, ax
    mov es, ax
    mov ax, 0x4F01
    mov di, 0x7E00
    int 0x10
    cmp ax, 0x004F
    jne next_mode

    mov ax, [0x7E00 + 0x00]
    and ax, 0x0081
    cmp ax, 0x0081
    jne next_mode

    cmp word [0x7E00 + 0x12], 1024
    jne next_mode
    cmp word [0x7E00 + 0x14], 768
    jne next_mode

    mov al, [0x7E00 + 0x19]
    cmp al, 24
    je mode_ok
    cmp al, 32
    je mode_ok

next_mode:
    pop gs
    pop si
    jmp find_mode_loop

mode_ok:
    pop gs
    pop si

    mov bx, cx
    or bx, 0x4000
    mov ax, 0x4F02
    xor di, di
    mov es, di
    int 0x10
    cmp ax, 0x004F
    jne vbe_error

    xor ax, ax
    mov ds, ax
    mov es, ax
    mov edx, [0x7E00 + 0x28]

    cli
    lgdt [gdt_descriptor]

    mov eax, cr0
    or eax, 1
    mov cr0, eax

    jmp 0x08:init_pm

disk_error_pop:
    add sp, 4
disk_error:
    mov ax, 0xB800
    mov es, ax
    mov byte [es:0], 'D'
    mov byte [es:1], 0x04
    jmp hang16

vbe_error:
    mov ax, 0xB800
    mov es, ax
    mov byte [es:0], 'V'
    mov byte [es:1], 0x04
    jmp hang16

hang16:
    cli
    hlt
    jmp hang16

boot_drive db 0

align 4
dap:
    db 0x10
    db 0
dap_cnt:
    dw 16
dap_off:
    dw 0x0000
dap_seg:
    dw 0x0800
dap_lba:
    dq 1

align 8
gdt_start:
    dq 0

    dw 0xFFFF, 0x0000
    db 0x00, 10011010b, 11001111b, 0x00

    dw 0xFFFF, 0x0000
    db 0x00, 10010010b, 11001111b, 0x00
gdt_end:

gdt_descriptor:
    dw gdt_end - gdt_start - 1
    dd gdt_start

bits 32
init_pm:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax

    mov esp, 0x90000
    mov ebp, esp

    cld
    jmp 0x8000

times 510-($-$$) db 0
dw 0xAA55
