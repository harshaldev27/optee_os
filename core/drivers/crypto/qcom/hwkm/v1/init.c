// SPDX-License-Identifier: BSD-2-Clause
/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc.
 */

#include <drivers/hwkm.h>
#include <drivers/hwkm_errno.h>
#include <inttypes.h>
#include <hwkm_init.h>
#include <hwkm_regs.h>
#include <io.h>
#include <kernel/mutex.h>
#include <stdlib_ext.h>
#include <string_ext.h>
#include <trace.h>
#include <util.h>

#define HWKM_BBAC_BIT(slot) BIT((slot) % 32)

#define HWKM_BANK0_BBAC_0 \
	(HWKM_BBAC_BIT(HWKM_SLOT_TZ_NKDK_L2)                 | \
	 HWKM_BBAC_BIT(HWKM_SLOT_TZ_PKDK_L2)                 | \
	 HWKM_BBAC_BIT(HWKM_SLOT_TZ_SKDK_L2)                 | \
	 HWKM_BBAC_BIT(HWKM_SLOT_TZ_UKDK_L2)                 | \
	 HWKM_BBAC_BIT(HWKM_SLOT_TPKEY_SLOT)                 | \
	 HWKM_BBAC_BIT(HWKM_SLOT_TPKEY_ODD_SLOT)             | \
	 HWKM_BBAC_BIT(HWKM_SLOT_TZ_SWAP_KEY_SLOT)           | \
	 HWKM_BBAC_BIT(HWKM_SLOT_TZ_SWAP_KEY_ODD_SLOT)       | \
	 HWKM_BBAC_BIT(HWKM_SLOT_TZ_WRAP_KEY_SLOT)           | \
	 HWKM_BBAC_BIT(HWKM_SLOT_TZ_WRAP_KEY_ODD_SLOT)       | \
	 HWKM_BBAC_BIT(HWKM_SLOT_TZ_GENERAL_PURPOSE_SLOT1)   | \
	 HWKM_BBAC_BIT(HWKM_SLOT_TZ_GENERAL_PURPOSE_SLOT2)   | \
	 HWKM_BBAC_BIT(HWKM_SLOT_PERSISTENT_SHARED_SLOT_PAIR1)     | \
	 HWKM_BBAC_BIT(HWKM_SLOT_PERSISTENT_SHARED_SLOT_PAIR1_ODD) | \
	 HWKM_BBAC_BIT(HWKM_SLOT_PERSISTENT_SHARED_SLOT_PAIR2)     | \
	 HWKM_BBAC_BIT(HWKM_SLOT_PERSISTENT_SHARED_SLOT_PAIR2_ODD) | \
	 HWKM_BBAC_BIT(HWKM_SLOT_TZ_MIXING_KEY_SLOT))

#define HWKM_BANK1_BBAC_0 \
	(HWKM_BBAC_BIT(HWKM_SLOT_MODEM_PKDK_L2)                 | \
	 HWKM_BBAC_BIT(HWKM_SLOT_MODEM_SKDK_L2)                 | \
	 HWKM_BBAC_BIT(HWKM_SLOT_TPKEY_SLOT)                    | \
	 HWKM_BBAC_BIT(HWKM_SLOT_TPKEY_ODD_SLOT)                | \
	 HWKM_BBAC_BIT(24)                                      | \
	 HWKM_BBAC_BIT(25)                                      | \
	 HWKM_BBAC_BIT(26)                                      | \
	 HWKM_BBAC_BIT(27)                                      | \
	 HWKM_BBAC_BIT(28)                                      | \
	 HWKM_BBAC_BIT(29)                                      | \
	 HWKM_BBAC_BIT(30)                                      | \
	 HWKM_BBAC_BIT(31))

#define HWKM_BANK1_BBAC_1 \
	(HWKM_BBAC_BIT(45)                                      | \
	 HWKM_BBAC_BIT(46))

TEE_Result hwkm_master_init(vaddr_t base)
{
	uint32_t status = 0;

	if (!base)
		return TEE_ERROR_GENERIC;

	/* Check the hardware self-test status. */
	status = io_read32_off(base + HWKM_MASTER_TZ_REGS_OFFSET,
			       HWKM_TZ_KM_STATUS);
	if (status & (HWKM_TZ_KM_STATUS_BIST_ERROR |
		      HWKM_TZ_KM_STATUS_CRYPTO_LIB_BIST_ERROR)) {
		EMSG("hwkm: BIST failed, status=0x%08"PRIx32, status);
		return TEE_ERROR_GENERIC;
	}

	/* Disable CRC checking on command packets. */
	io_write32_off_field(base + HWKM_MASTER_TZ_REGS_OFFSET, HWKM_TZ_KM_CTL,
			     HWKM_TZ_KM_CTL_CRC_CHECK_EN, 0);

	io_write32_off(base + HWKM_MASTER_BANK0_AC_REGS_OFFSET,
		       HWKM_BANKn_AC_BBAC_0, HWKM_BANK0_BBAC_0);
	io_write32_off(base + HWKM_MASTER_BANK0_AC_REGS_OFFSET,
		       HWKM_BANKn_AC_BBAC_1, 0);
	io_write32_off(base + HWKM_MASTER_BANK0_AC_REGS_OFFSET,
		       HWKM_BANKn_AC_BBAC_2, 0);
	io_write32_off(base + HWKM_MASTER_BANK0_AC_REGS_OFFSET,
		       HWKM_BANKn_AC_BBAC_3, 0);
	io_write32_off(base + HWKM_MASTER_BANK0_AC_REGS_OFFSET,
		       HWKM_BANKn_AC_BBAC_4, 0);

	/* Allow Modem subsystem to access the HWKM bank1 slots */
	io_write32_off(base, HWKM_MASTER_BANK1_AC_REGS_OFFSET + HWKM_BANKn_AC_BBAC_0,
		       HWKM_BANK1_BBAC_0);
	io_write32_off(base, HWKM_MASTER_BANK1_AC_REGS_OFFSET + HWKM_BANKn_AC_BBAC_1,
		       HWKM_BANK1_BBAC_1);

	/*
	 * Clear the spurious RSP_FIFO_FULL sticky bit.
	 * HW errata QCTDD06252768: RSP_FIFO_FULL may be set after reset even
	 * though the FIFO is empty. Write 1 to clear it unconditionally so
	 * it does not interfere with CMD_DONE polling in
	 * master_run_transaction().
	 */
	io_write32_off(base + HWKM_MASTER_BANK0_REGS_OFFSET,
		       HWKM_BANK0_KM_IRQ_STATUS,
		       HWKM_BANK0_KM_IRQ_STATUS_RSP_FIFO_FULL);

	return TEE_SUCCESS;
}

TEE_Result hwkm_generate_tp_and_swap_keys(void)
{
	const struct hwkm_key_policy base_kdk_policy = {
		.km_by_tz_allowed = true,
		.alg_allowed = HWKM_ALGO_AES256_CMAC,
		.enc_allowed = true,
		.key_type = HWKM_KEY_TYPE_KDK,
		.kdf_depth = 1,
		.security_lvl = HWKM_KEY_SECURITY_LVL_HW_KEY,
		.hw_destination = HWKM_KEY_DEST_KM_MASTER,
	};
	const struct hwkm_key_policy tpkey_policy = {
		.km_by_tz_allowed = true,
		.km_by_nsec_allowed = true,
		.km_by_modem_allowed = true,
		.km_by_spu_allowed = true,
		.alg_allowed = HWKM_ALGO_AES256_SIV,
		.enc_allowed = true,
		.dec_allowed = true,
		.key_type = HWKM_KEY_TYPE_TPKEY,
		.security_lvl = HWKM_KEY_SECURITY_LVL_HW_KEY,
		.hw_destination = HWKM_KEY_DEST_KM_MASTER,
	};
	const struct hwkm_key_policy swap_key_policy = {
		.km_by_tz_allowed = true,
		.alg_allowed = HWKM_ALGO_AES256_SIV,
		.enc_allowed = true,
		.dec_allowed = true,
		.key_type = HWKM_KEY_TYPE_KSK,
		.security_lvl = HWKM_KEY_SECURITY_LVL_HW_KEY,
		.hw_destination = HWKM_KEY_DEST_KM_MASTER,
	};
	const struct hwkm_bsve bsve = {
		.enabled = true,
		.km_swc_en = true,
	};
	struct hwkm_transaction t_keygen = {
		.cmd = {
			.op = HWKM_OP_NIST_KEYGEN,
			.keygen = {
				.dks = HWKM_SLOT_TZ_GENERAL_PURPOSE_SLOT1,
				.policy = base_kdk_policy,
			},
		},
	};
	struct hwkm_transaction t_tpkey_kdf = {
		.cmd = {
			.op = HWKM_OP_SYSTEM_KDF,
			.kdf = {
				.dks = HWKM_SLOT_TPKEY_SLOT,
				.kdk = HWKM_SLOT_TZ_GENERAL_PURPOSE_SLOT1,
				.policy = tpkey_policy,
				.bsve = bsve,
				.ctx_len = 16,
				.ctx = {
					0x54, 0x52, 0x41, 0x4e,
					0x53, 0x50, 0x4f, 0x52,
					0x54, 0x20, 0x4b, 0x45,
					0x59, 0x00, 0x00, 0x00,
				},
			},
		},
	};
	struct hwkm_transaction t_swap_kdf = {
		.cmd = {
			.op = HWKM_OP_SYSTEM_KDF,
			.kdf = {
				.dks = HWKM_SLOT_TZ_SWAP_KEY_SLOT,
				.kdk = HWKM_SLOT_TZ_GENERAL_PURPOSE_SLOT1,
				.policy = swap_key_policy,
				.bsve = bsve,
				.ctx_len = 8,
				.ctx = {
					0x53, 0x57, 0x41, 0x50,
					0x20, 0x4b, 0x45, 0x59,
				},
			},
		},
	};
	struct hwkm_transaction t_clear = {
		.cmd = {
			.op = HWKM_OP_KEY_SLOT_CLEAR,
			.clear = {
				.dks = HWKM_SLOT_TZ_GENERAL_PURPOSE_SLOT1,
				.is_double_key = false,
			},
		},
	};
	TEE_Result res = TEE_ERROR_GENERIC;
	int rc = HWKM_ERR_GENERIC;
	struct hwkm_drv_ctx *drv = hwkm_get_context();

	if (!drv)
		return TEE_ERROR_NOT_SUPPORTED;

	mutex_lock(&drv->hwkm_lock);
	rc = hwkm_run_transactions(HWKM_KEY_DEST_KM_MASTER, 4,
				   (struct hwkm_transaction *const[]){
					&t_keygen, &t_tpkey_kdf,
					&t_swap_kdf, &t_clear });
	if (rc) {
		res = hwkm_to_optee(rc);
		goto out_clear;
	}

	if (t_keygen.rsp.status != HWKM_RSP_ERR_SUCCESS) {
		EMSG("hwkm: initial NIST_KEYGEN failed: %s",
		     hwkm_err2str(t_keygen.rsp.status));
		res = TEE_ERROR_GENERIC;
		goto out_clear;
	}

	if (t_tpkey_kdf.rsp.status != HWKM_RSP_ERR_SUCCESS) {
		EMSG("hwkm: initial TPKEY SYSTEM_KDF failed: %s",
		     hwkm_err2str(t_tpkey_kdf.rsp.status));
		res = TEE_ERROR_GENERIC;
		goto out_clear;
	}

	if (t_swap_kdf.rsp.status != HWKM_RSP_ERR_SUCCESS) {
		EMSG("hwkm: initial SWAP SYSTEM_KDF failed: %s",
		     hwkm_err2str(t_swap_kdf.rsp.status));
		res = TEE_ERROR_GENERIC;
		goto out_clear;
	}

	if (t_clear.rsp.status != HWKM_RSP_ERR_SUCCESS &&
	    t_clear.rsp.status != HWKM_CLEAR_ERR_DKS_SLOT_EMPTY) {
		EMSG("hwkm: initial KEY_SLOT_CLEAR failed: %s",
		     hwkm_err2str(t_clear.rsp.status));
		res = TEE_ERROR_GENERIC;
		goto out;
	}

	res = TEE_SUCCESS;
	goto out;
out_clear:
	/*
	 * If any of the above transactions fail, make an attempt
	 * to clear the TZ_GENERAL_PURPOSE_SLOT1 since it may have
	 * been left with the key material.
	 */
	t_clear.hdl = NULL;
	hwkm_run_transaction(HWKM_KEY_DEST_KM_MASTER, &t_clear);
out:
	mutex_unlock(&drv->hwkm_lock);
	return res;
}

