static void mik_free_page(uint32_t page_phys) {
	if (page_phys) {
		pmm_free_block(page_phys);
	}
}

static uint8_t *mik_alloc_scratch(uint32_t *out_phys) {
	*out_phys = 0;
	if (!mik_sb) return NULL;

	uint32_t page_phys = pmm_alloc_block();
	if (!page_phys) return NULL;

	vmm_map_page(page_phys, page_phys, PTE_PCD | PTE_PRESENT | PTE_RW);
	*out_phys = page_phys;
	return (uint8_t *)(uintptr_t)page_phys;
}

int mik_alloc_cluster(void) {
	uint32_t page_phys = 0;
	uint8_t *buf = mik_alloc_scratch(&page_phys);
	if (!buf) return -1;

	mik_read_block(mik_sb->bitmap_start, buf);

	for (uint32_t byte_i = 0; byte_i < 4096u; byte_i++) {
		for (uint8_t bit = 0; bit < 8u; bit++) {
			if ((buf[byte_i] & (1u << bit)) == 0) {
				buf[byte_i] |= (1u << bit);
				mik_write_block(mik_sb->bitmap_start, buf);

				uint32_t cluster_num = (byte_i * 8u) + bit;

				for (uint32_t i = 0; i < 4096u; i++) {
					buf[i] = 0;
				}

				mik_cluster_t *c = (mik_cluster_t *)buf;
				c->next_cluster = MIK_CLUSTER_EOF;

				mik_write_block(cluster_num, buf);

				mik_free_page(page_phys);
				return (int)cluster_num;
			}
		}
	}

	mik_free_page(page_phys);
	return -1;
}

int mik_alloc_inode(void) {
	uint32_t page_phys = 0;
	uint8_t *buf = mik_alloc_scratch(&page_phys);
	if (!buf) return -1;

	mik_inode_t inode;
	int found = -1;

	for (uint32_t i = 1; i < mik_sb->inode_count; i++) {
		mik_read_inode(i, &inode, buf);
		if (inode.type == MIK_TYPE_FREE) {
			found = (int)i;
			break;
		}
	}

	mik_free_page(page_phys);
	return found;
}

int mik_lookup(uint32_t dir_inode_id, const char *name) {
    if (!name || name[0] == '\0' || !mik_sb) return -1;

    uint32_t page_phys = 0;

    uint8_t *buf = mik_alloc_scratch(&page_phys);
    if (!buf) return -1;

    int found_inode = -1;

    mik_inode_t inode;
    mik_read_inode(dir_inode_id, &inode, buf);

	if (inode.type != MIK_TYPE_DIR) {
        goto out_free;
    }

    uint32_t curr_cluster = inode.first_cluster;

    while (curr_cluster != MIK_CLUSTER_EOF && curr_cluster != 0) {
        mik_read_block(curr_cluster, buf);

        mik_cluster_t *c = (mik_cluster_t *)buf;
        mik_dirent_t *entries = (mik_dirent_t *)c->data;

        for (uint32_t i = 0; i < 127u; i++) {
            if (entries[i].inode_id != 0 && strcmp(entries[i].name, name)) {
                found_inode = (int)entries[i].inode_id;
                goto out_free;
            }
        }

        uint32_t next = c->next_cluster;
        if (next == curr_cluster) break;
        curr_cluster = next;
    }

out_free:
    mik_free_page(page_phys);

    return found_inode;
}

int mik_lookup_path(const char *path) {
	if (!path || path[0] == '\0' || !mik_sb) return -1;

	int curr_inode = current_dir_inode;
	uint32_t i = 0;

	if (path[0] == '/') {
		curr_inode = 0;
		i = 1;
	}

	char part[29];

	while (path[i] != '\0') {
		while (path[i] == '/') i++;
		if (path[i] == '\0') break;

		uint8_t part_i = 0;
		while (path[i] != '/' && path[i] != '\0') {
			if (part_i >= 28u) return -1;
			part[part_i++] = path[i++];
		}
		part[part_i] = '\0';

		if (strcmp(part, ".")) {
			continue;
		}
		if (strcmp(part, "..")) {
			uint32_t page_phys = 0;
			uint8_t *buf = mik_alloc_scratch(&page_phys);
			if (!buf) return -1;

			mik_inode_t tmp_in;
			mik_read_inode((uint32_t)curr_inode, &tmp_in, buf);
			curr_inode = (int)tmp_in.parent_inode;

			mik_free_page(page_phys);
			continue;
		}

		curr_inode = mik_lookup((uint32_t)curr_inode, part);
		if (curr_inode < 0) return -1;
	}

	return curr_inode;
}

int mik_create(uint32_t parent_inode_id, const char *name, uint8_t type, uint8_t perms) {

	if (!name || !mik_sb || strsize(name) > 28u) return -2;

	if (mik_lookup(parent_inode_id, name) != -1) return -3;

	int new_inode = mik_alloc_inode();
	if (new_inode == -1) return -4;

	int new_cluster = mik_alloc_cluster();
	if (new_cluster == -1) return -4;

	uint32_t page_phys = 0;
	uint8_t *buf = mik_alloc_scratch(&page_phys);
	if (!buf) return -1;

	int result = -1;
	mik_inode_t inode;

	mik_read_inode((uint32_t)new_inode, &inode, buf);
	inode.type = type;
	inode.perms = perms;
	inode.links = 1;
	inode.size = 0;
	inode.first_cluster = (uint32_t)new_cluster;
	inode.parent_inode = parent_inode_id;

	mik_write_inode((uint32_t)new_inode, &inode, buf);

	mik_read_inode(parent_inode_id, &inode, buf);
	uint32_t curr_cluster = inode.first_cluster;

	while (curr_cluster != MIK_CLUSTER_EOF && curr_cluster != 0) {
		mik_read_block(curr_cluster, buf);

		mik_cluster_t *c = (mik_cluster_t *)buf;
		mik_dirent_t *entries = (mik_dirent_t *)c->data;

		for (uint32_t i = 0; i < 127u; i++) {
			if (entries[i].inode_id == 0) {
				entries[i].inode_id = (uint32_t)new_inode;

				uint32_t len = strsize(name);
				for (uint32_t k = 0; k < 28u; k++) {
					entries[i].name[k] = (k < len) ? name[k] : 0;
				}

				mik_write_block(curr_cluster, buf);

				mik_read_inode(parent_inode_id, &inode, buf);
				inode.size += sizeof(mik_dirent_t);
				mik_write_inode(parent_inode_id, &inode, buf);

				result = 1;
				goto out_free;
			}
		}

		uint32_t next = c->next_cluster;
		if (next == curr_cluster) break;
		curr_cluster = next;
	}

out_free:
	mik_free_page(page_phys);
	return result;
}

int mik_chmod(uint32_t inode_id, int mode, bool change) {
	uint32_t page_phys = 0;
	uint8_t *buf = mik_alloc_scratch(&page_phys);
	if (!buf) return -1;

	int result = 1;
	mik_inode_t inode;
	mik_read_inode(inode_id, &inode, buf);

	if (inode.type != MIK_TYPE_FILE) {
		result = -1;
		goto out_free;
	}

	if (change) {
		switch (mode) {
			case 1: inode.perms |= MIK_PERM_EXEC;  break;
			case 2: inode.perms |= MIK_PERM_WRITE; break;
			case 3: inode.perms |= MIK_PERM_READ;  break;
			default: result = -2; goto out_free;
		}
	} else {
		switch (mode) {
			case 1: inode.perms &= ~MIK_PERM_EXEC;  break;
			case 2: inode.perms &= ~MIK_PERM_WRITE; break;
			case 3: inode.perms &= ~MIK_PERM_READ;  break;
			default: result = -2; goto out_free;
		}
	}

	mik_write_inode(inode_id, &inode, buf);

out_free:
	mik_free_page(page_phys);
	return result;
}

void mik_free_chain(uint32_t start_cluster) {
	if (start_cluster == 0 || start_cluster == MIK_CLUSTER_EOF || !mik_sb) {
		return;
	}

	uint32_t page_phys = 0;
	uint8_t *buf = mik_alloc_scratch(&page_phys);
	if (!buf) return;

	uint32_t curr_cluster = start_cluster;

	while (curr_cluster != MIK_CLUSTER_EOF && curr_cluster != 0) {
		mik_read_block(curr_cluster, buf);

		mik_cluster_t *c = (mik_cluster_t *)buf;
		uint32_t next = c->next_cluster;

		uint32_t byte_idx = curr_cluster / 8u;
		if (byte_idx < 4096u) {
			mik_read_block(mik_sb->bitmap_start, buf);
			buf[byte_idx] &= ~(1u << (curr_cluster % 8u));
			mik_write_block(mik_sb->bitmap_start, buf);
		}

		if (next == curr_cluster) break;
		curr_cluster = next;
	}

	mik_free_page(page_phys);
}

int mik_delete(uint32_t parent_inode_id, const char *name, bool is_dir) {
	int target = mik_lookup(parent_inode_id, name);
	if (target == 0) return -1;
	if (target < 0)  return -2;

	uint32_t page_phys = 0;
	uint8_t *buf = mik_alloc_scratch(&page_phys);
	if (!buf) return -1;

	int result = 1;
	mik_inode_t inode;
	mik_read_inode((uint32_t)target, &inode, buf);

	uint8_t expected_type = is_dir ? MIK_TYPE_DIR : MIK_TYPE_FILE;
	if (inode.type != expected_type) {
		result = -3;
		goto out_free;
	}

	uint32_t target_cluster = inode.first_cluster;

	if (is_dir) {
		uint32_t curr_cluster = inode.first_cluster;
		while (curr_cluster != MIK_CLUSTER_EOF && curr_cluster != 0) {
			mik_read_block(curr_cluster, buf);
			mik_cluster_t *c = (mik_cluster_t *)buf;
			mik_dirent_t *entries = (mik_dirent_t *)c->data;

			for (uint32_t i = 0; i < 127u; i++) {
				if (entries[i].inode_id != 0) {
					result = -4;
					goto out_free;
				}
			}

			uint32_t next = c->next_cluster;
			if (next == curr_cluster) break;
			curr_cluster = next;
		}
	}

	mik_read_inode(parent_inode_id, &inode, buf);
	uint32_t curr_cluster = inode.first_cluster;
	bool removed = false;

	while (curr_cluster != MIK_CLUSTER_EOF && curr_cluster != 0 && !removed) {
		mik_read_block(curr_cluster, buf);
		mik_cluster_t *c = (mik_cluster_t *)buf;
		mik_dirent_t *entries = (mik_dirent_t *)c->data;

		for (uint32_t i = 0; i < 127u; i++) {
			if (entries[i].inode_id == (uint32_t)target) {
				entries[i].inode_id = 0;
				for (uint32_t k = 0; k < 28u; k++) entries[i].name[k] = 0;
				mik_write_block(curr_cluster, buf);
				removed = true;
				break;
			}
		}

		uint32_t next = c->next_cluster;
		if (next == curr_cluster) break;
		curr_cluster = next;
	}

	mik_free_chain(target_cluster);

	mik_read_inode((uint32_t)target, &inode, buf);
	inode.type = MIK_TYPE_FREE;
	inode.size = 0;
	inode.first_cluster = 0;
	inode.links = 0;
	mik_write_inode((uint32_t)target, &inode, buf);

	mik_read_inode(parent_inode_id, &inode, buf);
	if (inode.size >= sizeof(mik_dirent_t)) {
		inode.size -= sizeof(mik_dirent_t);
	} else {
		inode.size = 0;
	}
	mik_write_inode(parent_inode_id, &inode, buf);

out_free:
	mik_free_page(page_phys);
	return result;
}
