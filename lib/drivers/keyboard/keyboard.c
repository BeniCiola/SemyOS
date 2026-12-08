#define KEY_UP    0x80
#define KEY_DOWN  0x81
#define KEY_LEFT  0x82
#define KEY_RIGHT 0x83

static const unsigned char keymap_us[128] = {
	0,  27, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '=', '\b',
	'\t', 'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '[', ']', '\n',
	0,  'a', 's', 'd', 'f', 'g', 'h', 'j', 'k', 'l', ';', '\'', '`',   0,
	'\\', 'z', 'x', 'c', 'v', 'b', 'n', 'm', ',', '.', '/',   0,   '*',   0, ' ',
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	'-', 0, 0, 0, '+'
};

static const unsigned char keymap_us_shift[128] = {
	0,  27, '!', '@', '#', '$', '%', '^', '&', '*', '(', ')', '_', '+', '\b',
	'\t', 'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P', '{', '}', '\n',
	0,  'A', 'S', 'D', 'F', 'G', 'H', 'J', 'K', 'L', ':', '"', '~',   0,
	'|', 'Z', 'X', 'C', 'V', 'B', 'N', 'M', '<', '>', '?',   0,   '*',   0, ' ',
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	'-', 0, 0, 0, '+'
};

static uint8_t ps2_shift_pressed = 0;
static uint8_t ps2_ctrl_pressed = 0;
static uint8_t ps2_extended = 0;

void kbd_ring_buffer_init(KbdRingBuffer *rb){
	rb->head = 0;
	rb->tail = 0;
}

bool kbd_ring_buffer_is_empty(KbdRingBuffer *rb){
	return rb->head == rb->tail;
}

bool kbd_ring_buffer_is_full(KbdRingBuffer *rb){
	return ((rb->head + 1) & BUFFER_MASK) == rb->tail;
}


bool kbd_ring_buffer_push(KbdRingBuffer *rb, uint8_t val){
	if (kbd_ring_buffer_is_full(rb)){
		return false;
	}
	rb->data[rb->head] = val;
	rb->head = (rb->head + 1) & BUFFER_MASK;
	return true;
}

uint8_t kbd_ring_buffer_pop(KbdRingBuffer *rb){
	if(kbd_ring_buffer_is_empty(rb)){
		return 0;
	}
	uint8_t val = rb->data[rb->tail];
	rb->tail = (rb->tail + 1) & BUFFER_MASK;
	return val;
}


void keyboard_handler(void){
	uint8_t scancode = inb(0x60);

	if (scancode == 0xE0) {
	    ps2_extended = 1;
	    outb(0x20, 0x20);
	    return;
	}

	if (ps2_extended) {
	    ps2_extended = 0;
	    if (!(scancode & 0x80)) {
	        if (scancode == 0x48) kbd_ring_buffer_push(&kbd_buffer, KEY_UP);
	        else if (scancode == 0x50) kbd_ring_buffer_push(&kbd_buffer, KEY_DOWN);
	        else if (scancode == 0x4B) kbd_ring_buffer_push(&kbd_buffer, KEY_LEFT);
	        else if (scancode == 0x4D) kbd_ring_buffer_push(&kbd_buffer, KEY_RIGHT);
	    }
	    outb(0x20, 0x20);
	    return;
	}


	if(scancode == 0x2A || scancode == 0x36){
		ps2_shift_pressed = 1;
	} else if(scancode == (0x2A | 0x80) || scancode == (0x36 | 0x80)){
		ps2_shift_pressed = 0;
	} else if(scancode == 0x1D){
		ps2_ctrl_pressed = 1;
	} else if(scancode == (0x1D | 0x80)){
		ps2_ctrl_pressed = 0;
	} else if(!(scancode & 0x80) && scancode < 128){
		unsigned char l = ps2_shift_pressed ? keymap_us_shift[scancode] : keymap_us[scancode];

		if(ps2_ctrl_pressed && l >= 'a' && l <= 'z'){
			l = l - 'a' + 1;
		}

		if(l != 0){
			kbd_ring_buffer_push(&kbd_buffer, l);
		}
	}

	outb(0x20, 0x20);
}

