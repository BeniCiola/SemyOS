bits 32
global idt_flush

idt_flush:
	mov eax, [esp + 4]

	lidt [eax]
	ret

global timer_handler_asm
global keyboard_handler_asm
global syscall_handler_asm

extern timer_handler
extern keyboard_handler
extern syscall_handler
extern isr_handler

timer_handler_asm:
	pushfd
	pushad
	call timer_handler
	popad
	popfd
	iretd

keyboard_handler_asm:
	pushfd
	pushad
	call keyboard_handler
	popad
	popfd
	iretd

syscall_handler_asm:
	pushfd
	pushad
	push esp

	call syscall_handler

	pop eax
	popad
	popfd

	iretd


%macro ISR_NOERRCODE 1
global isr%1
isr%1:
	push dword 0
	push dword %1
	jmp isr_common_stub
%endmacro

%macro ISR_ERRCODE 1
global isr%1
isr%1:
	push dword %1
	jmp isr_common_stub
%endmacro

ISR_NOERRCODE 0
ISR_NOERRCODE 1
ISR_NOERRCODE 2
ISR_NOERRCODE 3
ISR_NOERRCODE 4
ISR_NOERRCODE 5
ISR_NOERRCODE 6
ISR_NOERRCODE 7
ISR_ERRCODE   8
ISR_NOERRCODE 9
ISR_ERRCODE   10
ISR_ERRCODE   11
ISR_ERRCODE   12
ISR_ERRCODE   13
ISR_ERRCODE   14
ISR_NOERRCODE 15
ISR_NOERRCODE 16
ISR_ERRCODE   17
ISR_NOERRCODE 18
ISR_NOERRCODE 19
ISR_NOERRCODE 20
ISR_ERRCODE   21
ISR_NOERRCODE 22
ISR_NOERRCODE 23
ISR_NOERRCODE 24
ISR_NOERRCODE 25
ISR_NOERRCODE 26
ISR_NOERRCODE 27
ISR_NOERRCODE 28
ISR_NOERRCODE 29
ISR_NOERRCODE 30
ISR_NOERRCODE 31

isr_common_stub:
	pushfd
	pushad
	push esp

	call isr_handler

	pop eax
	popad
	popfd
	add esp, 8
	iretd
