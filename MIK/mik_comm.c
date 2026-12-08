int mik_alloc_cluster(void){
	uint32_t page_phys = pmm_alloc_block();
	vmm_map_page(page_phys, page_phys, PTE_PCD | PTE_PRESENT | PTE_RW);
	uint8_t *buf = (uint8_t *)page_phys;

	mik_read_block(mik_sb->bitmap_start, buf);

	for(uint16_t byte_i = 0; byte_i <= 4095; byte_i++){
		for(uint8_t bit = 0; bit <= 7; bit++){
			if ((buf[byte_i] & (1 << bit)) == 0){
				buf[byte_i] |= (1 << bit);
				mik_write_block(mik_sb->bitmap_start, buf);

				uint32_t cluster_num = (byte_i * 8) + bit;

				for (uint16_t i = 0; i <= 4095; i++) {
    				buf[i] = 0;
				}

				mik_cluster_t *c = (mik_cluster_t *)buf;
				c->next_cluster = MIK_CLUSTER_EOF;

				mik_write_block(cluster_num, buf);

				pmm_free_block(page_phys);

				return cluster_num;
			}
		}
	}

	pmm_free_block(page_phys);

	return -1;
}

int mik_alloc_inode(void){
	uint32_t page_phys = pmm_alloc_block();
	vmm_map_page(page_phys, page_phys, PTE_PCD | PTE_PRESENT | PTE_RW);
	uint8_t *buf = (uint8_t *)page_phys;

	mik_inode_t inode;

	for(uint32_t i = 1; i < mik_sb->inode_count; i++){
		mik_read_inode(i, &inode, buf);

		if (inode.type == MIK_TYPE_FREE) {
			pmm_free_block(page_phys);
			return i;
		}
	}

	pmm_free_block(page_phys);
	return -1;
}

int mik_lookup(uint32_t dir_inode_id, const char *name){
	uint32_t page_phys = pmm_alloc_block();
	vmm_map_page(page_phys, page_phys, PTE_PCD | PTE_PRESENT | PTE_RW);
	uint8_t *buf = (uint8_t *)page_phys;

	mik_inode_t inode;
	mik_read_inode(dir_inode_id, &inode, buf);

	if(inode.type != MIK_TYPE_DIR){
		pmm_free_block(page_phys);
		return -1;
	}

	uint32_t curr_cluster = inode.first_cluster;

	while(curr_cluster != MIK_CLUSTER_EOF){
		mik_read_block(curr_cluster, buf);

		mik_cluster_t *c = (mik_cluster_t *)buf;
		mik_dirent_t *entries = (mik_dirent_t *)c->data;

		for (uint32_t i = 0; i < 127; i++){
			if(entries[i].inode_id != 0){
				if(strcmp(entries[i].name, name)){
					uint32_t found = entries[i].inode_id;
					pmm_free_block(page_phys);
					return found;
				}
			}
		}
		curr_cluster = c->next_cluster;
	}
	pmm_free_block(page_phys);
	return -1;
}


int mik_lookup_path(const char *path){
	if(path == NULL || path[0] == 0x00) return -1;

	int curr_inode = current_dir_inode;
	uint32_t i = 0;

	if(path[0] == '/'){
		curr_inode = 0;
		i = 1;
	}

	char part[29];

	while(path[i] != 0x00){
		while(path[i] == '/') i++;
		if(path[i] == 0x00) break;

		uint8_t part_i = 0;
		while(path[i] != '/' && path[i] != 0x00){
			if(part_i >= 28) return -1;
			part[part_i++] = path[i++];
		}
		part[part_i] = 0x00;

			if(strcmp(part, ".")){
			continue;
		}
		if(strcmp(part, "..")){
			uint32_t page_phys = pmm_alloc_block();
			vmm_map_page(page_phys, page_phys, PTE_PCD | PTE_PRESENT | PTE_RW);

			mik_inode_t tmp_in;
			mik_read_inode(curr_inode, &tmp_in, (uint8_t *)page_phys);
			curr_inode = tmp_in.parent_inode;

			pmm_free_block(page_phys);
			continue;
		}


		curr_inode = mik_lookup(curr_inode, part);
		if(curr_inode < 0) return -1;
	}

	return curr_inode;
}

int mik_create(uint32_t parent_inode_id, const char *name, uint8_t type, uint8_t perms){
	if(strsize(name) > 28) return -2;

	if(mik_lookup(parent_inode_id, name) != -1) return -3;

	int new_inode = mik_alloc_inode();
	if(new_inode == -1) return -4;

	int new_cluster = mik_alloc_cluster();
	if(new_cluster == -1) return -4;

	uint32_t page_phys = pmm_alloc_block();
	vmm_map_page(page_phys, page_phys, PTE_PCD | PTE_PRESENT | PTE_RW);
	uint8_t *buf = (uint8_t *)page_phys;

	mik_inode_t inode;
	mik_read_inode(new_inode, &inode, buf);

	inode.type = type;
	inode.perms = perms;
	inode.links = 1;
	inode.size = 0;
	inode.first_cluster = new_cluster;
	inode.parent_inode = parent_inode_id;

	mik_write_inode(new_inode, &inode, buf);

	mik_read_inode(parent_inode_id, &inode, buf);

	uint32_t curr_cluster = inode.first_cluster;

	while(curr_cluster != MIK_CLUSTER_EOF){
		mik_read_block(curr_cluster, buf);

		mik_cluster_t *c = (mik_cluster_t *)buf;
		mik_dirent_t *entries = (mik_dirent_t *)c->data;

		for(uint32_t i = 0; i < 127; i++){
			if(entries[i].inode_id == 0){
				entries[i].inode_id = new_inode;

				uint32_t len = strsize(name);
				for (uint32_t k = 0; k < 28; k++) {
    				entries[i].name[k] = (k < len) ? name[k] : 0;
				}

				mik_write_block(curr_cluster, buf);

				mik_read_inode(parent_inode_id, &inode, buf);

				inode.size += sizeof(mik_dirent_t);
				mik_write_inode(parent_inode_id, &inode, buf);

				pmm_free_block(page_phys);

				return 1;
			}
		}
		curr_cluster = c->next_cluster;
	}

	pmm_free_block(page_phys);

	return -1;
}


int mik_chmod(uint32_t inode_id, int mode, bool change){
	uint32_t page_phys = pmm_alloc_block();
	vmm_map_page(page_phys, page_phys, PTE_PCD | PTE_PRESENT | PTE_RW);
	uint8_t *buf = (uint8_t *)page_phys;

	mik_inode_t inode;
	mik_read_inode(inode_id, &inode, buf);

	if(inode.type != MIK_TYPE_FILE){
		pmm_free_block(page_phys);
		return -1;
	}

	if(change){
		switch(mode){
			case 1:
				inode.perms |= MIK_PERM_EXEC;
				break;

			case 2:
				inode.perms |= MIK_PERM_WRITE;
				break;

			case 3:
				inode.perms |= MIK_PERM_READ;
				break;

			default:
				pmm_free_block(page_phys);
				return -2;
		}
	} else {
		switch(mode){
			case 1:
				inode.perms &= ~MIK_PERM_EXEC;
				break;

			case 2:
				inode.perms &= ~MIK_PERM_WRITE;
				break;

			case 3:
				inode.perms &= ~MIK_PERM_READ;
				break;

			default:
				pmm_free_block(page_phys);
				return -2;
		}

	}

	mik_write_inode(inode_id, &inode, buf);
	pmm_free_block(page_phys);

	return 1;
}


void mik_free_chain(uint32_t start_cluster){
	if(start_cluster == 0 || start_cluster == MIK_CLUSTER_EOF){
		return;
	}

	uint32_t page_phys = pmm_alloc_block();
	vmm_map_page(page_phys, page_phys, PTE_PCD | PTE_PRESENT | PTE_RW);
	uint8_t *buf = (uint8_t *)page_phys;

	uint32_t curr_cluster = start_cluster;

	while(curr_cluster != MIK_CLUSTER_EOF && curr_cluster != 0){
		mik_read_block(curr_cluster, buf);

		mik_cluster_t *c = (mik_cluster_t *)buf;
		uint32_t next = c->next_cluster;

		mik_read_block(mik_sb->bitmap_start, buf);

		buf[curr_cluster / 8] &= ~(1 << (curr_cluster % 8));

		mik_write_block(mik_sb->bitmap_start, buf);

		curr_cluster = next;
	}

	pmm_free_block(page_phys);
}

int mik_delete(uint32_t parent_inode_id, const char *name, bool is_dir){
	int target = mik_lookup(parent_inode_id, name);

	if(target == 0){
		return -1;
	} else if(target < 0){
		return -2;
	}

	uint32_t page_phys = pmm_alloc_block();
	vmm_map_page(page_phys, page_phys, PTE_PCD | PTE_PRESENT | PTE_RW);
	uint8_t *buf = (uint8_t *)page_phys;

	mik_inode_t inode;
	mik_read_inode(target, &inode, buf);

	uint8_t expected_type = is_dir ? MIK_TYPE_DIR : MIK_TYPE_FILE;

	if(inode.type != expected_type){
		pmm_free_block(page_phys);
		return -3;
	}

	uint32_t target_cluster = inode.first_cluster;

	uint32_t curr_cluster;

	if(is_dir){
		curr_cluster = inode.first_cluster;

		while(curr_cluster != MIK_CLUSTER_EOF){
			mik_read_block(curr_cluster, buf);

			mik_cluster_t *c = (mik_cluster_t *)buf;
			mik_dirent_t *entries = (mik_dirent_t *)c->data;

			for(uint32_t i = 0; i < 127; i++){
				if(entries[i].inode_id != 0){
					pmm_free_block(page_phys);

					return -4;
				}
			}
			curr_cluster = c->next_cluster;
		}
	}

	mik_read_inode(parent_inode_id, &inode, buf);

	curr_cluster = inode.first_cluster;

	bool removed = false;

	while(curr_cluster != MIK_CLUSTER_EOF && !removed){
		mik_read_block(curr_cluster, buf);

		mik_cluster_t *c = (mik_cluster_t *)buf;
		mik_dirent_t *entries = (mik_dirent_t *)c->data;

		for(uint32_t i = 0; i < 127; i++){
			if(entries[i].inode_id == (uint32_t)target){
				entries[i].inode_id = 0;
				for(uint32_t k = 0; k < 28; k++) entries[i].name[k] = 0;

				mik_write_block(curr_cluster, buf);

				removed = true;
				break;
			}
		}
		curr_cluster = c->next_cluster;
	}

	mik_free_chain(target_cluster);

	mik_read_inode(target, &inode, buf);

	inode.type = MIK_TYPE_FREE;
	inode.size = 0;
	inode.first_cluster = 0;
	inode.links = 0;

	mik_write_inode(target, &inode, buf);
	mik_read_inode(parent_inode_id, &inode, buf);

	inode.size -= sizeof(mik_dirent_t);

	mik_write_inode(parent_inode_id, &inode, buf);

	pmm_free_block(page_phys);

	return 1;
}
