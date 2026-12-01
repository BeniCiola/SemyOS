#ifndef SEMYOS_H
#define SEMYOS_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#define O_RDONLY  0x01
#define O_WRONLY  0x02
#define O_RDWR    0x03
#define O_CREAT   0x04

static inline void exit(void) {
    __asm__ volatile("int $0x80" : : "a"(0));
}

static inline void clear(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    __asm__ volatile("int $0x80" : : "a"(1), "b"(r), "c"(g), "d"(b), "D"(a));
}

static inline void put_pixel(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    __asm__ volatile("int $0x80" : : "a"(2), "b"(r), "c"(g), "d"(b), "D"(a));
}

static inline void set_cursor(uint32_t x, uint32_t y) {
    __asm__ volatile("int $0x80" : : "a"(3), "b"(x), "d"(y));
}

static inline void print(const char *str) {
    __asm__ volatile("int $0x80" : : "a"(4), "b"(str) : "memory");
}

static inline uint8_t getkey(void) {
    uint32_t ret;
    __asm__ volatile("int $0x80" : "=a"(ret) : "a"(5) : "memory");
    return (uint8_t)ret;
}

static inline int open(const char *name, uint32_t flags) {
    int ret;
    __asm__ volatile("int $0x80" : "=a"(ret) : "a"(6), "b"(name), "c"(flags) : "memory");
    return ret;
}

static inline int read(int fd, void *buf, uint32_t count) {
    int ret;
    __asm__ volatile("int $0x80" : "=a"(ret) : "a"(7), "b"(fd), "c"(buf), "d"(count) : "memory");
    return ret;
}

static inline int write(int fd, const void *buf, uint32_t count) {
    int ret;
    __asm__ volatile("int $0x80" : "=a"(ret) : "a"(8), "b"(fd), "c"(buf), "d"(count) : "memory");
    return ret;
}

static inline int close(int fd) {
    int ret;
    __asm__ volatile("int $0x80" : "=a"(ret) : "a"(9), "b"(fd));
    return ret;
}

#endif
