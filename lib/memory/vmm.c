#define PTE_USER 0x04
#define USER_PROC_BASE 0x40000000
#define USER_PD_START 256
#define USER_PD_END 512

__attribute__((aligned(4096))) uint32_t page_directory[1024];

void vmm_init(void) {
    for(int i = 0; i < 1024; i++) {
        page_directory[i] = 0x00000002;
    }

	for(uint32_t t = 0; t < 1024; t++){
		uint32_t pt_phys = pmm_alloc_block();
		uint32_t *page_table = (uint32_t *)pt_phys;

		for(int i = 0; i < 1024; i++){
			uint32_t phys_addr = (t * 0x400000) + (i * 0x1000);
			page_table[i] = phys_addr | PTE_PRESENT | PTE_RW;
		}

		page_directory[t] = pt_phys | PTE_PRESENT | PTE_RW;
	}

	__asm__ volatile("mov %0, %%cr3" : : "r"((uint32_t)page_directory));

	uint32_t cr0;

	__asm__ volatile("mov %%cr0, %0" : "=r"(cr0));
	cr0 |= (1 << 31);
	__asm__ volatile("mov %0, %%cr0" : : "r"(cr0));
}

void vmm_map_page(uint32_t virt, uint32_t phys, uint32_t flags){
	uint32_t pd_index = virt >> 22;
	uint32_t pt_index = (virt >> 12) & 0x03FF;

	uint32_t* page_table;

	if(!(page_directory[pd_index] & PTE_PRESENT)){
		uint32_t pt_phys = pmm_alloc_block();

		page_directory[pd_index] = pt_phys | PTE_PRESENT | PTE_RW | flags;

		page_table = (uint32_t*)pt_phys;

		for(int i = 0; i < 1024; i++){
			page_table[i] = 0;
		}
	} else {
		uint32_t pt_phys = page_directory[pd_index] & 0xFFFFF000;
		page_table = (uint32_t*)pt_phys;
	}

	page_table[pt_index] = (phys & 0xFFFFF000) | PTE_PRESENT | PTE_RW | flags;

	__asm__ volatile("invlpg (%0)" : : "r" (virt) : "memory");
}

uint32_t *vmm_create_address_space(void){
	uint32_t pd_phys = pmm_alloc_block();
	if(!pd_phys) return NULL;

	uint32_t *new_pd = (uint32_t *)pd_phys;

	for(uint32_t i = 0; i < 1024; i++){
		if(i >= USER_PD_START && i < USER_PD_END){
			new_pd[i] = 0x00000002;
		} else {
			new_pd[i] = page_directory[i];
		}
	}
	return new_pd;
}

void vmm_map_page_in_dir(uint32_t *pd, uint32_t virt, uint32_t phys, uint32_t flags){
	uint32_t pd_index = virt >> 22;
	uint32_t pt_index = (virt >> 12) & 0x03FF;

	uint32_t *page_table;

	if(!(pd[pd_index] & PTE_PRESENT)){
		uint32_t pt_phys = pmm_alloc_block();
		pd[pd_index] = pt_phys | PTE_PRESENT | PTE_RW | flags;
		page_table = (uint32_t *)pt_phys;

		for(uint16_t i = 0; i < 1024; i++){
			page_table[i] = 0;
		}
	} else {
		uint32_t pt_phys = pd[pd_index] & 0xFFFFF000;
		page_table = (uint32_t *)pt_phys;
	}

	page_table[pt_index] = (phys & 0xFFFFF000) | PTE_PRESENT | PTE_RW | flags;

	uint32_t cr3_val; __asm__ volatile("mov %%cr3, %0" : "=r"(cr3_val));
	if((uint32_t)pd == (cr3_val & 0xFFFFF000)){
		__asm__ volatile("invlpg (%0)" : : "r" (virt) : "memory");
	}
}

void vmm_destroy_address_space(uint32_t *pd){
	if(!pd || pd == page_directory) return;

	uint32_t cr3_val;
	__asm__ volatile("mov %%cr3, %0" : "=r"(cr3_val));
	int is_active_pd = ((uint32_t)pd == (cr3_val & 0xFFFFF000));

	for(int i = USER_PD_START; i < USER_PD_END; i++){
		if(pd[i] & PTE_PRESENT){
			uint32_t pt_phys = pd[i] & 0xFFFFF000;
			uint32_t *pt = (uint32_t *)pt_phys;

			for(int j = 0; j < 1024; j++){
				if(pt[j] & PTE_PRESENT){
				    uint32_t phys = pt[j] & 0xFFFFF000;
				    uint32_t virt = ((uint32_t)i << 22) | ((uint32_t)j << 12);

				    pt[j] = 0;

				    if(is_active_pd){
				        __asm__ volatile("invlpg (%0)" : : "r" (virt) : "memory");
				    }

				    pmm_free_block(phys);
				}
			}
			pd[i] = 0;

			pmm_free_block(pt_phys);
		}
	}
	for(int i = 0; i < 1024; i++){
	    pd[i] = 0;
	}

	pmm_free_block((uint32_t)pd);
}
