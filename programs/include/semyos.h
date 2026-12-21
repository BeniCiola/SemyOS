#ifndef SEMYOS_H
#define SEMYOS_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#define O_RDONLY  0x01
#define O_WRONLY  0x02
#define O_RDWR    0x03
#define O_CREAT   0x04

#define KEY_ESC    27
#define KEY_CTRL_S 19
#define KEY_UP     0x80
#define KEY_DOWN   0x81
#define KEY_LEFT   0x82
#define KEY_RIGHT  0x83

static inline __attribute__((noreturn)) void exit(void) {
    __asm__ volatile("int $0x80" : : "a"(0));
}

static inline void clear(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    __asm__ volatile("int $0x80" : : "a"(1), "b"(r), "c"(g), "d"(b), "D"(a));
}

static inline void set_cursor(uint32_t x, uint32_t y) {
    __asm__ volatile("int $0x80" : : "a"(2), "b"(x), "d"(y));
}

static inline void print(const char *str) {
    __asm__ volatile("int $0x80" : : "a"(3), "b"(str) : "memory");
}

static inline uint8_t getkey(void) {
    uint32_t ret;
    __asm__ volatile("int $0x80" : "=a"(ret) : "a"(4) : "memory");
    return (uint8_t)ret;
}

static inline int open(const char *name, uint32_t flags) {
    int ret;
    __asm__ volatile("int $0x80" : "=a"(ret) : "a"(5), "b"(name), "c"(flags) : "memory");
    return ret;
}

static inline int read(int fd, void *buf, uint32_t count) {
    int ret;
    __asm__ volatile("int $0x80" : "=a"(ret) : "a"(6), "b"(fd), "c"(buf), "d"(count) : "memory");
    return ret;
}

static inline int write(int fd, const void *buf, uint32_t count) {
    int ret;
    __asm__ volatile("int $0x80" : "=a"(ret) : "a"(7), "b"(fd), "c"(buf), "d"(count) : "memory");
    return ret;
}

static inline int close(int fd) {
    int ret;
    __asm__ volatile("int $0x80" : "=a"(ret) : "a"(8), "b"(fd));
    return ret;
}

static inline void *sbrk(uint32_t increment) {
	uint32_t ret;
	__asm__ volatile("int $0x80" : "=a"(ret) : "a"(9), "b"(increment) : "memory");
	return (void *)ret;
}

static inline void *memcpy(void *dest, const void *src, size_t n) {
	uint8_t *d = (uint8_t *)dest;
	const uint8_t *s = (const uint8_t *)src;

	while (n >= 4) {
		*(uint32_t *)d = *(const uint32_t *)s;
		d += 4; s += 4; n -= 4;
	}

	while (n > 0) {
		*d++ = *s++; n--;
	}

	return dest;
}

typedef struct UserBlockHeader {
	size_t size;
	int is_free;
	struct UserBlockHeader *next;
} UserBlockHeader;

static UserBlockHeader *user_heap_start = NULL;

static inline void *malloc(size_t size) {
	if (size == 0) return NULL;

	size = (size + 3) & ~3;

	UserBlockHeader *current = user_heap_start;
	UserBlockHeader *last = NULL;

	while (current != NULL) {
		if (current->is_free && current->size >= size) {
			current->is_free = 0;
			return (void *)(current + 1);
		}
		last = current;
		current = current->next;
	}

	size_t total_needed = sizeof(UserBlockHeader) + size;
    UserBlockHeader *new_block = (UserBlockHeader *)sbrk(total_needed);
    if (new_block == NULL) return NULL;

	new_block->size = size;
	new_block->is_free = 0;
	new_block->next = NULL;

	if (user_heap_start == NULL) {
		user_heap_start = new_block;
	} else if (last != NULL) {
		last->next = new_block;
	}

	return (void *)(new_block + 1);
}

static inline void free(void *ptr) {
	if (ptr == NULL) return;
    UserBlockHeader *block = ((UserBlockHeader *)ptr) - 1;
	block->is_free = 1;
}

static inline void *realloc(void *ptr, size_t new_size) {
	if (ptr == NULL) return malloc(new_size);

	if (new_size == 0) {
		free(ptr);
		return NULL;
	}

	UserBlockHeader *block = ((UserBlockHeader *)ptr) - 1;
	if (block->size >= new_size) return ptr;

	void *new_ptr = malloc(new_size);
	if (new_ptr == NULL) return NULL;

	memcpy(new_ptr, ptr, block->size);
	free(ptr);

	return new_ptr;
}

static inline void flip(void){
	__asm__ volatile("int $0x80" : : "a"(10));
}

#endif
