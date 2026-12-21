#include "../include/semyos.h"

#define SEXY_MAGIC 0x59584553

bool str_eq(const char *a, const char *b){
	for(int i = 0; a[i] == b[i]; i++){
		if(a[i] == '\0') return true;
	}
	return false;
}

uint32_t parse_number(const char *str){
	int i = 0;
	uint32_t res = 0;

	if (str[i] == '0' && (str[i + 1] == 'x' || str[i + 1] == 'X')) {
		i += 2;

		while (str[i] != '\0'){
			char c = str[i];
			int val = 0;

			if (c >= '0' && c <= '9'){
				val = c - '0';
			} else if (c >= 'a' && c <= 'f'){
				val = c - 'a' + 10;
			} else if (c >= 'A' && c <= 'F'){
				val = c - 'A' + 10;
			} else {
				break;
			}

			res = res * 16 + val;
			i++;
		}
	} else {
		while(str[i] >= '0' && str[i] <= '9'){
			res = res * 10 + (str[i] - '0');
			i++;
		}
	}

	return res;
}

typedef struct __attribute__((packed)) {
	uint32_t magic;
	uint32_t entry_offset;
	uint32_t code_size;
	uint32_t bss_size;
	uint8_t  reserved[16];
} sexy_header_t;

typedef struct {
    char name[32];
    uint32_t addr;
} Label;

Label labels[128];
uint32_t label_count = 0;

int64_t find_label(const char *name){
	for(uint32_t i = 0; i < label_count; i++){
		if(str_eq(labels[i].name, name)){
			return (int64_t)labels[i].addr;
		}
	}

	return -1;
}

uint32_t out_cap = 4096;
uint32_t code_size = 0;
uint8_t *out_buf = NULL;

void emit_byte(uint8_t b){
	if(code_size + 1 >= out_cap){
		out_cap *= 2;
		uint8_t *tmp = realloc(out_buf, out_cap);
		if(!tmp) exit();
		out_buf = tmp;
	}

	out_buf[code_size] = b;
	code_size++;
}

void emit_u32(uint32_t val){
	emit_byte(val & 0xFF);
	emit_byte((val >> 8) & 0xFF);
	emit_byte((val >> 16) & 0xFF);
	emit_byte((val >> 24) & 0xFF);
}

void process_instruction(const char *mnemonic, const char *operands, uint32_t *pc, int pass);

void assemble_pass(const char *src, int pass) {
    uint32_t pc = 0x40000000;
    if(pass == 1) label_count = 0;
    if(pass == 2) code_size = 0;

    uint32_t line_cap = 256;
    char *line = malloc(line_cap);
    if(!line) exit();
    uint32_t src_idx = 0;

    while(src[src_idx] != '\0'){
        uint32_t line_len = 0;
        bool in_comment = false;

        while(src[src_idx] != '\0' && src[src_idx] != '\n'){
            char c = src[src_idx++];

            if(c == ';') in_comment = true;
            if(in_comment || c == '\r') continue;

            if(line_len + 2 >= line_cap){
                line_cap *= 2;
                char *tmp = realloc(line, line_cap);
                if(!tmp){
                    free(line);
                    exit();
                }
                line = tmp;
            }
            line[line_len++] = c;
        }
        if(src[src_idx] == '\n') src_idx++;
        line[line_len] = '\0';

        char *p = line;
        while(*p == ' ' || *p == '\t') p++;

        uint32_t end = 0;
        while(p[end] != '\0') end++;
        while(end > 0 && (p[end - 1] == ' ' || p[end - 1] == '\t')){
            p[--end] = '\0';
        }
        if(*p == '\0') continue;

        char *colon = NULL;
        for(uint32_t i = 0; p[i] != '\0' && p[i] != ' ' && p[i] != '\t' && p[i] != '"'; i++){
            if(p[i] == ':'){
                colon = &p[i];
                break;
            }
        }

        if(colon != NULL){
            *colon = '\0';
            if(pass == 1 && label_count < 128){
                uint32_t j = 0;
                while(p[j] != '\0' && j < 31){
                    labels[label_count].name[j] = p[j];
                    j++;
                }
                labels[label_count].name[j] = '\0';
                labels[label_count].addr = pc;
                label_count++;
            }
            p = colon + 1;
            while(*p == ' ' || *p == '\t') p++;
            if(*p == '\0') continue;
        }

        char *mnemonic = p;
        while(*p != '\0' && *p != ' ' && *p != '\t') p++;
        if(*p != '\0') {
            *p++ = '\0';
            while(*p == ' ' || *p == '\t') p++;
        }
        char *operands = p;

        process_instruction(mnemonic, operands, &pc, pass);
    }

    free(line);
}

int parse_reg(const char *str){
	static const char *regs[9] = {"eax", "ecx", "edx", "ebx", "esp", "ebp", "esi", "edi", NULL};

	if(str == NULL) return -1;

	for(uint8_t i = 0; regs[i] != NULL; i++){
		if(str_eq(str, regs[i])){
			return i;
		}
	}

	return -1;
}

bool split_operands(char *operands, char **op1, char **op2){
	int quote = 0;

	for(uint32_t i = 0; operands[i] != '\0'; i++){
		if(operands[i] == '"'){
			if(quote == 1){
				quote = 0;
			} else if(quote == 0){
				quote = 1;
			}
		} else if(operands[i] == '\''){
			if(quote == 2){
				quote = 0;
			} else if(quote == 0){
				quote = 2;
			}
		}

		if(!quote && operands[i] == ','){
			operands[i] = '\0';

			uint32_t k = i;
			while(k > 0 && (operands[k - 1] == ' ' || operands[k - 1] == '\t')){
				operands[--k] = '\0';
			}

			k = i + 1;
			while(operands[k] == ' ' || operands[k] == '\t'){
				k++;
			}

			*op1 = operands;
			*op2 = &operands[k];
			return true;
		}
	}
	return false;
}

uint32_t eval_value(const char *str, int pass){
	if(str == NULL || str[0] == '\0') return 0;

	if(str[0] >= '0' && str[0] <= '9'){
		return parse_number(str);
	} else if((str[0] >= 'A' && str[0] <= 'Z') || (str[0] >= 'a' && str[0] <= 'z') || str[0] == '_' || str[0] == '-'){
		if(pass == 1) return 0;
		if(pass == 2) {
			int64_t val = find_label(str);
			return (val >= 0) ? (uint32_t)val : 0;
		}
	}
	return 0;
}

void process_instruction(const char *mnemonic, const char *operands, uint32_t *pc, int pass){
	if(str_eq(mnemonic, "ret")){
		if(pass == 2) emit_byte(0xC3);
		*pc += 1;
	} else if(str_eq(mnemonic, "nop")){
		if(pass == 2) emit_byte(0x90);
		*pc += 1;
	} else if(str_eq(mnemonic, "int")){
		if(pass == 2){
			emit_byte(0xCD);
			emit_byte((uint8_t)eval_value(operands, pass));
		}
		*pc += 2;
	} else if(str_eq(mnemonic, "push")){
		int reg = parse_reg(operands);
		if(reg >= 0){
			if(pass == 2) emit_byte(0x50 + reg);
			*pc += 1;
		}
	} else if(str_eq(mnemonic, "pop")){
		int reg = parse_reg(operands);
		if(reg >= 0){
			if(pass == 2) emit_byte(0x58 + reg);
			*pc += 1;
		}
	} else if(str_eq(mnemonic, "mov")){
		char *op1 = NULL;
		char *op2 = NULL;

		if(!split_operands((char *)operands, &op1, &op2)){
			return;
		}

		int dest_reg = parse_reg(op1);
		int src_reg = parse_reg(op2);

		if(dest_reg < 0) return;

		if(src_reg >= 0){
			if(pass == 2){
				emit_byte(0x89);
				emit_byte(0xC0 | (src_reg << 3) | dest_reg);
			}
			*pc += 2;
		} else if(src_reg == -1){
			if(pass == 2){
				emit_byte(0xB8 + dest_reg);
				emit_u32(eval_value(op2, pass));
			}
			*pc += 5;
		}
	} else if(str_eq(mnemonic, "jmp")){
		uint32_t target_addr = eval_value(operands, pass);
		if(pass == 2){
			emit_byte(0xE9);
			emit_u32(target_addr - (*pc + 5));
		}
		*pc += 5;
	} else if(str_eq(mnemonic, "call")){
		uint32_t target_addr = eval_value(operands, pass);
		if(pass == 2){
			emit_byte(0xE8);
			emit_u32(target_addr - (*pc + 5));
		}
		*pc += 5;
	} else if(str_eq(mnemonic, "db")){
		const char *p = operands;
		while(*p != '\0'){
			while(*p == ' ' || *p == '\t') p++;
			if(*p == '\0') break;

			if(*p == '"'){
				p++;
				while(*p != '\0' && *p != '"'){
					if(pass == 2) emit_byte((uint8_t)*p);
					*pc += 1;
					p++;
				}
				if(*p == '"') p++;
			} else {
				char num[32];
				uint8_t k = 0;
				while(*p != '\0' && *p != ' ' && *p != '\t' && *p != ','){
					if(k < 31) num[k++] = *p;
					p++;
				}
				num[k] = '\0';
				if(pass == 2) emit_byte((uint8_t)parse_number(num));
				*pc += 1;
			}

			while(*p == ' ' || *p == '\t' || *p == ',') p++;
		}
	}
}

void main(int argc, char **argv){
	if(argc < 2 || argc > 2){
		print("Usage: sasm <input.asm> <output.sexy>");
		exit();
	}

	uint32_t capacity = 4096;
	char *buf = malloc(capacity);
	out_buf = malloc(out_cap);

	if(!buf || !out_buf){
		if(buf) free(buf);
		if(out_buf) free(out_buf);
		exit();
	}

	int fd = open(argv[0], O_RDONLY);
	uint32_t len = 0;

	if(fd >= 0){
		while(1){
			if(len + 4096 > capacity){
				capacity *= 2;
				char *tmp = realloc(buf, capacity);
				if(!tmp){
					close(fd);
					free(buf);
					free(out_buf);
					exit();
				}
				buf = tmp;
			}

			int r = read(fd, buf + len, 4096);
			if(r <= 0) break;
			len += r;
		}
		close(fd);
	} else {
		print("Error: Cannot read the input file.");
		free(buf);
		free(out_buf);
		exit();
	}

	buf[len] = '\0';

	assemble_pass(buf, 1);

	int64_t entry = find_label("_start");
	if (entry < 0) entry = find_label("main");
	uint32_t entry_off = (entry >= 0) ? ((uint32_t)entry - 0x40000000) : 0;

	assemble_pass(buf, 2);

	int wfd = open(argv[1], O_WRONLY | O_CREAT);
	if(wfd < 0){
		print("Error: Cannot create the output file.");
		free(buf);
		free(out_buf);
		exit();
	}

	sexy_header_t header = {
		.magic = SEXY_MAGIC,
		.entry_offset = entry_off,
		.code_size = code_size,
		.bss_size = 0,
		.reserved = {0}
	};

	write(wfd, &header, sizeof(sexy_header_t));
	write(wfd, out_buf, code_size);

	close(wfd);
	free(buf);
	free(out_buf);
}
