#include "../include/semyos.h"

uint16_t x = 0;
uint16_t y = 16;
uint32_t len = 0;
uint32_t cursor;
bool modified = false;

void update_screen(char *filename, char *buf){
	x = 0;
	y = 16;

	static uint8_t name_size = 0;

	if(name_size == 0){
		while(filename[name_size] != 0x00){
			name_size++;
		}
	}

	clear(18, 20, 28, 255);

	uint16_t tniottp = 512 - (name_size * 8); // The Name Index Of The Top Part

	set_cursor(tniottp, 0);
	print(filename);

	tniottp += (name_size * 8); // '*', Indicator of the Modified
	if(modified){
		set_cursor(tniottp, 0);
		print("*");
	}

	set_cursor(0, 752);
	print("[^S] Save File | [Esc] Close File");

	for(uint32_t i = 0; i <= len; i++){
		set_cursor(x, y);

		if(y >= 752) break;

		if(i == cursor) print("_");
		if(i == len) break;

		if(buf[i] == '\n'){
			x = 0;
			y += 16;
		} else {
			char character[2] = {buf[i], '\0'};
			print(character);
			x += 8;
			if(x >= 1024){
				x = 0;
				y += 16;
		    }
		}
	}
}

void main(int argc, char **argv){
	cursor = len;

	if(argc == 0){
		print("Usage: okb <file>");
		exit();
	}

	uint8_t name_size = 0;
	char filename[29];

	while(argv[0][name_size] != 0x00){
		if(name_size > 28){
			print("Error: The name is too long.");
			exit();
		}

		filename[name_size] = argv[0][name_size];
		name_size++;
	} filename[name_size] = 0x00;

	uint32_t capacity = 4096;
	char *buf = malloc(capacity);

	int fd = open(filename, O_RDONLY);

	if(fd >= 0){
		while(1){
			if(len + 4096 > capacity){
				capacity *= 2;
				buf = realloc(buf, capacity);
			}

			int r = read(fd, buf + len, 4096);
			if(r <= 0) break;
			len += r;
		}
		close(fd);
		cursor = len;
	}

	buf[len] = '\0';

	update_screen(filename, buf);

	while(1){
		set_cursor(x, y);

		uint8_t key = getkey();

		if((key >= 32 && key <= 126) || key == '\n' || key == '\t'){
			if(len + 2 >= capacity){
				capacity *= 2;
				buf = realloc(buf, capacity);
			}

			for (uint32_t i = len + 1; i > cursor; i--) {
			    buf[i] = buf[i - 1];
			}

			buf[cursor] = key;
			cursor++;
			len++;
			modified = true;
			update_screen(filename, buf);
		}
		else if(key == KEY_ESC){
			if(modified){
				set_cursor(312, 736);
				print("Exit without saving? Y/N:");

				while(1){
					key = getkey();
					if(key == 'y'){
						clear(0, 0, 0, 255);
						set_cursor(0, -16);
						free(buf);
						exit();
					} else if(key == 'n'){
						update_screen(filename, buf);
						break;
					}
				}
			} else {
			    clear(0, 0, 0, 255);
			    set_cursor(0, -16);
			    free(buf);
			    exit();
			}
		}
		else if(key == KEY_CTRL_S){
			int wfd = open(filename, O_WRONLY | O_CREAT);

			write(wfd, buf, len);
			close(wfd);

			modified = false;
			update_screen(filename, buf);
		}
		else if(key == KEY_LEFT && cursor > 0){
			cursor--;
			update_screen(filename, buf);
		} else if(key == KEY_RIGHT && cursor < len){
			cursor++;
			update_screen(filename, buf);
		}
		else if(key == '\b' && cursor > 0){
			for (uint32_t i = cursor - 1; i < len; i++) {
			    buf[i] = buf[i + 1];
			}
			cursor--;
			len--;
			modified = true;
			update_screen(filename, buf);
		}
	}

	free(buf);
	exit();
}
