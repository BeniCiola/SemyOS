#ifndef SEMY_SEXY_H
#define SEMY_SEXY_H

#define SEXY_MAGIC 0x59584553

typedef struct __attribute__((packed)) {
	uint32_t magic;
	uint32_t entry_offset;
	uint32_t code_size;
	uint32_t bss_size;
	uint8_t  reserved[16];
} sexy_header_t;

#define SYS_EXIT      0
#define SYS_CLEAR     1
#define SYS_SETCURSOR 2
#define SYS_PRINT     3
#define SYS_GETKEY    4
#define SYS_OPEN      5
#define SYS_READ      6
#define SYS_WRITE     7
#define SYS_CLOSE     8
#define SYS_SBRK      9
#define SYS_FLIP     10

#endif
