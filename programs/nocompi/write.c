#include "../include/semyos.h"

static uint32_t str_len(const char *s){
	uint32_t i = 0;
	while(s[i] != '\0') i++;
	return i;
}

void main(void){
	int fd = open("prueba.txt", O_RDWR | O_CREAT);
	if(fd < 0){
		print("No se pudo ni crear/abrir la wea del prueba.txt");
		exit();
	}

	const char *msg = "Holaza mamaza";
	int w = write(fd, msg, str_len(msg));
	close(fd);

	if(w > 0){
		print("write.sexy: archivo guardado.");
	} else {
		print("write.sexy: No se puto escribir.");
	}

	exit();
}
