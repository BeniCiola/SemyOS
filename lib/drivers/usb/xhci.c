uint32_t pci_read_config(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset);
void pci_write_config(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset, uint32_t val);
uint32_t pmm_alloc_block(void);
void vmm_map_page(uint32_t virt, uint32_t phys, uint32_t flags);
void sleep_millis(uint32_t ms);
uint64_t timer_now_ms(void);
void crlf_cursor(void);

#define PTE_PRESENT 0x01
#define PTE_RW 0x02
#define PTE_CACHE_DISABLE 0x10

#define XHCI_MEM_BARRIER() __asm__ volatile("mfence" ::: "memory")

static inline void xhci_invlpg(uintptr_t addr) {
	__asm__ volatile("invlpg (%0)" :: "r"(addr) : "memory");
}

typedef volatile struct {
	uint8_t  caplength;
	uint8_t  rsv0;
	uint16_t hciversion;
	uint32_t hcsparams1;
	uint32_t hcsparams2;
	uint32_t hcsparams3;
	uint32_t hccparams1;
	uint32_t dboff;
	uint32_t rtsoff;
	uint32_t hccparams2;
} __attribute__((packed)) xhci_cap_regs_t;

typedef volatile struct {
	uint32_t usbcmd;
	uint32_t usbsts;
	uint32_t pagesize;
	uint32_t rsv0[2];
	uint32_t dnctrl;
	uint64_t crcr;
	uint32_t rsv1[4];
	uint64_t dcbaap;
	uint32_t config;
} __attribute__((packed)) xhci_op_regs_t;

typedef struct {
	uint8_t bus;
	uint8_t slot;
	uint8_t func;
	uint32_t mmio_phys;
	xhci_cap_regs_t *cap;
	xhci_op_regs_t  *op;
	uint8_t max_ports;
	uint8_t max_slots;
} xhci_controller_t;

xhci_controller_t xhci;
uint8_t driver_xhci = 0;

typedef struct {
	uint64_t parameter;
	uint32_t status;
	uint32_t control;
} __attribute__((packed)) xhci_trb_t;

typedef struct {
	uint64_t ring_segment_base;
	uint32_t ring_segment_size;
	uint32_t rsv0;
} __attribute__((packed)) xhci_erst_entry_t;

typedef volatile struct {
	uint32_t iman;
	uint32_t imod;
	uint32_t erstsz;
	uint32_t rsv0;
	uint64_t erstba;
	uint64_t erdp;
} __attribute__((packed)) xhci_interrupter_regs_t;

typedef volatile struct {
	uint32_t portsc;
	uint32_t portpmsc;
	uint32_t portli;
	uint32_t porthlpmc;
} __attribute__((packed)) xhci_port_regs_t;

typedef struct {
	uint32_t drop_flags;
	uint32_t add_flags;
	uint32_t rsv0[6];
} __attribute__((packed)) xhci_input_ctrl_ctx_t;

typedef struct {
	uint32_t field[8];
} __attribute__((packed)) xhci_slot_ctx_t;

typedef struct {
	uint32_t field[8];
} __attribute__((packed)) xhci_ep_ctx_t;

typedef struct __attribute__((packed)) {
	uint32_t dCBWSignature;
	uint32_t dCBWTag;
	uint32_t dCBWDataTransferLength;
	uint8_t  bmCBWFlags;
	uint8_t  bCBWLUN;
	uint8_t  bCBWCBLength;
	uint8_t  CBWCB[16];
} xhci_usb_cbw_t;

typedef struct __attribute__((packed)) {
	uint32_t dCSWSignature;
	uint32_t dCSWTag;
	uint32_t dCSWDataResidue;
	uint8_t  bCSWStatus;
} xhci_usb_csw_t;

typedef struct task task_t;
task_t *task_create(void (*entry)(int argc, char **argv));

uint64_t *dcbaa = NULL;
xhci_trb_t *cmd_ring = NULL;
uint32_t cmd_ring_idx = 0;
uint8_t cmd_ring_cycle = 1;

xhci_trb_t *event_ring = NULL;
uint32_t event_ring_idx = 0;
uint8_t event_ring_cycle = 1;

xhci_interrupter_regs_t *interrupter0 = NULL;
uint32_t *doorbells = NULL;

uint8_t msd_slot_id = 0;
static uint8_t  msd_port_num = 0;
static uint8_t  msd_speed = 3;
static uint8_t  msd_ready = 0;
static uint8_t  msd_bulk_in_ep = 1;
static uint8_t  msd_bulk_out_ep = 2;
static uint16_t msd_ep0_mps = 64;
static uint16_t msd_bulk_in_mps = 512;
static uint16_t msd_bulk_out_mps = 512;

static xhci_trb_t *ep0_ring = NULL;
static uint32_t ep0_ring_idx = 0;
static uint8_t ep0_ring_cycle = 1;

static xhci_trb_t *bulk_out_ring = NULL;
static uint32_t bulk_out_idx = 0;
static uint8_t bulk_out_cyc = 1;

static xhci_trb_t *bulk_in_ring = NULL;
static uint32_t bulk_in_idx = 0;
static uint8_t bulk_in_cyc = 1;

static volatile uint8_t *msd_dma_buf = NULL;
static volatile uint8_t *msd_cmd_dma = NULL;
static uint32_t msd_tag_seq = 1;

static volatile int xhci_msd_busy = 0;
static volatile int xhci_ev_lock = 0;

static inline void xhci_lock_ev(void) {
	while (__sync_lock_test_and_set(&xhci_ev_lock, 1)) {
		sleep_millis(1);
	}
}

static inline void xhci_unlock_ev(void) {
	__sync_lock_release(&xhci_ev_lock);
}

static void xhci_zero_page(uint32_t phys) {
	vmm_map_page(phys, phys, PTE_PRESENT | PTE_RW | PTE_CACHE_DISABLE);
	xhci_invlpg((uintptr_t)phys);
	uint32_t *p = (uint32_t *)(uintptr_t)phys;
	for (int i = 0; i < 1024; i++) p[i] = 0;
}

void xhci_ring_doorbell(uint8_t slot, uint8_t target) {
	if (doorbells) {
		XHCI_MEM_BARRIER();
		doorbells[slot] = (uint32_t)target;
	}
}

void xhci_send_command(uint64_t param, uint32_t status, uint32_t control) {
	cmd_ring[cmd_ring_idx].parameter = param;
	cmd_ring[cmd_ring_idx].status = status;
	XHCI_MEM_BARRIER();
	cmd_ring[cmd_ring_idx].control = (control & ~1u) | (cmd_ring_cycle & 1u);

	cmd_ring_idx++;
	if (cmd_ring_idx == 255) {
		cmd_ring[255].parameter = (uint64_t)(uintptr_t)cmd_ring;
		cmd_ring[255].status = 0;
		XHCI_MEM_BARRIER();
		cmd_ring[255].control = (6u << 10) | (1u << 1) | (cmd_ring_cycle & 1u);
		cmd_ring_idx = 0;
		cmd_ring_cycle ^= 1u;
	}

	xhci_ring_doorbell(0, 0);
}

int xhci_wait_event(xhci_trb_t *out_trb) {
	xhci_lock_ev();

	int timeout = 1500;
	while (timeout-- > 0) {
		volatile xhci_trb_t *ev = &event_ring[event_ring_idx];
		uint32_t ctrl = ev->control;
		XHCI_MEM_BARRIER();

		if ((ctrl & 1u) == (event_ring_cycle & 1u)) {
			xhci_trb_t tmp;
			tmp.parameter = ev->parameter;
			tmp.status    = ev->status;
			tmp.control   = ctrl;
			XHCI_MEM_BARRIER();

			if (out_trb) {
				*out_trb = tmp;
			}

			event_ring_idx++;
			if (event_ring_idx == 256) {
				event_ring_idx = 0;
				event_ring_cycle ^= 1u;
			}

			uint64_t next_erdp = (uint64_t)(uintptr_t)&event_ring[event_ring_idx];
			XHCI_MEM_BARRIER();
			interrupter0->erdp = next_erdp | (1u << 3);
			if (xhci.op && (xhci.op->usbsts & (1u << 3))) {
				xhci.op->usbsts = (1u << 3);
			}
			xhci_unlock_ev();
			return 1;
		}
		sleep_millis(1);
	}

	xhci_unlock_ev();
	return 0;
}

static int xhci_wait_cmd_ev(uint8_t expected_slot, uint8_t *out_cc) {
	for (int loops = 0; loops < 64; loops++) {
		xhci_trb_t ev;
		if (!xhci_wait_event(&ev)) return 0;
		uint8_t trb_type = (ev.control >> 10) & 0x3Fu;
		uint8_t ev_slot  = (ev.control >> 24) & 0xFFu;
		if (trb_type == 33u && (expected_slot == 0 || ev_slot == expected_slot)) {
			if (out_cc) *out_cc = (uint8_t)((ev.status >> 24) & 0xFFu);
			return 1;
		}
	}
	return 0;
}

static int xhci_wait_transfer(uint8_t slot_id, uint8_t dci, xhci_trb_t *out) {
	for (int loops = 0; loops < 128; loops++) {
		xhci_trb_t ev;
		if (!xhci_wait_event(&ev)) {
			return 0;
		}
		uint8_t trb_type = (ev.control >> 10) & 0x3F;
		uint8_t ev_slot = (ev.control >> 24) & 0xFF;
		uint8_t ev_ep = (ev.control >> 16) & 0x1F;
		if (trb_type == 32 && ev_slot == slot_id && (dci == 0 || ev_ep == dci)) {
			if (out) *out = ev;
			return 1;
		}
	}
	return 0;
}

static void xhci_tr_push(xhci_trb_t *ring, uint32_t *idx, uint8_t *cyc,
                         uint64_t param, uint32_t status, uint32_t control) {
	if (!ring || !idx || !cyc) return;
	uint32_t i = *idx;
	if (i >= 255u) i = 0;
	ring[i].parameter = param;
	ring[i].status = status;
	XHCI_MEM_BARRIER();
	ring[i].control = (control & ~1u) | (*cyc & 1u);

	i++;
	if (i == 255) {
		ring[255].parameter = (uint64_t)(uintptr_t)ring;
		ring[255].status = 0;
		XHCI_MEM_BARRIER();
		ring[255].control = (6u << 10) | (1u << 1) | (*cyc & 1u);
		i = 0;
		*cyc ^= 1u;
	}
	*idx = i;
}

static int xhci_reset_endpoint(uint8_t slot_id, uint8_t dci) {
	uint32_t ctrl = (14u << 10) | ((uint32_t)dci << 16) | ((uint32_t)slot_id << 24);
	xhci_send_command(0, 0, ctrl);
	uint8_t cc = 0;
	if (!xhci_wait_cmd_ev(slot_id, &cc) || cc != 1u) {
		return 0;
	}
	return 1;
}

static int xhci_ep0_control(uint8_t slot_id, uint8_t bmRequestType, uint8_t bRequest,
                            uint16_t wValue, uint16_t wIndex, uint16_t wLength,
                            void *data_buf, int data_in) {
	if (!ep0_ring) {
		return 0;
	}

	uint64_t setup_param = (uint64_t)bmRequestType
		| ((uint64_t)bRequest << 8)
		| ((uint64_t)wValue << 16)
		| ((uint64_t)wIndex << 32)
		| ((uint64_t)wLength << 48);

	uint32_t trt = 0;
	if (wLength > 0) trt = data_in ? 3u : 2u;

	xhci_tr_push(ep0_ring, &ep0_ring_idx, &ep0_ring_cycle,
	             setup_param, 8u, (2u << 10) | (trt << 16) | (1u << 6));

	if (wLength > 0 && data_buf) {
		uint32_t dir_bit = data_in ? (1u << 16) : 0u;
		xhci_tr_push(ep0_ring, &ep0_ring_idx, &ep0_ring_cycle,
		             (uint64_t)(uintptr_t)data_buf, wLength,
		             (3u << 10) | dir_bit | (1u << 5));
	}

	uint32_t status_dir = (wLength > 0 && data_in) ? 0u : (1u << 16);
	xhci_tr_push(ep0_ring, &ep0_ring_idx, &ep0_ring_cycle,
	             0, 0, (4u << 10) | status_dir | (1u << 5));

	xhci_ring_doorbell(slot_id, 1);

	xhci_trb_t ev;
	if (!xhci_wait_transfer(slot_id, 1, &ev)) {
		return 0;
	}
	uint8_t cc = (ev.status >> 24) & 0xFF;
	return (cc == 1 || cc == 13);
}

static int xhci_clear_endpoint_halt(uint8_t slot_id, uint8_t ep_num, int is_in) {
	uint8_t dci = (uint8_t)(ep_num * 2u + (is_in ? 1u : 0u));
	uint8_t ep_addr = (uint8_t)(ep_num | (is_in ? 0x80u : 0x00u));
	xhci_reset_endpoint(slot_id, dci);
	return xhci_ep0_control(slot_id, 0x02u, 0x01u, 0u, ep_addr, 0u, NULL, 0);
}

static int xhci_bulk_transfer(uint8_t slot_id, uint8_t ep_num, int is_in,
                              volatile void *buf, uint32_t len) {
	uint8_t dci = (uint8_t)(ep_num * 2u + (is_in ? 1u : 0u));
	xhci_trb_t **ring_p = is_in ? &bulk_in_ring : &bulk_out_ring;
	uint32_t *idx_p = is_in ? &bulk_in_idx : &bulk_out_idx;
	uint8_t *cyc_p = is_in ? &bulk_in_cyc : &bulk_out_cyc;

	if (!*ring_p) {
		return 0;
	}

	xhci_invlpg((uintptr_t)buf);

	xhci_tr_push(*ring_p, idx_p, cyc_p,
	             (uint64_t)(uintptr_t)buf, len, (1u << 10) | (1u << 2) | (1u << 5));

	xhci_ring_doorbell(slot_id, dci);

	xhci_trb_t ev;
	if (!xhci_wait_transfer(slot_id, dci, &ev)) {
		return 0;
	}

	uint8_t cc = (ev.status >> 24) & 0xFF;
	if (cc == 1 || cc == 13) {
		return 1;
	}

	xhci_clear_endpoint_halt(slot_id, ep_num, is_in);
	return 0;
}

static int xhci_address_device(uint8_t slot_id, uint8_t port_num, uint8_t speed) {
	if (!slot_id || !port_num || !dcbaa) return 0;

	uint32_t ctx_size = (xhci.cap->hccparams1 & (1u << 2)) ? 64u : 32u;

	uint32_t dev_ctx_phys = pmm_alloc_block();
	xhci_zero_page(dev_ctx_phys);
	dcbaa[slot_id] = (uint64_t)dev_ctx_phys;

	uint32_t ep0_phys = pmm_alloc_block();
	xhci_zero_page(ep0_phys);
	ep0_ring = (xhci_trb_t *)(uintptr_t)ep0_phys;
	ep0_ring_idx = 0;
	ep0_ring_cycle = 1;

	uint32_t in_ctx_phys = pmm_alloc_block();
	xhci_zero_page(in_ctx_phys);

	xhci_input_ctrl_ctx_t *ctrl = (xhci_input_ctrl_ctx_t *)(uintptr_t)in_ctx_phys;
	ctrl->add_flags = (1u << 0) | (1u << 1);

	xhci_slot_ctx_t *slot_ctx = (xhci_slot_ctx_t *)(uintptr_t)(in_ctx_phys + ctx_size);
	slot_ctx->field[0] = ((uint32_t)speed << 20) | (1u << 27);
	slot_ctx->field[1] = ((uint32_t)port_num << 16);

	uint16_t max_pkt = (speed >= 4) ? 512u : ((speed == 3) ? 64u : 8u);
	msd_ep0_mps = max_pkt;

	xhci_ep_ctx_t *ep0_ctx = (xhci_ep_ctx_t *)(uintptr_t)(in_ctx_phys + (ctx_size * 2u));
	ep0_ctx->field[1] = (3u << 1) | (4u << 3) | ((uint32_t)max_pkt << 16);
	ep0_ctx->field[2] = (uint32_t)(ep0_phys | 1u);
	ep0_ctx->field[4] = 8u;

	uint32_t control = (11u << 10) | ((uint32_t)slot_id << 24);
	xhci_send_command((uint64_t)in_ctx_phys, 0, control);

	uint8_t cc = 0;
	if (!xhci_wait_cmd_ev(slot_id, &cc) || cc != 1u) {
		return 0;
	}
	return 1;
}

static int xhci_init_msd_endpoints(uint8_t slot_id, uint8_t port_num, uint8_t speed) {
	if (!msd_dma_buf) {
		uint32_t p = pmm_alloc_block();
		xhci_zero_page(p);
		msd_dma_buf = (volatile uint8_t *)(uintptr_t)p;
	}
	if (!msd_cmd_dma) {
		uint32_t p = pmm_alloc_block();
		xhci_zero_page(p);
		msd_cmd_dma = (volatile uint8_t *)(uintptr_t)p;
	}

	if (!xhci_address_device(slot_id, port_num, speed)) {
		return 0;
	}

	for (int i = 0; i < 64; i++) msd_dma_buf[i] = 0;
	if (!xhci_ep0_control(slot_id, 0x80, 0x06, (2u << 8), 0, 64, (void *)msd_dma_buf, 1)) {
		return 0;
	}

	uint16_t total_len = (uint16_t)(msd_dma_buf[2] | ((uint16_t)msd_dma_buf[3] << 8));
	if (total_len > 4096) total_len = 4096;
	uint8_t cfg_val = msd_dma_buf[5] ? msd_dma_buf[5] : 1;

	if (total_len > 64) {
		xhci_ep0_control(slot_id, 0x80, 0x06, (2u << 8), 0, total_len, (void *)msd_dma_buf, 1);
	}

	uint16_t default_mps = (speed == 1u) ? 64u : ((speed >= 4u) ? 1024u : 512u);
	uint8_t b_in = 0, b_out = 0;
	uint16_t mps_in = default_mps, mps_out = default_mps;
	uint16_t pos = 0;
	while (pos + 2 <= total_len) {
		uint8_t dlen = msd_dma_buf[pos];
		uint8_t dtype = msd_dma_buf[pos + 1];
		if (dlen < 2 || pos + dlen > total_len) break;
		if (dtype == 5u && dlen >= 7u) {
			uint8_t ep_addr = msd_dma_buf[pos + 2];
			uint8_t attrs = msd_dma_buf[pos + 3];
			uint16_t mps = (uint16_t)(msd_dma_buf[pos + 4] | ((uint16_t)msd_dma_buf[pos + 5] << 8));
			if ((attrs & 0x03u) == 2u) {
				if (ep_addr & 0x80u) {
					b_in = ep_addr & 0x0Fu;
					mps_in = (mps > 0u) ? mps : default_mps;
				} else {
					b_out = ep_addr & 0x0Fu;
					mps_out = (mps > 0u) ? mps : default_mps;
				}
			}
		}
		pos = (uint16_t)(pos + dlen);
	}

	if (b_in) msd_bulk_in_ep = b_in;
	if (b_out) msd_bulk_out_ep = b_out;
	msd_bulk_in_mps  = (mps_in > 0u)  ? mps_in  : default_mps;
	msd_bulk_out_mps = (mps_out > 0u) ? mps_out : default_mps;

	if (!xhci_ep0_control(slot_id, 0x00, 0x09, cfg_val, 0, 0, NULL, 0)) {
		return 0;
	}

	uint32_t ctx_size = (xhci.cap->hccparams1 & (1u << 2)) ? 64u : 32u;
	uint32_t in_p = pmm_alloc_block();
	xhci_zero_page(in_p);

	uint32_t dci_out = (uint32_t)(msd_bulk_out_ep * 2u);
	uint32_t dci_in = (uint32_t)(msd_bulk_in_ep * 2u + 1u);
	uint32_t last_dci = (dci_in > dci_out) ? dci_in : dci_out;

	xhci_input_ctrl_ctx_t *ctrl = (xhci_input_ctrl_ctx_t *)(uintptr_t)in_p;
	ctrl->add_flags = (1u << 0) | (1u << dci_out) | (1u << dci_in);

	xhci_slot_ctx_t *sctx = (xhci_slot_ctx_t *)(uintptr_t)(in_p + ctx_size);
	sctx->field[0] = ((uint32_t)speed << 20) | (last_dci << 27);
	sctx->field[1] = ((uint32_t)port_num << 16);

	uint32_t out_p = pmm_alloc_block();
	xhci_zero_page(out_p);
	bulk_out_ring = (xhci_trb_t *)(uintptr_t)out_p;
	bulk_out_idx = 0;
	bulk_out_cyc = 1;

	xhci_ep_ctx_t *ep_out = (xhci_ep_ctx_t *)(uintptr_t)(in_p + ctx_size * (dci_out + 1u));
	ep_out->field[1] = (3u << 1) | (2u << 3) | ((uint32_t)msd_bulk_out_mps << 16);
	ep_out->field[2] = (uint32_t)(out_p | 1u);
	ep_out->field[4] = msd_bulk_out_mps;

	uint32_t in_ep_p = pmm_alloc_block();
	xhci_zero_page(in_ep_p);
	bulk_in_ring = (xhci_trb_t *)(uintptr_t)in_ep_p;
	bulk_in_idx = 0;
	bulk_in_cyc = 1;

	xhci_ep_ctx_t *ep_in = (xhci_ep_ctx_t *)(uintptr_t)(in_p + ctx_size * (dci_in + 1u));
	ep_in->field[1] = (3u << 1) | (6u << 3) | ((uint32_t)msd_bulk_in_mps << 16);
	ep_in->field[2] = (uint32_t)(in_ep_p | 1u);
	ep_in->field[4] = msd_bulk_in_mps;

	xhci_send_command((uint64_t)in_p, 0, (12u << 10) | ((uint32_t)slot_id << 24));
	uint8_t cfg_cc = 0;
	if (!xhci_wait_cmd_ev(slot_id, &cfg_cc)) {
		return 0;
	}
	if (cfg_cc != 1u) {
		return 0;
	}

	msd_ready = 1;
	return 1;
}

static void xhci_msd_build_cbw(xhci_usb_cbw_t *cbw, uint64_t lba, uint16_t count,
                               uint32_t bytes, int write) {
	for (size_t i = 0; i < sizeof(*cbw); i++) ((uint8_t *)cbw)[i] = 0;
	cbw->dCBWSignature = 0x43425355u;
	cbw->dCBWTag = msd_tag_seq++;
	cbw->dCBWDataTransferLength = bytes;
	cbw->bmCBWFlags = write ? 0x00u : 0x80u;
	cbw->bCBWLUN = 0;
	cbw->bCBWCBLength = 10;

	cbw->CBWCB[0] = write ? 0x2Au : 0x28u;
	cbw->CBWCB[2] = (uint8_t)((lba >> 24) & 0xFFu);
	cbw->CBWCB[3] = (uint8_t)((lba >> 16) & 0xFFu);
	cbw->CBWCB[4] = (uint8_t)((lba >> 8) & 0xFFu);
	cbw->CBWCB[5] = (uint8_t)(lba & 0xFFu);
	cbw->CBWCB[7] = (uint8_t)((count >> 8) & 0xFFu);
	cbw->CBWCB[8] = (uint8_t)(count & 0xFFu);
}

static int xhci_msd_acquire_lock(void) {
	int spins = 0;
	while (__sync_lock_test_and_set(&xhci_msd_busy, 1)) {
		sleep_millis(1);
		if (++spins > 2000) {
			return 0;
		}
	}
	return 1;
}

static int xhci_msd_exec_bbb(uint64_t lba, uint16_t count, void *buf, int write) {
	uint32_t bytes = (uint32_t)count * 512u;
	if (bytes > 4096u || !msd_dma_buf || !msd_cmd_dma) {
		return 0;
	}

	if (!write) {
		for (uint32_t i = 0; i < 4096u; i++) msd_dma_buf[i] = 0;
	} else {
		const uint8_t *src = (const uint8_t *)buf;
		for (uint32_t i = 0; i < bytes; i++) msd_dma_buf[i] = src[i];
	}

	xhci_usb_cbw_t cbw;
	xhci_msd_build_cbw(&cbw, lba, count, bytes, write);

	for (size_t i = 0; i < 64u; i++) msd_cmd_dma[i] = 0;
	for (size_t i = 0; i < sizeof(cbw); i++) msd_cmd_dma[i] = ((const uint8_t *)&cbw)[i];
	XHCI_MEM_BARRIER();

	sleep_millis(1);
	if (!xhci_bulk_transfer(msd_slot_id, msd_bulk_out_ep, 0, msd_cmd_dma, sizeof(cbw))) {
		return 0;
	}

	sleep_millis(1);
	if (!xhci_bulk_transfer(msd_slot_id,
	                        write ? msd_bulk_out_ep : msd_bulk_in_ep,
	                        write ? 0 : 1,
	                        msd_dma_buf, bytes)) {
		return 0;
	}

	for (size_t i = 0; i < 64u; i++) msd_cmd_dma[i] = 0;
	XHCI_MEM_BARRIER();

	sleep_millis(1);
	if (!xhci_bulk_transfer(msd_slot_id, msd_bulk_in_ep, 1, msd_cmd_dma, sizeof(xhci_usb_csw_t))) {
		return 0;
	}

	XHCI_MEM_BARRIER();
	xhci_usb_csw_t csw;
	for (size_t i = 0; i < sizeof(csw); i++) ((uint8_t *)&csw)[i] = msd_cmd_dma[i];

	if (csw.dCSWSignature != 0x53425355u || csw.dCSWTag != cbw.dCBWTag || csw.bCSWStatus != 0) {
		return 0;
	}

	if (!write) {
		uint8_t *dst = (uint8_t *)buf;
		for (uint32_t i = 0; i < bytes; i++) dst[i] = msd_dma_buf[i];
	}

	return 1;
}

int xhci_msd_rw(uint64_t lba, uint16_t count, void *buf, int write) {
	if (!driver_xhci || !buf || count == 0) {
		return 0;
	}

	if (!xhci_msd_acquire_lock()) {
		return 0;
	}

	int ret = 0;
	if (!msd_ready) {
		if (msd_slot_id != 0 && msd_port_num != 0) {
			if (xhci_init_msd_endpoints(msd_slot_id, msd_port_num, msd_speed)) {
				ret = xhci_msd_exec_bbb(lba, count, buf, write);
			}
		}
	} else {
		ret = xhci_msd_exec_bbb(lba, count, buf, write);
	}

	__sync_lock_release(&xhci_msd_busy);
	return ret;
}

void xhci_check_ports(void);

void xhci_setup_rings(void) {
	xhci.op->config = xhci.max_slots;

	uint32_t dcbaa_phys = pmm_alloc_block();
	xhci_zero_page(dcbaa_phys);
	dcbaa = (uint64_t *)(uintptr_t)dcbaa_phys;

	uint32_t hcs2 = xhci.cap->hcsparams2;
	uint32_t max_scratchpad = ((hcs2 >> 21) & 0x1F) | (((hcs2 >> 27) & 0x1F) << 5);
	if (max_scratchpad > 0) {
		uint32_t sp_array_phys = pmm_alloc_block();
		xhci_zero_page(sp_array_phys);
		uint64_t *sp_array = (uint64_t *)(uintptr_t)sp_array_phys;
		for (uint32_t i = 0; i < max_scratchpad; i++) {
			uint32_t buf = pmm_alloc_block();
			xhci_zero_page(buf);
			sp_array[i] = (uint64_t)buf;
		}
		dcbaa[0] = (uint64_t)sp_array_phys;
	}

	xhci.op->dcbaap = (uint64_t)dcbaa_phys;

	uint32_t cmd_phys = pmm_alloc_block();
	xhci_zero_page(cmd_phys);
	cmd_ring = (xhci_trb_t *)(uintptr_t)cmd_phys;
	cmd_ring_idx = 0;
	cmd_ring_cycle = 1;
	xhci.op->crcr = (uint64_t)cmd_phys | 1;

	uint32_t ev_phys = pmm_alloc_block();
	uint32_t erst_phys = pmm_alloc_block();
	xhci_zero_page(ev_phys);
	xhci_zero_page(erst_phys);
	event_ring = (xhci_trb_t *)(uintptr_t)ev_phys;
	event_ring_idx = 0;
	event_ring_cycle = 1;

	xhci_erst_entry_t *erst = (xhci_erst_entry_t *)(uintptr_t)erst_phys;
	erst[0].ring_segment_base = (uint64_t)ev_phys;
	erst[0].ring_segment_size = 256;

	uintptr_t runtime_base = xhci.mmio_phys + (xhci.cap->rtsoff & ~0x1F);
	interrupter0 = (xhci_interrupter_regs_t *)(runtime_base + 0x20);
	interrupter0->erstsz = 1;
	interrupter0->erdp = (uint64_t)ev_phys | (1u << 3);
	interrupter0->erstba = (uint64_t)erst_phys;

	doorbells = (uint32_t *)(xhci.mmio_phys + (xhci.cap->dboff & ~0x03));

	XHCI_MEM_BARRIER();
	xhci.op->usbcmd |= (1 << 0);
	int timeout = 100;
	while ((xhci.op->usbsts & (1 << 0)) && timeout-- > 0) {
		sleep_millis(1);
	}

	xhci_send_command(0, 0, (23 << 10));
	xhci_trb_t res;
	xhci_wait_event(&res);

	xhci_check_ports();
}

void search_xhci_driver(void) {
	driver_xhci = 0;
	for (int bus = 0; bus < 256; bus++) {
		for (int slot = 0; slot < 32; slot++) {
			for (int func = 0; func < 8; func++) {
				uint32_t reg0 = pci_read_config(bus, slot, func, 0x00);
				uint16_t vendor_id = (uint16_t)(reg0 & 0xFFFF);

				if (vendor_id == 0xFFFF || vendor_id == 0x0000) {
					if (func == 0) break;
					continue;
				}

				uint32_t reg2 = pci_read_config(bus, slot, func, 0x08);
				uint8_t class_code = (uint8_t)(reg2 >> 24);
				uint8_t subclass   = (uint8_t)(reg2 >> 16);
				uint8_t prog_if    = (uint8_t)(reg2 >> 8);

				if (class_code == 0x0C && subclass == 0x03 && prog_if == 0x30) {
					uint32_t bar0 = pci_read_config(bus, slot, func, 0x10);
					if (bar0 & 0x1) continue;

					uint32_t base_addr = bar0 & 0xFFFFFFF0;
					if (base_addr == 0) continue;

					xhci.bus = bus;
					xhci.slot = slot;
					xhci.func = func;
					xhci.mmio_phys = base_addr;
					driver_xhci = 1;
					return;
				}
			}
		}
	}
}

void init_xhci(void) {
	if (!driver_xhci) {
		return;
	}

	uint32_t cmd = pci_read_config(xhci.bus, xhci.slot, xhci.func, 0x04);
	cmd |= (1 << 1) | (1 << 2);
	pci_write_config(xhci.bus, xhci.slot, xhci.func, 0x04, cmd);

	for (uint32_t offset = 0; offset < 0x4000; offset += 0x1000) {
		vmm_map_page(xhci.mmio_phys + offset, xhci.mmio_phys + offset, PTE_PRESENT | PTE_RW | PTE_CACHE_DISABLE);
		xhci_invlpg((uintptr_t)(xhci.mmio_phys + offset));
	}

	xhci.cap = (xhci_cap_regs_t *)xhci.mmio_phys;
	xhci.op  = (xhci_op_regs_t *)(xhci.mmio_phys + xhci.cap->caplength);

	xhci.max_slots = xhci.cap->hcsparams1 & 0xFF;
	xhci.max_ports = (xhci.cap->hcsparams1 >> 24) & 0xFF;

	xhci.op->usbcmd &= ~(1 << 0);
	int timeout = 100;
	while (!(xhci.op->usbsts & (1 << 0)) && timeout-- > 0) {
		sleep_millis(1);
	}

	xhci.op->usbcmd |= (1 << 1);
	timeout = 100;
	while ((xhci.op->usbcmd & (1 << 1)) && timeout-- > 0) {
		sleep_millis(1);
	}

	timeout = 100;
	while ((xhci.op->usbsts & (1 << 11)) && timeout-- > 0) {
		sleep_millis(1);
	}

	xhci_setup_rings();
}

void xhci_check_ports(void) {
	xhci_port_regs_t *ports = (xhci_port_regs_t *)((uintptr_t)xhci.op + 0x400);

	for (uint8_t i = 0; i < xhci.max_ports; i++) {
		uint32_t portsc = ports[i].portsc;

		if (portsc & (1u << 0)) {
			uint32_t base = (portsc & 0x0E00C3E0u) | (1u << 9);
			if (!(portsc & (1u << 9))) {
				ports[i].portsc = base | (1u << 17) | (1u << 18) | (1u << 21);
				sleep_millis(25);
			}

			portsc = ports[i].portsc;
			ports[i].portsc = ((portsc & 0x0E00C3E0u) | (1u << 9) | (1u << 4)) & ~(1u << 1);

			int timeout = 500;
			while ((ports[i].portsc & (1u << 4)) && timeout-- > 0) {
				sleep_millis(1);
			}

			portsc = ports[i].portsc;
			ports[i].portsc = (portsc & 0x0E00C3E0u) | (1u << 9) | (1u << 17) | (1u << 18) | (1u << 21);

			int ped_wait = 100;
			while (ped_wait-- > 0) {
				portsc = ports[i].portsc;
				if ((portsc & (1u << 0)) && (portsc & (1u << 1))) break;
				sleep_millis(1);
			}

			if ((portsc & (1u << 0)) && (portsc & (1u << 1))) {
				xhci_send_command(0, 0, (9u << 10));

				uint8_t slot = 0;
				uint8_t cc = 0;
				for (int ev_try = 0; ev_try < 16; ev_try++) {
					xhci_trb_t res;
					if (!xhci_wait_event(&res)) break;
					uint8_t trb_type = (res.control >> 10) & 0x3Fu;
					if (trb_type == 33u) {
						cc = (uint8_t)((res.status >> 24) & 0xFFu);
						slot = (uint8_t)((res.control >> 24) & 0xFFu);
						break;
					}
				}

				if (cc == 1u && slot != 0 && msd_slot_id == 0) {
					msd_slot_id = slot;
					msd_port_num = (uint8_t)(i + 1u);
					uint8_t spd = (uint8_t)((portsc >> 10) & 0x0Fu);
					msd_speed = (spd >= 1u && spd <= 4u) ? spd : 3u;
				}
			}
		}
	}
}

static uint64_t last_usb_ping_ms = 0;

void usb_keepalive_task(void) {
	while (1) {
		if (driver_xhci && msd_slot_id != 0) {
			uint64_t now_ms = timer_now_ms();
			if ((now_ms - last_usb_ping_ms) >= 15000ULL && !xhci_msd_busy) {
				last_usb_ping_ms = now_ms;
				xhci_send_command(0, 0, (23 << 10));
				xhci_trb_t dummy;
				xhci_wait_event(&dummy);
			}
		}
		__asm__ volatile("hlt");
	}
}

void xhci_start_daemon(void) {
	if (driver_xhci) {
		task_create((void (*)(int, char **))usb_keepalive_task);
	}
}
