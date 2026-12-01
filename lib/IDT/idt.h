#ifndef IDT_H
#define IDT_H

struct idt_entry_struct {
	uint16_t base_low;
	uint16_t sel;
	uint8_t always0;
	uint8_t flags;
	uint16_t base_high;
} __attribute__((packed));

typedef struct idt_entry_struct idt_entry_t;

struct idt_ptr_struct {
	uint16_t limit;
	uint32_t base;
} __attribute__((packed));

typedef struct idt_ptr_struct idt_ptr_t;

typedef struct {
	uint32_t edi, esi, ebp, esp, ebx, edx, exc, eax;
	uint32_t eflags;
	uint32_t int_no, err_code;
	uint32_t eip, cs, user_eflags;
} isr_regs_t;

void init_idt(void);
void idt_set_gate(uint8_t num, uint32_t base, uint16_t sel, uint8_t flags);

#endif
