#include "../include/semyos.h"

void main(void) {
    int fd = open("prueba.txt", O_RDONLY);
    if (fd < 0) {
        print("read.sexy: no existe prueba.txt");
        exit();
    }

    char buf[128];
    int n = read(fd, buf, sizeof(buf) - 1);
    close(fd);

    if (n > 0) {
        buf[n] = '\0';
        print(buf);
    } else {
        print("read.sexy: archivo vacio o error.");
    }

    exit();
}
