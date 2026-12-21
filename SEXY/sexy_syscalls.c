typedef struct {
    uint32_t edi, esi, ebp, esp, ebx, edx, ecx, eax;
} syscall_regs_t;

void syscall_handler(syscall_regs_t *regs){
	switch(regs->eax){
		case SYS_EXIT:
			task_exit();
			break;

		case SYS_CLEAR: // EBX = r | ECX = g | EDX = b | EDI = a
			video_set_double_buffer(true);

			clear_screen(regs->ebx & 0xFF, regs->ecx & 0xFF, regs->edx & 0xFF, regs->edi & 0xFF);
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

		case SYS_OPEN: // EBX = path | ECX = flags | EAX = return
			{
			if (!current_task) {
				regs->eax = -1;
				break;
			}

			const char *full_path = (const char *)regs->ebx;
			if(full_path == NULL || full_path[0] == 0x00){
				regs->eax = -1;
				break;
			}

			int id = -2;
			int slot = 0;

			char kpath[128];
			uint32_t k = 0;
			while (k < sizeof(kpath) - 1 && full_path[k] != '\0') {
			    kpath[k] = full_path[k];
			    k++;
			}
			kpath[k] = '\0';

			for(; slot < MAX_PROC_FDS; slot++){
				if(current_task->fd_table[slot].used == 0){
					uint32_t __eflags;
					__asm__ volatile("pushfl; popl %0" : "=r"(__eflags));
					int __had_if = (__eflags >> 9) & 1u;
					if (!__had_if) {
					    __asm__ volatile("sti");
					}

					id = mik_lookup_path(kpath);

					if (!__had_if) {
					    __asm__ volatile("cli");
					}

					break;
				}
			}

			if(id == -2){
				regs->eax = id;
				break;
			}

			if(id == -1 && (regs->ecx & O_CREAT)){
				int barrita_final = -1;
				uint16_t i = 0;

				while(kpath[i] != 0x00){
					if(kpath[i] == '/'){
						barrita_final = i;
					}
					i++;
				}

				if(barrita_final == -1){
					mik_create(current_dir_inode, kpath, MIK_TYPE_FILE, MIK_PERM_READ | MIK_PERM_WRITE);
				} else {
					uint8_t name_i = 0;
					char name[29];
					const char *name_ptr = kpath + barrita_final + 1;

					while(name_ptr[name_i] != 0x00){
						if(name_i >= 28){
							regs->eax = -3;
							break;
						}
						name[name_i] = name_ptr[name_i];
						name_i++;
					}
					if(name_i >= 28) break;
					name[name_i] = 0x00;

					int parent_inode = current_dir_inode;

					if(barrita_final == 0){
						parent_inode = 0;
					} else {
						if(barrita_final >= 512){
							regs->eax = -4;
							break;
						}
						char dir_path[512];
						for(int p = 0; p < barrita_final; p++){
							dir_path[p] = kpath[p];
						}
						dir_path[barrita_final] = 0x00;

						parent_inode = mik_lookup_path(dir_path);
					}

					if(parent_inode < 0){
						regs->eax = -1;
						break;
					}

					mik_create(parent_inode, name, MIK_TYPE_FILE, MIK_PERM_READ | MIK_PERM_WRITE);
				}

				id = mik_lookup_path(kpath);
			}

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
			if (!current_task || (int)regs->ebx < 0 || regs->ebx >= MAX_PROC_FDS || current_task->fd_table[regs->ebx].used != 1){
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
				vmm_map_page(page_phys, page_phys, PTE_PRESENT | PTE_RW);

				break;
			}

			uint32_t avail = inode.size - f->offset;
			uint32_t to_read = (regs->edx < avail) ? regs->edx : avail;

			uint8_t *tmp = kmalloc(inode.size);

			mik_read(f->inode_id, tmp, inode.size);

			kmemcpy((void *)regs->ecx, tmp + f->offset, to_read);
			kfree(tmp);

			f->offset += to_read;
			regs->eax = to_read;

			pmm_free_block(page_phys);
			vmm_map_page(page_phys, page_phys, PTE_PRESENT | PTE_RW);
			}

			break;

		case SYS_WRITE: // EBX = fd | ECX = buf | EDX = count | EAX = return
			{
			if (!current_task || (int)regs->ebx < 0 || regs->ebx >= MAX_PROC_FDS || current_task->fd_table[regs->ebx].used != 1){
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

			uint32_t __eflags;
			__asm__ volatile("pushfl; popl %0" : "=r"(__eflags));
			int __had_if = (__eflags >> 9) & 1u;
			if (!__had_if) {
			    __asm__ volatile("sti");
			}

			if(f->offset == 0){
				int w = mik_write(f->inode_id, (const void *)regs->ecx, regs->edx);
				f->offset += w;
				regs->eax = w;

				if (!__had_if) {
				    __asm__ volatile("cli");
				}

				break;
			}

			uint32_t page_phys = pmm_alloc_block();
			vmm_map_page(page_phys, page_phys, PTE_PCD | PTE_PRESENT | PTE_RW);

			mik_inode_t inode;
			mik_read_inode(f->inode_id, &inode, (uint8_t *)page_phys);

			pmm_free_block(page_phys);
			vmm_map_page(page_phys, page_phys, PTE_PRESENT | PTE_RW);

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

			kmemcpy(tmp + f->offset, (void *)regs->ecx, regs->edx);

			int w = mik_write(f->inode_id, tmp, new_size);
			kfree(tmp);

			if(w < 0){
				regs->eax = -4;

				if (!__had_if) {
				    __asm__ volatile("cli");
				}

				break;
			}

			f->offset += regs->edx;
			regs->eax = regs->edx;

			if (!__had_if) {
			    __asm__ volatile("cli");
			}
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

		case SYS_SBRK: // EBX = increment | EAX = return
			{
			uint32_t old_end = current_task->heap_end;

			if(regs->ebx == 0){
				regs->eax = old_end;
				break;
			}

			uint32_t new_end = old_end + regs->ebx;

			uint32_t page_start = (old_end + 0xFFF) & ~0xFFF;
			uint32_t page_end   = (new_end + 0xFFF) & ~0xFFF;

			bool failed = false;
			uint32_t mapped_end = page_start;

			for(uint32_t virt = page_start; virt < page_end; virt += 0x1000){
				uint32_t page_phys = pmm_alloc_block();
				if(!page_phys){
					failed = true;
					break;
				}

				uint8_t *buf = (uint8_t *)page_phys;
				for(uint32_t b = 0; b < 4096; b++){
					buf[b] = 0;
				}

				vmm_map_page_in_dir(current_task->page_dir, virt, page_phys, PTE_PRESENT | PTE_RW);
				mapped_end = virt + 0x1000;
			}

			if (failed) {
			    uint32_t *pd = current_task->page_dir ? current_task->page_dir : page_directory;
			    for (uint32_t v = page_start; v < mapped_end; v += 0x1000) {
			        uint32_t pd_idx = v >> 22;
			        uint32_t pt_idx = (v >> 12) & 0x3FF;

			        if (!(pd[pd_idx] & PTE_PRESENT)) {
			            continue;
			        }

			        uint32_t *pt = (uint32_t *)(pd[pd_idx] & 0xFFFFF000);
			        if (pt[pt_idx] & PTE_PRESENT) {
			            uint32_t prev_phys = pt[pt_idx] & 0xFFFFF000;
			            pt[pt_idx] = 0;
			            __asm__ volatile("invlpg (%0)" : : "r"(v) : "memory");
			            if (prev_phys) {
			                pmm_free_block(prev_phys);
			            }
			        }
			    }
			    regs->eax = 0;
			}

			uint32_t cr3;
			__asm__ volatile("mov %%cr3, %0" : "=r"(cr3));
			__asm__ volatile("mov %0, %%cr3" :: "r"(cr3) : "memory");

			current_task->heap_end = new_end;
			regs->eax = old_end;
			}

			break;

		case SYS_FLIP:
			video_set_double_buffer(true);
			video_flip();
			break;

		default:
			break;
	}
}
