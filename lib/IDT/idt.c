#include "idt.h"

extern void syscall_handler_asm(void);

idt_entry_t idt[256];
idt_ptr_t idt_reg;

extern void idt_flush(uint32_t idt_ptr_address);
extern void timer_init(uint16_t frecuency);

extern void timer_handler_asm(void);
extern void keyboard_handler_asm(void);

extern void isr0(void);
extern void isr1(void);
extern void isr2(void);
extern void isr3(void);
extern void isr4(void);
extern void isr5(void);
extern void isr6(void);
extern void isr7(void);
extern void isr8(void);
extern void isr9(void);
extern void isr10(void);
extern void isr11(void);
extern void isr12(void);
extern void isr13(void);
extern void isr14(void);
extern void isr15(void);
extern void isr16(void);
extern void isr17(void);
extern void isr18(void);
extern void isr19(void);
extern void isr20(void);
extern void isr21(void);
extern void isr22(void);
extern void isr23(void);
extern void isr24(void);
extern void isr25(void);
extern void isr26(void);
extern void isr27(void);
extern void isr28(void);
extern void isr29(void);
extern void isr30(void);
extern void isr31(void);


void idt_set_gate(uint8_t num, uint32_t base, uint16_t sel, uint8_t flags){
	idt[num].base_low = base & 0xFFFF;
	idt[num].base_high = (base >> 16) & 0xFFFF;

	idt[num].sel = sel;
	idt[num].always0 = 0;
	idt[num].flags = flags;
}

void init_idt(void){
	idt_reg.limit = (sizeof(idt_entry_t) * 256) - 1;
	idt_reg.base = (uint32_t)&idt;

	for (int i = 0; i < 256; i++){
		idt_set_gate(i, 0, 0, 0);
	}

	idt_set_gate(0,  (uint32_t)isr0,  0x08, 0x8E);
	idt_set_gate(1,  (uint32_t)isr1,  0x08, 0x8E);
	idt_set_gate(2,  (uint32_t)isr2,  0x08, 0x8E);
	idt_set_gate(3,  (uint32_t)isr3,  0x08, 0x8E);
	idt_set_gate(4,  (uint32_t)isr4,  0x08, 0x8E);
	idt_set_gate(5,  (uint32_t)isr5,  0x08, 0x8E);
	idt_set_gate(6,  (uint32_t)isr6,  0x08, 0x8E);
	idt_set_gate(7,  (uint32_t)isr7,  0x08, 0x8E);
	idt_set_gate(8,  (uint32_t)isr8,  0x08, 0x8E);
	idt_set_gate(9,  (uint32_t)isr9,  0x08, 0x8E);
	idt_set_gate(10, (uint32_t)isr10, 0x08, 0x8E);
	idt_set_gate(11, (uint32_t)isr11, 0x08, 0x8E);
	idt_set_gate(12, (uint32_t)isr12, 0x08, 0x8E);
	idt_set_gate(13, (uint32_t)isr13, 0x08, 0x8E);
	idt_set_gate(14, (uint32_t)isr14, 0x08, 0x8E);
	idt_set_gate(15, (uint32_t)isr15, 0x08, 0x8E);
	idt_set_gate(16, (uint32_t)isr16, 0x08, 0x8E);
	idt_set_gate(17, (uint32_t)isr17, 0x08, 0x8E);
	idt_set_gate(18, (uint32_t)isr18, 0x08, 0x8E);
	idt_set_gate(19, (uint32_t)isr19, 0x08, 0x8E);
	idt_set_gate(20, (uint32_t)isr20, 0x08, 0x8E);
	idt_set_gate(21, (uint32_t)isr21, 0x08, 0x8E);
	idt_set_gate(22, (uint32_t)isr22, 0x08, 0x8E);
	idt_set_gate(23, (uint32_t)isr23, 0x08, 0x8E);
	idt_set_gate(24, (uint32_t)isr24, 0x08, 0x8E);
	idt_set_gate(25, (uint32_t)isr25, 0x08, 0x8E);
	idt_set_gate(26, (uint32_t)isr26, 0x08, 0x8E);
	idt_set_gate(27, (uint32_t)isr27, 0x08, 0x8E);
	idt_set_gate(28, (uint32_t)isr28, 0x08, 0x8E);
	idt_set_gate(29, (uint32_t)isr29, 0x08, 0x8E);
	idt_set_gate(30, (uint32_t)isr30, 0x08, 0x8E);
	idt_set_gate(31, (uint32_t)isr31, 0x08, 0x8E);

	pic_remap();

	idt_set_gate(32, (uint32_t)timer_handler_asm, 0x08, 0x8E);
	idt_set_gate(33, (uint32_t)keyboard_handler_asm, 0x08, 0x8E);
	idt_set_gate(0x80, (uint32_t)syscall_handler_asm, 0x08, 0x8E);

	idt_flush((uint32_t)&idt_reg);

	timer_init(1000);
	kbd_ring_buffer_init(&kbd_buffer);

	__asm__ volatile("sti");
}

void isr_handler(isr_regs_t *regs){
	preempt_disable();
	static const char *exception_messages[32] = {
		"Division By Zero",
		"Debug",
		"Non Maskable Interrupt",
		"Breakpoint",
		"Into Detected Overflow",
		"Out of Bounds",
		"Invalid Opcode",
		"No Coprocessor",
		"Double Fault",
		"Coprocessor Segment Overrun",
		"Bad TSS",
		"Segment Not Present",
		"Stack Fault",
		"General Protection Fault",
		"Page Fault",
		"Unknow Interrupt",
		"Coprocessor Fault",
		"Alignment Check",
		"Machine Check",
		"SIMD Floating-Point Exception",
		"Virtualization Exception",
		"Control Protection Exception",
		"Reserved",
		"Reserved",
		"Reserved",
		"Reserved",
		"Reserved",
		"Reserved",
		"Hypervisor Injection Exception",
		"VMM Communication",
		"Security Exception",
		"Reserved"
	};

	crlf_cursor();
	print_str((uint8_t *)exception_messages[regs->int_no], 255, 50, 50, 255);
	crlf_cursor();

	static uint32_t last_cr2 = 0;
	static uint32_t last_pf_err = 0;
	static uint32_t pf_count = 0;

	if(regs->int_no == 14){
		print_str((uint8_t *)": ", 255, 50, 50, 255);

		uint32_t addr;
		__asm__ volatile("mov %%cr2, %0" : "=r"(addr));

		put_hex24((addr >> 24) & 0xFF, 144, 213, 255, 255);
		put_hex24((addr >> 16) & 0xFF, 144, 213, 255, 255);
		put_hex24((addr >> 8) & 0xFF, 144, 213, 255, 255);
		put_hex24(addr & 0xFF, 144, 213, 255, 255);

		__asm__ volatile("mov %%cr2, %0" : "=r"(last_cr2));
		last_pf_err = regs->err_code;
		pf_count++;

		print_str((uint8_t *)" err=", 255, 255, 144, 255);
		put_hex24((last_pf_err >> 16) & 0xFF, 255, 255, 144, 255);
		put_hex24((last_pf_err >> 8) & 0xFF, 255, 255, 144, 255);
		put_hex24(last_pf_err & 0xFF, 255, 255, 144, 255);
	}

	if(current_task != NULL && current_task != &boot_task){
		print_str((uint8_t *)"Program terminated due to CPU exception.", 255, 50, 50, 255);
		crlf_cursor();

		preempt_enable();
		task_exit();
	}

	if(current_task == &boot_task){
		while(1){
			__asm__ volatile("cli; hlt");
		}
	}

	preempt_enable();
}
