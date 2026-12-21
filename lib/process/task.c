#define STACK_SIZE 65536

typedef enum {
	TASK_READY,
	TASK_RUNNING,
	TASK_BLOCKED,
	TASK_TERMINATED
} task_state_t;

typedef struct task {
	uint32_t *esp;
	uint32_t id;
	task_state_t state;

	void *prog_mem;
	void (*entry)(int argc, char **argv);

	uint8_t *stack;
	struct task *next;
	struct task *parent;
	uint32_t *page_dir;
	uint32_t heap_end;

	int argc;
	char **argv;

	file_descriptor_t fd_table[MAX_PROC_FDS];
} task_t;

extern void context_switch(uint32_t **old_esp, uint32_t *new_esp);

void preempt_disable(void);
void preempt_enable(void);
void korolev_tick(void);

static task_t boot_task;
static task_t *task_head = NULL;
static task_t *current_task = NULL;

static uint32_t next_task_id = 1;
static volatile uint32_t preempt_count = 0;
static int scheduler_ready = 0;

void task_bootstrap(void);
void task_exit(void);
void task_reap_terminated(void);

void task_prepare_stack(task_t *task)
{
	uintptr_t top = (uintptr_t)(task->stack + STACK_SIZE);
	uint32_t *sp = (uint32_t *)top;

	*--sp = 0;
	*--sp = (uint32_t)(uintptr_t)task_bootstrap;

	*--sp = 0;
	*--sp = 0;
	*--sp = 0;
	*--sp = 0;

	task->esp = sp;
}

void task_reap_terminated(void){
	preempt_disable();

	task_t *prev = task_head;
	task_t *cur = prev->next;

	while (cur != task_head) {
		if (cur->state == TASK_TERMINATED &&
			cur != current_task) {

			task_t *dead = cur;

			if (dead->page_dir != NULL && dead->page_dir != page_directory) {
				vmm_destroy_address_space(dead->page_dir);
			}

			cur = cur->next;
			prev->next = cur;

			if (dead->stack != NULL) {
				kfree(dead->stack);
			}
			kfree(dead);
		} else {
			prev = cur;
			cur = cur->next;
		}
	}

	preempt_enable();
}

task_t *task_create(void (*entry)(int argc, char **argv)){
	if (!scheduler_ready || entry == NULL)
		return NULL;

	task_reap_terminated();

	task_t *task = kmalloc(sizeof(task_t));

	if (task == NULL)
		return NULL;

	task->stack = kmalloc(STACK_SIZE);

	if (task->stack == NULL) {
		kfree(task);
		return NULL;
	}

	task->entry = entry;
	task->state = TASK_READY;
	task->next = NULL;
	task->prog_mem = NULL;
	task->page_dir = page_directory;
	task->argc = 0;
	task->argv = NULL;
	task->heap_end = 0;

	for(int i = 0; i < MAX_PROC_FDS; i++){
		task->fd_table[i].used = 0;
	}

	task_prepare_stack(task);

	preempt_disable();

	task->id = next_task_id++;

	task->next = task_head->next;
	task_head->next = task;

	task->parent = NULL;

	preempt_enable();

	return task;
}

void task_bootstrap(void)
{
	__asm__ volatile ("sti");

	current_task->entry(current_task->argc, current_task->argv);

	task_exit();
}

void task_exit(void)
{
	preempt_disable();

	current_task->state = TASK_TERMINATED;

	if(current_task->parent != NULL){
		current_task->parent->state = TASK_READY;
	}
	if(current_task->prog_mem != NULL){
		kfree(current_task->prog_mem);
		current_task->prog_mem = NULL;
	}

	for(int i = 0; i < MAX_PROC_FDS; i++){
		current_task->fd_table[i].used = 0;
	}

	video_set_double_buffer(false);

	preempt_enable();

	static uint32_t exit_count = 0;
	exit_count++;

	while(1){
		__asm__ volatile ("sti; hlt");
	}
}

void task_setup_args(task_t *task, const char *args)
{
	uintptr_t top = (uintptr_t)(task->stack + STACK_SIZE);

	if (args == NULL || args[0] == '\0') {
		task->argc = 0;
		task->argv = NULL;
		task_prepare_stack(task);
		return;
	}

	char *temp_ptrs[64];
	int argc = 0;
	uint32_t i = 0;

	while (args[i] != '\0' && argc < 64) {
		while (args[i] == ' ') i++;
		if (args[i] == '\0') break;

		uint32_t start = i;
		while (args[i] != ' ' && args[i] != '\0') i++;
		uint32_t len = i - start;

		top -= (len + 1);
		char *dest = (char *)top;

		for (uint32_t j = 0; j < len; j++) {
			dest[j] = args[start + j];
		}
		dest[len] = '\0';

		temp_ptrs[argc++] = dest;
	}

	top &= ~3;

	top -= (argc + 1) * sizeof(char *);
	char **argv = (char **)top;

	for (int j = 0; j < argc; j++) {
		argv[j] = temp_ptrs[j];
	}
	argv[argc] = NULL;

	task->argc = argc;
	task->argv = argv;

	uint32_t *sp = (uint32_t *)top;
	*--sp = 0;
	*--sp = (uint32_t)(uintptr_t)task_bootstrap;
	*--sp = 0;
	*--sp = 0;
	*--sp = 0;
	*--sp = 0;

	task->esp = sp;
}
