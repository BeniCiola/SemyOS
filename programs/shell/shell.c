#define SHELL_BUFFER_INIT_SIZE 32

void shell_command_executer(Command command, uint8_t args_number, char *args){
	uint8_t invalid_num_args[] = "Error [args]: Invalid number of arguments";

	if(args != NULL){
		if(args_number != command.args_num && !command.varargs){
			crlf_cursor();
			print_str(invalid_num_args, 255, 50, 50, 255);

			kfree(args);

			return;
		}

		command.function(args);
		kfree(args);
	} else if(command.args_num == 0 && !command.varargs){
			command.function(NULL);
			kfree(args);
	} else {
		crlf_cursor();
		print_str(invalid_num_args, 255, 50, 50, 255);

		kfree(args);
	}
}

void shell_command_searcher(char *buffer){
	uint8_t commandnt[] = "Error [command]: The command doesn't exist";

	uint8_t list_i = 0;

	strlower(buffer);

	char *args = NULL;
	uint8_t args_num = 0;

	uint16_t i = 0;

	while(buffer[i] == ' ') i++;
	while(buffer[i] != ' ' && buffer[i] != 0) i++;

	if(*(buffer + i) == ' '){
		while(*(buffer + i) == ' '){
			if(*(buffer + i + 1) == 0x00){
				break;
			}

			i++;
		}

		if(*(buffer + i) != ' '){
			args = kmalloc(512);
			args_num = 1;
			if(args == NULL) return;

			uint16_t args_i = 0;

			while(*(buffer + i) != 0x00){
				if(*(buffer + i) == ' ' && *(buffer + i + 1) != ' ' && *(buffer + i + 1) != 0x00){
					args_num++;
				}

				args[args_i] = *(buffer + i);

				args_i++;
				i++;
			}

			args[args_i] = 0x00;
		}
	}

	while(commands_list[list_i].name != NULL){
		uint16_t name_letter_i = 0;
		uint16_t buffer_letter_i = 0;

		while(*(buffer + buffer_letter_i) == ' '){
			buffer_letter_i++;
		}


		while(1){
			if(commands_list[list_i].name[name_letter_i] == 0x00 && (*(buffer + buffer_letter_i) == 0x00 || *(buffer + buffer_letter_i) == ' ')){
				shell_command_executer(commands_list[list_i], args_num, args);
				return;
			}

			if(*(buffer + buffer_letter_i) != commands_list[list_i].name[name_letter_i]) break;

			buffer_letter_i++;
			name_letter_i++;
		}

		list_i++;
	}

	uint16_t buffer_letter_i = 0;

	while(*(buffer + buffer_letter_i) == ' '){
		buffer_letter_i++;
	}

	uint16_t path_i = 0;
	char route[256];

	while(path_env != NULL && path_env[path_i] != 0x00){
		if(path_env[path_i] == 'P' && path_env[path_i + 1] == 'A' && path_env[path_i + 2] == 'T' && path_env[path_i + 3] == 'H' && path_env[path_i + 4] == '='){
			path_i += 5;

			while(path_env[path_i] != 0x00){
				uint16_t route_i = 0;

				while(path_env[path_i] != ':' && path_env[path_i] != ';' && path_env[path_i] != 0x00){
					route[route_i++] = path_env[path_i++];
				}

				if(route_i > 0 && route[route_i - 1] != '/'){
					route[route_i++] = '/';
				}

				uint16_t cmd_i = buffer_letter_i;
				while(buffer[cmd_i] != ' ' && buffer[cmd_i] != 0x00){
					route[route_i++] = buffer[cmd_i++];
				}

				route[route_i]     = '.';
				route[route_i + 1] = 's';
				route[route_i + 2] = 'e';
				route[route_i + 3] = 'x';
				route[route_i + 4] = 'y';
				route[route_i + 5] = 0x00;

				task_t *proc = sexy_load(route, args, true);
				if(proc != NULL){
					crlf_cursor();
					preempt_disable();
					proc->parent = current_task;
					current_task->state = TASK_BLOCKED;
					preempt_enable();

					while(current_task->state == TASK_BLOCKED){
						__asm__ volatile("sti; hlt");
					}

					if(args != NULL) kfree(args);
					return;
				}

				if(path_env[path_i] == ';' || path_env[path_i] == 0x00) break;
				path_i++;
			}
			break;
		}
		path_i++;
	}


	if(args != NULL) kfree(args);

	crlf_cursor();
	print_str(commandnt, 255, 50, 50, 255);

	return;
}

char* path_source(void){
	int etc_dir_id = mik_lookup(0, "etc");
	int pathsrc_id = mik_lookup(etc_dir_id, ".semyrc");

	uint32_t page_phys = pmm_alloc_block();
	vmm_map_page(page_phys, page_phys, PTE_PCD | PTE_PRESENT | PTE_RW);
	uint8_t *buf = (uint8_t *)page_phys;

	mik_inode_t inode;
	mik_read_inode(pathsrc_id, &inode, buf);

	char *new_path_env = kmalloc(inode.size + 1);
	if(new_path_env == NULL){
		pmm_free_block(page_phys);
		return NULL;
	}

	mik_read(pathsrc_id, new_path_env, inode.size);

	new_path_env[inode.size] = 0x00;

	for(int i = 0; new_path_env[i] != 0x00; i++){
		if(new_path_env[i] == '\n' || new_path_env[i] == '\r') new_path_env[i] = 0x00;
	}

	pmm_free_block(page_phys);

	if(etc_dir_id < 0 || pathsrc_id < 0) return NULL;

	return new_path_env;
}

void shell(void){
	path_env = path_source();

	char *buffer = kmalloc(SHELL_BUFFER_INIT_SIZE);
	if(buffer == NULL) return;

	uint16_t buffer_index = 0;
	bool special_char = false;

	for(uint16_t i = 0; i < SHELL_BUFFER_INIT_SIZE; i++){
		buffer[i] = 0x00;
	}

	uint16_t buffer_size = SHELL_BUFFER_INIT_SIZE;

	print_str((uint8_t *)current_path, 144, 213, 255, 255);
	put_char('>', 255, 255, 255, 255);
	print_posx += 8;
	put_char('_', 255, 255, 255, 255);

	while(1){
		__asm__ volatile ("cli");

		if(kbd_ring_buffer_is_empty(&kbd_buffer)){
			__asm__ volatile ("sti; hlt" ::: "memory");
			continue;
		}

		__asm__ volatile ("sti");

		uint8_t l = kbd_ring_buffer_pop(&kbd_buffer);

		put_char('_', 0, 0, 0, 255);

		if(l == '\n'){
			shell_command_searcher(buffer);

			for(uint16_t i = 0; i < buffer_size; i++){
				buffer[i] = 0x00;
			}

			buffer_index = 0;

			crlf_cursor();

			print_str((uint8_t *)current_path, 144, 213, 255, 255);
			put_char('>', 255, 255, 255, 255);
			print_posx += 8;

			special_char = true;
		}

		if(l == '\b'){
			if(buffer_index > 0){
				if(print_posx == 0){
					print_posx = 1016;
					print_posy -= 16;
				} else {
					print_posx -= 8;
				}

				buffer_index--;

				uint16_t i = buffer_index;
				while(buffer[i] != 0x00){
					buffer[i] = buffer[i + 1];
					i++;
				}

				uint32_t sx = print_posx, sy = print_posy;
				for(uint16_t j = buffer_index; buffer[j] != 0x00; j++){
					clear_char(0, 0, 0, 255);
					print_posx += 8;
					put_char(buffer[j], 255, 255, 255, 255);
					print_posx += 8;
					if(print_posx >= 1024) crlf_cursor();
				}

				clear_char(0, 0, 0, 255);
				print_posx += 8;

				print_posx = sx;
				print_posy = sy;
			}
			special_char = true;
		}

		if(l == KEY_LEFT && buffer_index > 0){
			put_char('_', 0, 0, 0, 255);

			put_char(*(buffer + buffer_index), 255, 255, 255, 255);

			buffer_index--;

			if(print_posx > 0){
				print_posx -= 8;
			} else {
				print_posx = 1016;
				print_posy -= 16;
			}

			special_char = true;
		}

		if(l == KEY_RIGHT && buffer_index < buffer_size && *(buffer + buffer_index) != 0x00){
			put_char('_', 0, 0, 0, 255);

			put_char(*(buffer + buffer_index), 255, 255, 255, 255);

			buffer_index++;

			if(print_posx <= 1008){
				print_posx += 8;
			} else {
				crlf_cursor();
			}

			special_char = true;
		}

		if(!special_char && l >= 32 && l <= 126){
			uint16_t len = 0;
			while(buffer[len] != 0x00) len++;

			if(len < buffer_size - 1){
				for(uint16_t i = len + 1; i > buffer_index; i--){
					buffer[i] = buffer[i - 1];
				}
				buffer[buffer_index] = l;

				uint32_t sx = print_posx, sy = print_posy;
				for(uint16_t j = buffer_index; buffer[j] != 0x00; j++){
					clear_char(0, 0, 0, 255);
					print_posx += 8;
					put_char(buffer[j], 255, 255, 255, 255);
					print_posx += 8;
					if(print_posx >= 1024) crlf_cursor();
				}

				buffer_index++;
				print_posx = sx + 8;
				print_posy = sy;
				if(print_posx >= 1024) crlf_cursor();
			} else {
				uint16_t old_size = buffer_size;
				buffer_size *= 2;
				char *new_buf = krealloc(buffer, buffer_size);
				if(new_buf != NULL){
					buffer = new_buf;
					memset(buffer + old_size, 0, buffer_size - old_size);
				} else {
					buffer_size /= 2;
				}

				for(uint16_t i = len + 1; i > buffer_index; i--){
					buffer[i] = buffer[i - 1];
				}
				buffer[buffer_index] = l;

				uint32_t sx = print_posx, sy = print_posy;
				for(uint16_t j = buffer_index; buffer[j] != 0x00; j++){
					clear_char(0, 0, 0, 255);
					print_posx += 8;
					put_char(buffer[j], 255, 255, 255, 255);
					print_posx += 8;
					if(print_posx >= 1024) crlf_cursor();
				}

				buffer_index++;
				print_posx = sx + 8;
				print_posy = sy;
				if(print_posx >= 1024) crlf_cursor();
			}
		}

		put_char('_', 255, 255, 255, 255);

		special_char = false;
	}
}
