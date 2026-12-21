#define PIT_COMMAND 0x43
#define PIT_CHANNEL0 0x40

void korolev_tick(void);
uint8_t inb(uint16_t port);
void outb(uint16_t port, uint8_t val);

volatile uint16_t timer_ticks = 0;
volatile uint32_t timer_seconds = 0;
static volatile uint64_t timer_ms_monotonic = 0;

static inline uint32_t timer_save_irq_disable(void) {
	uint32_t flags;
	__asm__ volatile("pushfl; popl %0; cli" : "=r"(flags) : : "memory");
	return flags;
}

static inline void timer_restore_irq(uint32_t flags) {
	__asm__ volatile("pushl %0; popfl" : : "r"(flags) : "memory", "cc");
}

void timer_init(uint16_t frequency) {
	if (frequency == 0) return;
	uint32_t divisor = 1193182u / frequency;

	outb(PIT_COMMAND, 0x36);
	outb(PIT_CHANNEL0, (uint8_t)(divisor & 0xFFu));
	outb(PIT_CHANNEL0, (uint8_t)((divisor >> 8) & 0xFFu));
}

void timer_handler(void) {
	outb(0x20, 0x20);

	timer_ms_monotonic++;
	timer_ticks++;
	if (timer_ticks >= 1000u) {
		timer_seconds++;
		timer_ticks = 0;
	}

	korolev_tick();
}

uint64_t timer_now_ms(void) {
	uint32_t flags = timer_save_irq_disable();
	uint64_t now = timer_ms_monotonic;
	timer_restore_irq(flags);
	return now;
}

void sleep_millis(uint32_t ms) {
	uint64_t target = timer_now_ms() + (uint64_t)ms;

	while (timer_now_ms() < target) {
		uint32_t flags;
		__asm__ volatile("pushfl; popl %0" : "=r"(flags));
		if (flags & (1u << 9)) {
			__asm__ volatile("hlt");
		} else {
			__asm__ volatile("sti; hlt; cli");
		}
	}
}
