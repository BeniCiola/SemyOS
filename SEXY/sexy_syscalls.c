typedef struct {
    uint32_t edi, esi, ebp, esp, ebx, edx, ecx, eax;
} syscall_regs_t;

void syscall_handler(syscall_regs_t *regs){
	switch(regs->eax){
		case SYS_EXIT:
			task_exit();
			break;


		case SYS_CLEAR: // EBX = r | ECX = g | EDX = b | EDI = a
			clear_screen(regs->ebx & 0xFF, regs->ecx & 0xFF, regs->edx & 0xFF, regs->edi & 0xFF);
			break;

		case SYS_PUTPIXEL: // EBX = r | ECX = g | EDX = b | EDI = a
			put_pixel(regs->ebx & 0xFF, regs->ecx & 0xFF, regs->edx & 0xFF, regs->edi & 0xFF);
			break;

		case SYS_PRINT: // EBX = str
			print_str((uint8_t *)regs->ebx, 255, 255, 255, 255);
			break;

		case SYS_SETCURSOR: // EBX = posx | EDX = posy
			print_posx = regs->ebx;
			print_posy = regs->edx;
			break;


		case SYS_GETKEY: // EAX = return
		    while (kbd_ring_buffer_is_empty(&kbd_buffer)) {
		        __asm__ volatile("sti; hlt");
		    }
		    regs->eax = kbd_ring_buffer_pop(&kbd_buffer);
		    break;


		case SYS_OPEN: // EBX = name | ECX = flags | EAX = return
			{
			int id = -2;
			int slot = 0;

			for(; slot < MAX_PROC_FDS; slot++){
				if(current_task->fd_table[slot].used == 0){
					id = mik_lookup(current_dir_inode, (const char *)regs->ebx);
					break;
				}
			}

			if(id == -2){
				regs->eax = id;
				break;
			}

			if(id == -1 && (regs->ecx & O_CREAT)){
				mik_create(current_dir_inode, (const char *)regs->ebx, MIK_TYPE_FILE, MIK_PERM_READ | MIK_PERM_WRITE);
			}

			id = mik_lookup(current_dir_inode, (const char *)regs->ebx);

			if(id < 0){
				regs->eax = id;
				break;
			}

			current_task->fd_table[slot].used = 1;
			current_task->fd_table[slot].inode_id = id;
			current_task->fd_table[slot].offset = 0;
			current_task->fd_table[slot].flags = regs->ecx;

			regs->eax = slot;
			}

			break;

		case SYS_READ: // EBX = fd | ECX = buf | EDX = count | EAX = return
			{
			if((int)regs->ebx < 0 || regs->ebx >= MAX_PROC_FDS || current_task->fd_table[regs->ebx].used != 1){
				regs->eax = -1;
				break;
			}
			if(regs->ecx < 0x00100000){
				regs->eax = -2;
				break;
			}

			file_descriptor_t *f = &current_task->fd_table[regs->ebx];

			uint32_t page_phys = pmm_alloc_block();
			vmm_map_page(page_phys, page_phys, PTE_PCD | PTE_PRESENT | PTE_RW);
			uint8_t *buf = (uint8_t *)page_phys;

			mik_inode_t inode;
			mik_read_inode(f->inode_id, &inode, buf);

			if(f->offset >= inode.size){
				regs->eax = 0;

				pmm_free_block(page_phys);

				break;
			}

			uint32_t avail = inode.size - f->offset;
			uint32_t to_read = (regs->edx < avail) ? regs->edx : avail;

			uint8_t *tmp = kmalloc(inode.size);

			mik_read(f->inode_id, tmp, inode.size);

			memcpy((void *)regs->ecx, tmp + f->offset, to_read);
			kfree(tmp);

			f->offset += to_read;
			regs->eax = to_read;

			pmm_free_block(page_phys);
			}

			break;

		case SYS_WRITE: // EBX = fd | ECX = buf | EDX = count | EAX = return
			{
			if((int)regs->ebx < 0 || regs->ebx >= MAX_PROC_FDS || current_task->fd_table[regs->ebx].used != 1){
				regs->eax = -1;
				break;
			}
			if(regs->ecx < 0x00100000){
				regs->eax = -2;
				break;
			}

			file_descriptor_t *f = &current_task->fd_table[regs->ebx];

			if((f->flags & (O_WRONLY | O_RDWR)) == 0){
				regs->eax = -3;
				break;
			}

			if(f->offset == 0){
				int w = mik_write(f->inode_id, (const void *)regs->ecx, regs->edx);
				f->offset += w;
				regs->eax = w;
				break;
			}

			uint32_t page_phys = pmm_alloc_block();
			vmm_map_page(page_phys, page_phys, PTE_PCD | PTE_PRESENT | PTE_RW);

			mik_inode_t inode;
			mik_read_inode(f->inode_id, &inode, (uint8_t *)page_phys);

			pmm_free_block(page_phys);

			uint32_t new_size = f->offset + regs->edx;
			if(inode.size > new_size){
				new_size = inode.size;
			}

			uint8_t *tmp = kmalloc(new_size);
			for(uint32_t i = 0; i < new_size; i++){
				tmp[i] = 0;
			}

			if(inode.size > 0){
				mik_read(f->inode_id, tmp, inode.size);
			}

			memcpy(tmp + f->offset, (void *)regs->ecx, regs->edx);

			int w = mik_write(f->inode_id, tmp, new_size);
			kfree(tmp);

			if(w < 0){
				regs->eax = -4;
				break;
			}

			f->offset += regs->edx;
			regs->eax = regs->edx;
			}

			break;

		case SYS_CLOSE: // EBX = fd | EAX = return
			if((int)regs->ebx < 0 || regs->ebx >= MAX_PROC_FDS || !current_task->fd_table[regs->ebx].used){
				regs->eax = -1;
				break;
			}

			current_task->fd_table[regs->ebx].used = 0;

			regs->eax = 0;

			break;


		default:
			break;
	}
}
