task_t *sexy_load(const char *name, const char *args, bool silent){
	int id = mik_lookup_path(name);

	if(id < 0){
		if(!silent){
			crlf_cursor();
			print_str((uint8_t *)"The file doesn't exist.", 255, 50, 50, 255);
		}
		return NULL;
	}

	uint32_t page_phys = pmm_alloc_block();
	vmm_map_page(page_phys, page_phys, PTE_PCD | PTE_PRESENT | PTE_RW);
	uint8_t *buf = (uint8_t *)page_phys;

	mik_inode_t inode;
	mik_read_inode(id, &inode, buf);

	if(inode.type != MIK_TYPE_FILE){
		crlf_cursor();
		print_str((uint8_t *)"The file isn't a file.", 255, 50, 50, 255);

		pmm_free_block(page_phys);

		return NULL;
	}

	if((inode.perms & MIK_PERM_EXEC) == 0){
		crlf_cursor();
		print_str((uint8_t *)"The file doesn't has execute permission.", 255, 50, 50, 255);

		pmm_free_block(page_phys);

		return NULL;
	}

	if(inode.size < sizeof(sexy_header_t)){
		crlf_cursor();
		print_str((uint8_t *)"Mm... here don't fit a sexy header.", 255, 50, 50, 255);

		pmm_free_block(page_phys);

		return NULL;
	}

	uint32_t file_size = inode.size;

	pmm_free_block(page_phys);

	uint8_t *file_buf = kmalloc(file_size);

	mik_read(id, file_buf, file_size);

	sexy_header_t *hdr = (sexy_header_t *)file_buf;

	if(hdr->magic != SEXY_MAGIC){
		crlf_cursor();
		print_str((uint8_t *)"The magic number doesn't coincide.", 255, 50, 50, 255);

		kfree(file_buf);

		return NULL;
	}

	uint32_t *proc_pd = vmm_create_address_space();
	if(!proc_pd){
		kfree(file_buf);
		return NULL;
	}

	uint32_t total = hdr->code_size + hdr->bss_size;
	uint32_t num_pages = (total + 0xFFF) / 0x1000;
	if(num_pages == 0) num_pages = 1;

	uint32_t copied = 0;
	for(uint32_t p = 0; p < num_pages; p++){
		uint32_t phys = pmm_alloc_block();
		if(!phys){
			vmm_destroy_address_space(proc_pd);
			kfree(file_buf);
			return NULL;
		}

		uint8_t *dest = (uint8_t *)phys;
		for(uint32_t b = 0; b < 4096; b++){
			dest[b] = 0;
		}

		if(copied < hdr->code_size){
			uint32_t chunk = hdr->code_size - copied;
			if(chunk > 4096) chunk = 4096;
			kmemcpy(dest, file_buf + sizeof(sexy_header_t) + copied, chunk);
			copied += chunk;
		}

		vmm_map_page_in_dir(proc_pd, USER_PROC_BASE + (p * 0x1000), phys, PTE_PRESENT | PTE_RW);
	}

	uint32_t entry = USER_PROC_BASE + hdr->entry_offset;
	kfree(file_buf);

	preempt_disable();

	task_t *proc = task_create((void (*)(int, char **))entry);
	if(!proc){
		preempt_enable();
		vmm_destroy_address_space(proc_pd);
		return NULL;
	}

	proc->page_dir = proc_pd;
	proc->heap_end = USER_PROC_BASE + (num_pages * 0x1000);

	task_setup_args(proc, args);

	preempt_enable();
	return proc;
}
