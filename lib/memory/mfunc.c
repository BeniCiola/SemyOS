uint32_t current_heap_virtual_end = 0x00500000;

void* kmalloc(size_t size){
	if(size == 0) return NULL;

	BlockHeader* current = heap_start;
	BlockHeader* last = NULL;

	while(current != NULL){
		if(current->is_free && current->size >= size){
			current->is_free = 0;
			return (void*)(current + 1);
		}
		last = current;
		current = current->next;
	}

	size_t needed_space = size + sizeof(BlockHeader);
	uint32_t pages_needed = (needed_space + PAGE_SIZE - 1) / PAGE_SIZE;

	BlockHeader* new_block;

	if(last == NULL){
		new_block = (BlockHeader*)current_heap_virtual_end;
		heap_start = new_block;
	} else {
		new_block = (BlockHeader*)((char*)last + sizeof(BlockHeader) + last->size);
	}

	uint32_t mapped_start = current_heap_virtual_end;
	bool alloc_failed = false;

	for(uint32_t p = 0; p < pages_needed; p++){
		uint32_t virt_addr = ((uint32_t)new_block + (p * PAGE_SIZE)) & ~0xFFF;

		uint32_t pd_idx = virt_addr >> 22;
		uint32_t pt_idx = (virt_addr >> 12) & 0x3FF;
		bool already_mapped = false;

		if(page_directory[pd_idx] & PTE_PRESENT){
			uint32_t *pt = (uint32_t *)(page_directory[pd_idx] & 0xFFFFF000);
			if(pt[pt_idx] & PTE_PRESENT){
				already_mapped = true;
			}
		}

		if(!already_mapped){
			uint32_t phys_frame = pmm_alloc_block();
			if(!phys_frame){
				alloc_failed = true;
				break;
			}
			vmm_map_page(virt_addr, phys_frame, PTE_PRESENT | PTE_RW);
			if(virt_addr + PAGE_SIZE > current_heap_virtual_end){
				current_heap_virtual_end = virt_addr + PAGE_SIZE;
			}
		} else if(virt_addr + PAGE_SIZE > current_heap_virtual_end){
			current_heap_virtual_end = virt_addr + PAGE_SIZE;
		}
	}

	if(alloc_failed){
		for(uint32_t v = mapped_start; v < current_heap_virtual_end; v += PAGE_SIZE){
			uint32_t pd_idx = v >> 22;
			uint32_t pt_idx = (v >> 12) & 0x3FF;
			uint32_t *pt = (uint32_t *)(page_directory[pd_idx] & 0xFFFFF000);
			uint32_t phys_to_free = pt[pt_idx] & 0xFFFFF000;

			if(phys_to_free){
				pmm_free_block(phys_to_free);
			}
		}
		current_heap_virtual_end = mapped_start;
		return NULL;
	}
	new_block->size = size;
	new_block->is_free = 0;
	new_block->next = NULL;

	if(last != NULL){
		last->next = new_block;
	}

	return (void*)(new_block + 1);
}

void kfree(void* ptr){
    if(ptr == NULL) return;

    BlockHeader* block = ((BlockHeader*)ptr) - 1;
    block->is_free = 1;
}

void* kmemcpy(void *dest, const void *src, size_t n){
	uint8_t *d = (uint8_t *)dest;
	const uint8_t *s = (const uint8_t *)src;

	while(n >= 4){
		*(uint32_t *)d = *(const uint32_t *)s;
		d += 4; s += 4; n -= 4;
	}

	while(n > 0){
		*d++ = *s++; n--;
	}

	return dest;
}

void* krealloc(void *ptr, size_t new_size){
	if(ptr == NULL) return kmalloc(new_size);

	if(new_size == 0){
		kfree(ptr);
		return NULL;
	}

	BlockHeader* block = ((BlockHeader*)ptr) - 1;
	if(block->size >= new_size) return ptr;

	void *new_ptr = kmalloc(new_size);
	if(new_ptr == NULL) return NULL;

	kmemcpy(new_ptr, ptr, block->size);
	kfree(ptr);

	return new_ptr;
}

void* memset(void *dest, int val, size_t n){
	uint8_t *d = (uint8_t *)dest;
	uint8_t byte = (uint8_t)val;
	uint32_t word = byte | (byte << 8) | (byte << 16) | (byte << 24);

	while(n >= 4){
		*(uint32_t *)d = word;
		d += 4; n -= 4;
	}

	while(n > 0){
		*d++ = byte; n--;
	}

	return dest;
}
