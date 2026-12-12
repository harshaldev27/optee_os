// SPDX-License-Identifier: BSD-2-Clause
/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc.
 */

#include <drivers/hwkm.h>
#include <drivers/hwkm_errno.h>
#include <hwkm_cmd.h>
#include <hwkm_init.h>
#include <hwkm_regs.h>
#include <initcall.h>
#include <io.h>
#include <kernel/mutex.h>
#include <kernel/panic.h>
#include <kernel/tee_common_otp.h>
#include <malloc.h>
#include <mm/core_memprot.h>
#include <mm/core_mmu.h>
#include <platform_config.h>
#include <stdlib_ext.h>
#include <string_ext.h>
#include <trace.h>
#include <util.h>

#if (CFG_QCOM_HWKM_VER == 1)
register_phys_mem_pgdir(MEM_AREA_IO_SEC, HWKM_MASTER_BASE, HWKM_MASTER_SIZE);
#endif
register_phys_mem_pgdir(MEM_AREA_IO_SEC, HWKM_CRYPTO0_BASE, HWKM_CRYPTO0_SIZE);
register_phys_mem_pgdir(MEM_AREA_IO_SEC, HWKM_ICE_BASE, HWKM_ICE_SIZE);

static_assert(HW_UNIQUE_KEY_LENGTH <= HWKM_MAX_KEY_SIZE);

static struct hwkm_drv_ctx hwkm_ctx = {
	.hwkm_lock = MUTEX_INITIALIZER,
};

struct hwkm_drv_ctx *hwkm_get_context(void)
{
	return hwkm_ctx.initialized ? &hwkm_ctx : NULL;
}

struct hwkm_transaction *hwkm_transaction_alloc(void)
{
	return calloc(1, sizeof(struct hwkm_transaction));
}

void hwkm_transaction_free(struct hwkm_transaction *t)
{
	free_wipe(t);
}

static int hwkm_transaction_dispatch(struct hwkm_transaction *t)
{
	switch (t->cmd.op) {
	case HWKM_OP_NIST_KEYGEN:
		return hwkm_nist_keygen_handle(t);
	case HWKM_OP_SYSTEM_KDF:
		return hwkm_system_kdf_handle(t);
	case HWKM_OP_KEY_WRAP_EXPORT:
		return hwkm_key_wrap_export_handle(t);
	case HWKM_OP_KEY_UNWRAP_IMPORT:
		return hwkm_key_unwrap_import_handle(t);
	case HWKM_OP_KEY_SLOT_CLEAR:
		return hwkm_key_slot_clear_handle(t);
	case HWKM_OP_KEY_SLOT_RDWR:
		return hwkm_key_slot_rdwr_handle(t);
	case HWKM_OP_SET_TPKEY:
		return hwkm_set_tpkey_handle(t);
	default:
		return HWKM_ERR_NOT_SUPPORTED;
	}
}

/* Command queue. */

int hwkm_handle_init(struct hwkm_handle *hdl, enum hwkm_key_destination dest)
{
	switch (dest) {
	case HWKM_KEY_DEST_KM_MASTER:
	case HWKM_KEY_DEST_GPCE_SLAVE:
	case HWKM_KEY_DEST_ICE_SLAVE:
		break;
	default:
		return HWKM_ERR_INVALID_DEST;
	}

	hdl->dest = dest;
	STAILQ_INIT(&hdl->queue);

	return HWKM_SUCCESS;
}

int hwkm_enqueue(struct hwkm_handle *hdl, struct hwkm_transaction *t)
{
	if (!t)
		return HWKM_ERR_INVALID_ARG;

	if (t->hdl)
		return HWKM_ERR_INVALID_ARG;

	t->hdl = hdl;
	STAILQ_INSERT_TAIL(&hdl->queue, t, link);

	return HWKM_SUCCESS;
}

/*
 * hwkm_enqueue_many() - Enqueue multiple transactions on one handle.
 * @hdl: Handle that owns the queue.
 * @num_t: Number of transactions in @trans.
 * @trans: Array of transaction pointers to enqueue in FIFO order.
 *
 * Enqueues all transactions in @trans onto @hdl using hwkm_enqueue().
 * If enqueueing any transaction fails, all transactions already queued by
 * this call are removed again and their ownership is cleared, so the caller
 * sees all-or-nothing behavior.
 *
 * Return: HWKM_SUCCESS on success, or a HWKM_ERR_* code on failure.
 */
int hwkm_enqueue_many(struct hwkm_handle *hdl, size_t num_t,
		      struct hwkm_transaction *const trans[])
{
	int rc = HWKM_ERR_GENERIC;
	size_t i = 0;

	if (!hdl || (num_t && !trans))
		return HWKM_ERR_INVALID_ARG;

	for (i = 0; i < num_t; i++) {
		rc = hwkm_enqueue(hdl, trans[i]);
		if (rc)
			goto rollback;
	}

	return HWKM_SUCCESS;

rollback:
	for (; i > 0; i--) {
		struct hwkm_transaction *t = trans[i - 1];

		/* Release the ownership. */
		STAILQ_REMOVE(&hdl->queue, t, hwkm_transaction, link);
		t->hdl = NULL;
	}

	return rc;
}

/*
 * hwkm_run_cmd_queue() - Execute queued transactions.
 * @hdl: Handle containing queued transactions
 *
 * Executes all transactions queued on @hdl in FIFO order by calling
 * hwkm_transaction_dispatch() for each transaction. Execution stops at the
 * first error and that error is returned to the caller.
 *
 * On return, transactions that were processed are removed from the queue and
 * their ownership is cleared (to be reused).
 *
 * Return: HWKM_SUCCESS on success, or a HWKM_ERR_* code on failure.
 */
int hwkm_run_cmd_queue(struct hwkm_handle *hdl)
{
	struct hwkm_transaction *t = NULL;
	int rc = HWKM_SUCCESS;

	while (!STAILQ_EMPTY(&hdl->queue)) {
		t = STAILQ_FIRST(&hdl->queue);
		rc = hwkm_transaction_dispatch(t);
		/* Release the ownership. */
		STAILQ_REMOVE_HEAD(&hdl->queue, link);
		t->hdl = NULL;

		if (rc != HWKM_SUCCESS)
			break;
	}

	return rc;
}



static TEE_Result gpce_init(void)
{
	uint32_t status = 0;
	vaddr_t base = 0;

	base = (vaddr_t)phys_to_virt(HWKM_CRYPTO0_BASE, MEM_AREA_IO_SEC,
				     HWKM_CRYPTO0_SIZE);
	if (!base)
		return TEE_ERROR_GENERIC;

	/* Check the hardware self-test status. */
	status = io_read32_off(base + HWKM_CRYPTO0_TZ_REGS_OFFSET,
			       HWKM_TZ_KM_STATUS);
	if (status & (HWKM_TZ_KM_STATUS_BIST_ERROR |
		      HWKM_TZ_KM_STATUS_CRYPTO_LIB_BIST_ERROR)) {
		EMSG("hwkm: gpce BIST failed, status=0x%08"PRIx32, status);
		return TEE_ERROR_GENERIC;
	}

	/* Disable CRC checking on command packets. */
	io_write32_off_field(base + HWKM_CRYPTO0_TZ_REGS_OFFSET, HWKM_TZ_KM_CTL,
			     HWKM_TZ_KM_CTL_CRC_CHECK_EN, 0);

	/* Grant TZ (BANK0) unrestricted access to all key slots. */
	io_write32_off(base + HWKM_CRYPTO0_BANK0_AC_REGS_OFFSET,
		       HWKM_BANKn_AC_BBAC_0, 0xFFFFFFFF);
	io_write32_off(base + HWKM_CRYPTO0_BANK0_AC_REGS_OFFSET,
		       HWKM_BANKn_AC_BBAC_1, 0xFFFFFFFF);
	io_write32_off(base + HWKM_CRYPTO0_BANK0_AC_REGS_OFFSET,
		       HWKM_BANKn_AC_BBAC_2, 0xFFFFFFFF);
	io_write32_off(base + HWKM_CRYPTO0_BANK0_AC_REGS_OFFSET,
		       HWKM_BANKn_AC_BBAC_3, 0xFFFFFFFF);

	/* Clear spurious RSP_FIFO_FULL sticky bit (HW errata QCTDD06252768). */
	io_write32_off(base + HWKM_CRYPTO0_BANK0_REGS_OFFSET,
		       HWKM_BANK0_KM_IRQ_STATUS,
		       HWKM_BANK0_KM_IRQ_STATUS_RSP_FIFO_FULL);

	hwkm_ctx.crypto0_base = base;

	return TEE_SUCCESS;
}


static TEE_Result hwkm_driver_init(void)
{
	struct tee_hw_unique_key huk = { };
	TEE_Result res = TEE_ERROR_GENERIC;

#if (CFG_QCOM_HWKM_VER == 1)
	hwkm_ctx.base = (vaddr_t)phys_to_virt(HWKM_MASTER_BASE, MEM_AREA_IO_SEC,
					      HWKM_MASTER_SIZE);
	if (!hwkm_ctx.base)
		return TEE_ERROR_GENERIC;

#endif
	res = hwkm_master_init(hwkm_ctx.base);
	if (res) {
		EMSG("hwkm: init failed: 0x%08"PRIx32, res);
		return res;
	}

	hwkm_ctx.initialized = true;

	res = gpce_init();
	if (res) {
		EMSG("hwkm: gpce init failed: 0x%08"PRIx32, res);
		hwkm_ctx.initialized = false;
		return res;
	}

	res = hwkm_generate_tp_and_swap_keys();
	if (res) {
		EMSG("hwkm: TP and SWAP key generation failed: 0x%08"PRIx32,
		     res);
		hwkm_ctx.initialized = false;
		return res;
	}

	res = tee_otp_get_hw_unique_key(&huk);
	if (res) {
		hwkm_ctx.initialized = false;
		EMSG("hwkm: HUK derivation failed: 0x%08"PRIx32, res);
		panic("HWKM HUK derivation failure");
	}

	memzero_explicit(&huk, sizeof(huk));

	return TEE_SUCCESS;
}

service_init(hwkm_driver_init);
