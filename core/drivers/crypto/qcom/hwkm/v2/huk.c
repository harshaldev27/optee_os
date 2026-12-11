// SPDX-License-Identifier: BSD-2-Clause
/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc.
 */

#include <config.h>
#include <drivers/hwkm.h>
#include <drivers/hwkm_errno.h>
#include <drivers/qcom/tme/tme_intf.h>
#include <inttypes.h>
#include <kernel/mutex.h>
#include <kernel/tee_common_otp.h>
#if defined(CFG_CORE_FFA)
#include <kernel/thread_spmc.h>
#endif
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <string_ext.h>
#include <trace.h>

#define HWKM_HUK_SLOT	HWKM_SLOT_TZ_GENERAL_PURPOSE_SLOT1
#define HWKM_HUK_MIX_SLOT	HWKM_SLOT_TZ_MIXING_KEY_SLOT
#define HWKM_HUK_KDF_CTX	"OPTEE_HUK_HWKM_V2"
#define HWKM_HUK_HMAC_CTX	"OPTEE_HUK_HWKM_HMAC"
#define HWKM_HUK_MKS_CTX	"OPTEE_HUK_HWKM_MKS"

static TEE_Result hwkm_huk_derive_mks(void)
{
	struct hwkm_transaction t_clear = {
		.cmd = {
			.op = HWKM_OP_KEY_SLOT_CLEAR,
			.clear = {
				.dks = HWKM_HUK_MIX_SLOT,
				.is_double_key = false,
			},
		},
	};
	struct hwkm_transaction t_kdf = {
		.cmd = {
			.op = HWKM_OP_SYSTEM_KDF,
			.kdf = {
				.dks = HWKM_HUK_MIX_SLOT,
				.kdk = HWKM_SLOT_TZ_SKDK_L2,
				.mks = 0,
				.policy = {
					.km_by_tz_allowed = true,
					.alg_allowed = HWKM_ALGO_AES256_CMAC,
					.enc_allowed = true,
					.dec_allowed = true,
					.key_type = HWKM_KEY_TYPE_GENERIC_KEY,
					.security_lvl = HWKM_KEY_SECURITY_LVL_HW_KEY,
					.hw_destination = HWKM_KEY_DEST_KM_MASTER,
					.key_lineage =
						HWKM_KEY_LINEAGE_NOT_PROVISIONED_UNIQUE,
				},
				.bsve = {
					.enabled = true,
					.km_swc_en = true,
					.km_apps_secure_en = true,
					.km_pk_hash_en =
						IS_ENABLED(CFG_HWKM_V2_HUK_PK_HASH),
				},
				.ctx_len = sizeof(HWKM_HUK_MKS_CTX) - 1,
			},
		},
	};
	int rc = HWKM_ERR_GENERIC;

	memcpy(t_kdf.cmd.kdf.ctx, HWKM_HUK_MKS_CTX, t_kdf.cmd.kdf.ctx_len);

	rc = hwkm_run_transactions(HWKM_KEY_DEST_KM_MASTER, 2,
				   (struct hwkm_transaction *const[]){
					&t_clear, &t_kdf
				   });
	if (rc)
		return hwkm_to_optee(rc);

	if (t_clear.rsp.status != HWKM_RSP_ERR_SUCCESS &&
	    t_clear.rsp.status != HWKM_CLEAR_ERR_DKS_SLOT_EMPTY) {
		EMSG("hwkm: v2 MKS clear failed: %s",
		     hwkm_err2str(t_clear.rsp.status));
		return TEE_ERROR_GENERIC;
	}

	if (t_kdf.rsp.status != HWKM_RSP_ERR_SUCCESS) {
		EMSG("hwkm: v2 MKS derive failed: %s",
		     hwkm_err2str(t_kdf.rsp.status));
		return TEE_ERROR_GENERIC;
	}

	return TEE_SUCCESS;
}

static TEE_Result hwkm_huk_derive_slot(void)
{
	const uint8_t mks_slot = IS_ENABLED(CFG_HWKM_HUK_MIX_SKDK) ?
		HWKM_HUK_MIX_SLOT : 0;
	struct hwkm_transaction t_clear = {
		.cmd = {
			.op = HWKM_OP_KEY_SLOT_CLEAR,
			.clear = {
				.dks = HWKM_HUK_SLOT,
				.is_double_key = false,
			},
		},
	};
	struct hwkm_transaction t_kdf = {
		.cmd = {
			.op = HWKM_OP_SYSTEM_KDF,
			.kdf = {
				.dks = HWKM_HUK_SLOT,
				.kdk = HWKM_SLOT_TZ_UKDK_L2,
				.mks = mks_slot,
				.policy = {
					.km_by_tz_allowed = true,
					.alg_allowed = HWKM_ALGO_SHA256_HMAC,
					.enc_allowed = true,
					.dec_allowed = true,
					.key_type = HWKM_KEY_TYPE_GENERIC_KEY,
					.security_lvl = HWKM_KEY_SECURITY_LVL_HW_KEY,
					.hw_destination = HWKM_KEY_DEST_KM_MASTER,
					.key_lineage =
						HWKM_KEY_LINEAGE_NOT_PROVISIONED_UNIQUE,
				},
				.bsve = {
					.enabled = true,
					.km_swc_en = true,
					.km_apps_secure_en = true,
					.km_mks_en = IS_ENABLED(CFG_HWKM_HUK_MIX_SKDK),
					.km_pk_hash_en =
						IS_ENABLED(CFG_HWKM_V2_HUK_PK_HASH),
				},
				.ctx_len = sizeof(HWKM_HUK_KDF_CTX) - 1,
			},
		},
	};
	int rc = HWKM_ERR_GENERIC;

	memcpy(t_kdf.cmd.kdf.ctx, HWKM_HUK_KDF_CTX, t_kdf.cmd.kdf.ctx_len);
	rc = hwkm_run_transactions(HWKM_KEY_DEST_KM_MASTER, 2,
				   (struct hwkm_transaction *const[]){
					&t_clear, &t_kdf
				   });
	if (rc)
		return hwkm_to_optee(rc);

	if (t_clear.rsp.status != HWKM_RSP_ERR_SUCCESS &&
	    t_clear.rsp.status != HWKM_CLEAR_ERR_DKS_SLOT_EMPTY) {
		EMSG("hwkm: v2 HUK clear failed: %s",
		     hwkm_err2str(t_clear.rsp.status));
		return TEE_ERROR_GENERIC;
	}

	if (t_kdf.rsp.status != HWKM_RSP_ERR_SUCCESS) {
		EMSG("hwkm: v2 HUK derive failed: %s",
		     hwkm_err2str(t_kdf.rsp.status));
		return TEE_ERROR_GENERIC;
	}

	return TEE_SUCCESS;
}

static uint16_t hwkm_huk_get_caller_id(void)
{
#if defined(CFG_CORE_FFA)
	return spmc_own_ffa_id();
#else
	return 0;
#endif
}

static TEE_Result hwkm_huk_hmac(uint8_t out_key[HW_UNIQUE_KEY_LENGTH])
{
	TmeExtendedErrorInfo error = {
		.seq_rsp_status = UINT32_C(0xFFFF),
	};
	uint8_t hmac[TME_HA_SHA256_SIZE] = { };
	size_t hmac_len = sizeof(hmac);
	TEE_Result res = TEE_SUCCESS;
	uint16_t caller_id = 0;
	struct {
		uint16_t ffa_id;
		uint8_t ctx[sizeof(HWKM_HUK_HMAC_CTX) - 1];
	} __packed hctx = {
		.ffa_id = 0,
	};

	caller_id = hwkm_huk_get_caller_id();
	hctx.ffa_id = caller_id;
	memcpy(hctx.ctx, HWKM_HUK_HMAC_CTX, sizeof(hctx.ctx));

	res = tme_hmac_sha(TME_HA_SHA256, HWKM_HUK_SLOT,
			   (const uint8_t *)&hctx, sizeof(hctx),
			   hmac, &hmac_len, &error);
	if (res != TEE_SUCCESS) {
		EMSG("hwkm: v2 HUK HMAC failed: tme=0x%08"PRIx32
		     " seq=0x%08"PRIx32 " kp0=0x%08"PRIx32
		     " kp1=0x%08"PRIx32 " rsp=0x%08"PRIx32,
		     error.tme_error_status, error.seq_error_status,
		     error.seq_kp_error_status0, error.seq_kp_error_status1,
		     error.seq_rsp_status);
		goto out;
	}

	if (hmac_len < HW_UNIQUE_KEY_LENGTH) {
		res = TEE_ERROR_SHORT_BUFFER;
		goto out;
	}

	memcpy(out_key, hmac, HW_UNIQUE_KEY_LENGTH);
out:
	memzero_explicit(hmac, sizeof(hmac));
	memzero_explicit(&hctx, sizeof(hctx));
	return res;
}

TEE_Result tee_otp_get_hw_unique_key(struct tee_hw_unique_key *hwkey)
{
	struct hwkm_drv_ctx *drv = NULL;
	TEE_Result res = TEE_SUCCESS;

	if (!hwkey)
		return TEE_ERROR_BAD_PARAMETERS;

	drv = hwkm_get_context();
	if (!drv)
		return TEE_ERROR_NOT_SUPPORTED;

	mutex_lock(&drv->hwkm_lock);

	if (drv->hwkm_huk_ready) {
		memcpy(hwkey->data, drv->hwkm_huk, HW_UNIQUE_KEY_LENGTH);
		goto out;
	}

	if (IS_ENABLED(CFG_HWKM_HUK_MIX_SKDK)) {
		res = hwkm_huk_derive_mks();
		if (res)
			goto out;
	}

	res = hwkm_huk_derive_slot();
	if (res)
		goto out;

	res = hwkm_huk_hmac(drv->hwkm_huk);
	if (res)
		goto out;

	drv->hwkm_huk_ready = true;
	memcpy(hwkey->data, drv->hwkm_huk, HW_UNIQUE_KEY_LENGTH);

out:
	mutex_unlock(&drv->hwkm_lock);
	return res;
}
