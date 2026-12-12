// SPDX-License-Identifier: BSD-2-Clause
/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc.
 */

#include <crypto/crypto.h>
#include <drivers/hwkm.h>
#include <drivers/hwkm_errno.h>
#include <hwkm_init.h>
#include <hwkm_regs.h>
#include <io.h>
#include <kernel/delay.h>
#include <kernel/mutex.h>
#include <string_ext.h>
#include <trace.h>
#include <util.h>

#define HWKM_CRYPTO_DEFAULT_TPKEY_SLOT	UINT32_C(0x3E)
#define HWKM_TPKEY_MAX_RETRIES		100000U

static void hwkm_gpce_enable_tpkey_receive(vaddr_t base)
{
	vaddr_t tz_base = base + HWKM_CRYPTO0_TZ_REGS_OFFSET;

	io_write32_off_field(tz_base, HWKM_TZ_TPKEY_RECEIVE_CTL,
			     HWKM_TZ_TPKEY_RECEIVE_CTL_EN, 0);
	io_write32_off_field(tz_base, HWKM_TZ_TPKEY_RECEIVE_CTL,
			     HWKM_TZ_TPKEY_RECEIVE_CTL_TPKEY_DKS,
			     HWKM_CRYPTO_DEFAULT_TPKEY_SLOT);
	io_write32_off_field(tz_base, HWKM_TZ_TPKEY_RECEIVE_CTL,
			     HWKM_TZ_TPKEY_RECEIVE_CTL_EN, 1);
}

static int hwkm_gpce_disable_tpkey_receive(vaddr_t base)
{
	uint32_t retries = 0;
	vaddr_t tz_base = base + HWKM_CRYPTO0_TZ_REGS_OFFSET;

	while (!io_read32_off_field(tz_base, HWKM_TZ_TPKEY_RECEIVE_STATUS,
				    HWKM_TZ_TPKEY_RECEIVE_STATUS_DONE)) {
		if (++retries > HWKM_TPKEY_MAX_RETRIES)
			return HWKM_ERR_FIFO_TIMEOUT;
		udelay(10);
	}

	io_write32_off_field(tz_base, HWKM_TZ_TPKEY_RECEIVE_CTL,
			     HWKM_TZ_TPKEY_RECEIVE_CTL_EN, 0);
	return HWKM_SUCCESS;
}

TEE_Result hwkm_master_init(vaddr_t base)
{
	(void)base;

	return TEE_SUCCESS;
}

TEE_Result hwkm_generate_tp_and_swap_keys(void)
{
	const struct hwkm_key_policy swap_key_policy = {
		.km_by_tz_allowed = true,
		.alg_allowed = HWKM_ALGO_AES256_SIV,
		.enc_allowed = true,
		.dec_allowed = true,
		.key_type = HWKM_KEY_TYPE_KSK,
		.security_lvl = HWKM_KEY_SECURITY_LVL_HW_KEY,
		.hw_destination = HWKM_KEY_DEST_KM_MASTER,
		.key_lineage = HWKM_KEY_LINEAGE_NOT_PROVISIONED_UNIQUE,
	};
	const struct hwkm_bsve bsve = {
		.enabled = true,
		.km_swc_en = true,
	};
	struct hwkm_transaction t_swap_kdf = {
		.cmd = {
			.op = HWKM_OP_SYSTEM_KDF,
			.kdf = {
				.dks = HWKM_SLOT_TZ_SWAP_KEY_SLOT,
				.kdk = HWKM_SLOT_TZ_UKDK_L2,
				.policy = swap_key_policy,
				.bsve = bsve,
				.ctx_len = HWKM_MAX_CTX_SIZE,
			},
		},
	};
	struct hwkm_transaction t_set_tpkey = {
		.cmd = {
			.op = HWKM_OP_SET_TPKEY,
		},
	};
	TEE_Result res = TEE_ERROR_GENERIC;
	int rc = HWKM_ERR_GENERIC;
	struct hwkm_drv_ctx *drv = hwkm_get_context();

	if (!drv)
		return TEE_ERROR_NOT_SUPPORTED;

	res = crypto_rng_read(t_swap_kdf.cmd.kdf.ctx,
			      sizeof(t_swap_kdf.cmd.kdf.ctx));
	if (res)
		return res;

	mutex_lock(&drv->hwkm_lock);
	hwkm_gpce_enable_tpkey_receive(drv->crypto0_base);

	rc = hwkm_run_transactions(HWKM_KEY_DEST_KM_MASTER, 2,
				   (struct hwkm_transaction *const[]){
					&t_swap_kdf, &t_set_tpkey });
	if (rc) {
		res = hwkm_to_optee(rc);
		goto out;
	}

	if (t_swap_kdf.rsp.status != HWKM_RSP_ERR_SUCCESS) {
		EMSG("hwkm: initial SWAP SYSTEM_KDF failed: %s",
		     hwkm_err2str(t_swap_kdf.rsp.status));
		res = TEE_ERROR_GENERIC;
		goto out;
	}

	if (t_set_tpkey.rsp.status != HWKM_RSP_ERR_SUCCESS) {
		EMSG("hwkm: initial SET_TPKEY failed: %s",
		     hwkm_err2str(t_set_tpkey.rsp.status));
		res = TEE_ERROR_GENERIC;
		goto out;
	}

	res = TEE_SUCCESS;
out:
	if (hwkm_gpce_disable_tpkey_receive(drv->crypto0_base) && !res)
		res = TEE_ERROR_GENERIC;

	memzero_explicit(t_swap_kdf.cmd.kdf.ctx, sizeof(t_swap_kdf.cmd.kdf.ctx));
	mutex_unlock(&drv->hwkm_lock);
	return res;
}
