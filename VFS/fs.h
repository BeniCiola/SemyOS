#define MAX_PROC_FDS 16

#define O_RDONLY 0x01
#define O_WRONLY 0x02
#define O_RDWR   0x03
#define O_CREAT  0x04
#define O_TRUNC  0x08

typedef struct {
	int used;
	int inode_id;
	uint32_t offset;
	uint32_t flags;
} file_descriptor_t;
