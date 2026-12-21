#include "../include/semyos.h"

uint16_t x = 0;
uint16_t y = 16;
uint32_t len = 0;
uint32_t cursor = 0;
uint32_t scroll_row = 0;
bool modified = false;

void update_screen(char *filename, char *buf){
	static uint8_t name_size = 0;

	if(name_size == 0){
		while(filename[name_size] != 0x00){
			name_size++;
		}
	}

	uint32_t cx = 0;
	uint32_t cursor_row = 0;

	for(uint32_t i = 0; i < cursor; i++){
		if(buf[i] == '\n'){
			cx = 0; cursor_row++;
		} else if(buf[i] == '\t'){
			cx += 32 - (cx % 32);
		} else {
			cx += 8;
		}

		if(cx >= 1024){
			cx = 0; cursor_row++;
		}
	}

	if(cursor_row < scroll_row) scroll_row = cursor_row;
	if(cursor_row >= scroll_row + 45) scroll_row = cursor_row - 44;

	clear(18, 20, 28, 255);

	uint16_t tniottp = 512 - (name_size * 8); // The Name Index Of The Top Part

	set_cursor(tniottp, 0);
	print(filename);

	tniottp += (name_size * 8); // '*', Indicator of the Modified
	if(modified){
		set_cursor(tniottp, 0);
		print("*");
	}

	static bool premodified = false;

	if(premodified == true && modified == false){
		set_cursor(468, 736);
		print("File saved.");
	}

	premodified = modified;

	set_cursor(0, 752);
	print("[^S] Save File | [Esc] Close File");

	x = 0;
	uint32_t current_row = 0;

	for(uint32_t i = 0; i <= len; i++){
		if(current_row >= scroll_row + 45) break;

		if(current_row >= scroll_row){
			uint16_t screen_y = 16 + ((current_row - scroll_row) * 16);

			if(i == cursor){
				set_cursor(x, screen_y);
				print("_");
			}
			if(i == len) break;

			if(buf[i] != '\n' && buf[i] != '\t'){
				char character[2] = {buf[i], '\0'};
				set_cursor(x, screen_y);
				print(character);
			}
		} else {
			if(i == len) break;
		}

		if(buf[i] == '\n'){
			x = 0;
			current_row++;
		} else if(buf[i] == '\t'){
			x += 32 - (x % 32);
			if(x >= 1024){
				x = 0;
				current_row++;
			}
		} else {
			x += 8;
			if(x >= 1024){
				x = 0;
				current_row++;
			}
		}
	}
	flip();
}

void main(int argc, char **argv){
	cursor = len;

	if(argc == 0 || argc > 1){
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
				set_cursor(412, 736);
				print("Exit without saving? Y/N:");
				flip();

				while(1){
					key = getkey();
					if(key == 'y'){
						clear(0, 0, 0, 255);
						flip();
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
			    flip();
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
		} else if(key == '\b' && cursor > 0){
			for (uint32_t i = cursor - 1; i < len; i++) {
			    buf[i] = buf[i + 1];
			}
			cursor--;
			len--;
			modified = true;
			update_screen(filename, buf);
		}

		if(key == KEY_LEFT && cursor > 0){
			cursor--;
			update_screen(filename, buf);
		} else if(key == KEY_RIGHT && cursor < len){
			cursor++;
			update_screen(filename, buf);
		}

		uint32_t line_start = cursor;
		while(line_start > 0 && buf[line_start - 1] != '\n') line_start--;
		uint32_t col = cursor - line_start;

		if(key == KEY_UP && line_start > 0){
			uint32_t prev_end = line_start - 1;
			uint32_t prev_start = prev_end;
			while(prev_start > 0 && buf[prev_start - 1] != '\n') prev_start--;

			uint32_t prev_len = prev_end - prev_start;

			cursor = prev_start + ((col < prev_len) ? col : prev_len);
			update_screen(filename, buf);
		} else if(key == KEY_DOWN){
			uint32_t line_end = cursor;
			while(line_end < len && buf[line_end] != '\n') line_end++;

			if(line_end < len){
				uint32_t next_start = line_end + 1;
				uint32_t next_end = next_start;

				while(next_end < len && buf[next_end] != '\n') next_end++;

				uint32_t next_len = next_end - next_start;
				cursor = next_start + ((col < next_len) ? col : next_len);

				update_screen(filename, buf);
			}
		}
	}

	free(buf);
	exit();
}
