// SPDX-License-Identifier: BSD-2-Clause
/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc.
 */

#include <drivers/qcom/tme/tme_intf.h>
#include <hwkm_cmd.h>
#include <hwkm_transaction.h>
#include <inttypes.h>
#include <string.h>
#include <string_ext.h>
#include <trace.h>
#include <util.h>

#define HWKM_TME_SEQ_RSP_INITIAL_VALUE	UINT32_C(0xFFFF)

/*
 * Use TME key-policy v4 bit layout for hwkm_key_policy <-> TmeKeyPolicy
 * conversion.
 */

/* Sequencer L2 profile IDs expected by TME for derive_key requests. */
#define HWKM_TME_KID_L2_ENTIPPROT	UINT32_C(2)
#define HWKM_TME_KID_L2_CHIPATTSVC	UINT32_C(3)
#define HWKM_TME_KID_L2_CLIENTEXTSVC	UINT32_C(4)

static int hwkm_slave_import(struct hwkm_transaction *t)
{
	uint32_t cmd[HWKM_OP_KEY_UNWRAP_IMPORT_CMD_WORDS] = { };
	uint32_t rsp[HWKM_OP_KEY_UNWRAP_IMPORT_RSP_WORDS] = { };
	size_t payload_capacity = sizeof(cmd) -
		(HWKM_OPERATION_INFO_WORDS * sizeof(cmd[0]));
	size_t payload_len = MIN(payload_capacity, sizeof(t->cmd.unwrap.wkb));
	int rc = HWKM_ERR_GENERIC;

	hwkm_pack_op_info(&cmd[0], HWKM_OP_KEY_UNWRAP_IMPORT,
			  t->cmd.unwrap.dks, t->cmd.unwrap.kwk,
			  false, 0, ARRAY_SIZE(cmd));
	memcpy(&cmd[HWKM_OPERATION_INFO_WORDS], t->cmd.unwrap.wkb, payload_len);

	rc = run_transaction(t, cmd, ARRAY_SIZE(cmd), rsp, ARRAY_SIZE(rsp));
	if (rc == HWKM_SUCCESS)
		t->rsp.status = rsp[HWKM_OP_KEY_UNWRAP_IMPORT_RSP_ERR_IDX];

	memzero_explicit(cmd, sizeof(cmd));
	memzero_explicit(rsp, sizeof(rsp));
	return rc;
}

static int hwkm_slave_clear(struct hwkm_transaction *t)
{
	uint32_t cmd[HWKM_OP_KEY_SLOT_CLEAR_CMD_WORDS] = { };
	uint32_t rsp[HWKM_OP_KEY_SLOT_CLEAR_RSP_WORDS] = { };
	int rc = HWKM_ERR_GENERIC;

	hwkm_pack_op_info(&cmd[0], HWKM_OP_KEY_SLOT_CLEAR,
			  t->cmd.clear.dks, 0,
			  t->cmd.clear.is_double_key, 0,
			  ARRAY_SIZE(cmd));

	rc = run_transaction(t, cmd, ARRAY_SIZE(cmd), rsp, ARRAY_SIZE(rsp));
	if (rc == HWKM_SUCCESS)
		t->rsp.status = rsp[HWKM_OP_KEY_SLOT_CLEAR_RSP_ERR_IDX];

	memzero_explicit(cmd, sizeof(cmd));
	memzero_explicit(rsp, sizeof(rsp));
	return rc;
}

static int hwkm_aggregate_error_info(const TmeExtendedErrorInfo *error,
				     bool *safe_to_continue,
				     enum hwkm_op op)
{
	*safe_to_continue = true;

	if (error->tme_error_status || error->seq_error_status ||
	    error->seq_kp_error_status0 || error->seq_kp_error_status1) {
		EMSG("hwkm: tme err: op=%u tme=0x%08"PRIx32" seq=0x%08"PRIx32
		     " kp0=0x%08"PRIx32" kp1=0x%08"PRIx32" rsp=0x%08"PRIx32,
		     op, error->tme_error_status, error->seq_error_status,
		     error->seq_kp_error_status0, error->seq_kp_error_status1,
		     error->seq_rsp_status);

		return HWKM_ERR_GENERIC;
	}

	if (error->seq_rsp_status == HWKM_TME_SEQ_RSP_INITIAL_VALUE) {
		EMSG("hwkm: tme timeout: op=%u seq_rsp_status=0x%08"PRIx32,
		     op, error->seq_rsp_status);
		if (safe_to_continue)
			*safe_to_continue = false;
	}

	return HWKM_ERR_GENERIC;
}

static int hwkm_serialize_policy(TmeKeyPolicy *out,
				 const struct hwkm_key_policy *policy)
{
	if (!out || !policy)
		return HWKM_ERR_INVALID_ARG;

	memset(out, 0, sizeof(*out));

	/* Keys created by OP-TEE/HWKM are TZ-owned. */
	out->low |= TME_KO_TZ;

	out->low |= policy->alg_allowed;
	out->low |= policy->security_lvl;
	out->low |= policy->key_type;
	out->low |= policy->key_lineage;

	out->high |= policy->wrap_with_tpkey_allowed ? TME_KWC_Wrappable_KTP : 0U;
	out->high |= policy->wrap_export_allowed ? TME_KWC_Wrappable_KWK : 0U;
	out->high |= policy->swap_export_allowed ? TME_KWC_Wrappable_KSK : 0U;

	out->high |= policy->hw_destination;

	out->high |= policy->km_by_spu_allowed ? TME_KAU_SPU : 0U;
	out->high |= policy->km_by_tz_allowed ? TME_KAU_TZ : 0U;
	out->high |= policy->km_by_modem_allowed ? TME_KAU_MDM : 0U;
	out->high |= policy->km_by_nsec_allowed ? TME_KAU_HLOS_HYP : 0U;
	out->high |= policy->km_by_tme_allowed ?
		(TME_KAU_TME_HW | TME_KAU_TME_FW) : 0U;
	if (policy->hw_destination == HWKM_KEY_DEST_KM_MASTER)
		out->high |= TME_KAU_TZ;

	out->high |= TME_KPV_Version;

	switch (policy->alg_allowed) {
	case HWKM_ALGO_AES128_ECB:
	case HWKM_ALGO_AES256_ECB:
	case HWKM_ALGO_DES_ECB:
	case HWKM_ALGO_TDES_ECB:
	case HWKM_ALGO_AES128_CBC:
	case HWKM_ALGO_AES256_CBC:
	case HWKM_ALGO_DES_CBC:
	case HWKM_ALGO_TDES_CBC:
	case HWKM_ALGO_AES128_CCM_TC:
	case HWKM_ALGO_AES128_CCM_NTC:
	case HWKM_ALGO_AES256_CCM_TC:
	case HWKM_ALGO_AES256_CCM_NTC:
	case HWKM_ALGO_AES256_SIV:
	case HWKM_ALGO_AES128_CTR:
	case HWKM_ALGO_AES256_CTR:
	case HWKM_ALGO_AES128_XTS:
	case HWKM_ALGO_AES256_XTS:
	case HWKM_ALGO_AES128_GCM:
	case HWKM_ALGO_AES256_GCM:
	case HWKM_ALGO_KASUMI:
	case HWKM_ALGO_SNOW3G:
	case HWKM_ALGO_ZUC:
	case HWKM_ALGO_PRINCE:
	case HWKM_ALGO_SIPHASH:
		out->low |= policy->enc_allowed ? TME_KOP_Encryption : 0U;
		out->low |= policy->dec_allowed ? TME_KOP_Decryption : 0U;
		break;
	case HWKM_ALGO_SHA1_HMAC:
	case HWKM_ALGO_SHA256_HMAC:
	case HWKM_ALGO_SHA384_HMAC:
	case HWKM_ALGO_SHA512_HMAC:
		out->low |= TME_KOP_MAC;
		break;
	case HWKM_ALGO_AES128_CMAC:
	case HWKM_ALGO_AES256_CMAC:
		out->low |= TME_KOP_CMACSign | TME_KOP_CMACVerify;
		break;
	case HWKM_ALGO_KDF_NIST:
		out->low |= TME_KOP_NISTDerive;
		break;
	case HWKM_ALGO_KDF_HKDF:
	case HWKM_ALGO_HKDF_256:
	case HWKM_ALGO_HKDF_384:
	case HWKM_ALGO_HKDF_512:
		out->low |= 0U;
		break;
	case HWKM_ALGO_ECDSA_P224_NIST:
	case HWKM_ALGO_ECDSA_P256_NIST:
	case HWKM_ALGO_ECDSA_P384_NIST:
	case HWKM_ALGO_ECDSA_P521_NIST:
	case HWKM_ALGO_ECDSA_P224_BP:
	case HWKM_ALGO_ECDSA_P256_BP:
	case HWKM_ALGO_ECDSA_P384_BP:
	case HWKM_ALGO_ECDSA_P512_BP:
	case HWKM_ALGO_EDDSA_25519:
		out->low |= TME_KOP_ECDSASign;
		break;
	case HWKM_ALGO_ECDH_P224_NIST:
	case HWKM_ALGO_ECDH_P256_NIST:
	case HWKM_ALGO_ECDH_P384_NIST:
	case HWKM_ALGO_ECDH_P521_NIST:
	case HWKM_ALGO_ECDH_P224_BP:
	case HWKM_ALGO_ECDH_P256_BP:
	case HWKM_ALGO_ECDH_P384_BP:
	case HWKM_ALGO_ECDH_P512_BP:
		out->low |= TME_KOP_ECDHSharedSecret;
		break;
	default:
		return HWKM_ERR_INVALID_ARG;
	}

	return HWKM_SUCCESS;
}

static void hwkm_fill_kdf_spec(TmeKDFSpec *kdfspec,
			      const struct hwkm_kdf_cmd *kdf)
{
	if (!kdfspec || !kdf)
		return;

	memset(kdfspec, 0, sizeof(*kdfspec));
	kdfspec->input_key = kdf->kdk;
	kdfspec->mix_key = kdf->mks;
	kdfspec->kdf_algo = TME_KAL_KDF_NIST;

	switch (kdf->kdk) {
	case HWKM_SLOT_TZ_NKDK_L2:
		kdfspec->l2_key = HWKM_TME_KID_L2_ENTIPPROT;
		break;
	case HWKM_SLOT_TZ_PKDK_L2:
		kdfspec->l2_key = HWKM_TME_KID_L2_CHIPATTSVC;
		break;
	case HWKM_SLOT_TZ_UKDK_L2:
		kdfspec->l2_key = HWKM_TME_KID_L2_CLIENTEXTSVC;
		break;
	default:
		kdfspec->l2_key = 0U;
		break;
	}

	kdfspec->security_context |=
		kdf->bsve.km_child_key_policy_en ? TME_KSC_ChildKeyPolicy : 0U;
	kdfspec->security_context |= kdf->bsve.km_swc_en ? TME_KSC_SWContext : 0U;
	kdfspec->security_context |=
		kdf->bsve.km_boot_stage_otp_en ? TME_KSC_BootStageOTP : 0U;
	kdfspec->security_context |= kdf->bsve.km_mks_en ? TME_KSC_MixingKey : 0U;
	kdfspec->security_context |=
		kdf->bsve.km_lcm_fuse_en ? TME_KSC_TMELifecycleState : 0U;
	kdfspec->security_context |=
		kdf->bsve.km_apps_secure_en ?
		(TME_KSC_SOCSecBootState | TME_KSC_SOCDebugState) : 0U;
	kdfspec->security_context |=
		kdf->bsve.km_pk_hash_en ? TME_KSC_OEMMRCHash : 0U;

	if (kdf->ctx_len) {
		kdfspec->sw_context_length =
			MIN((uint32_t)kdf->ctx_len, TME_KDF_SW_CONTEXT_BYTES_MAX);
		memcpy(kdfspec->sw_context, kdf->ctx, kdfspec->sw_context_length);
	}

	if (!kdf->salt_len) {
		/* Hard-coded TZ-specific label, matching QTEE default behavior. */
		static const uint8_t hwkm_default_salt_label[] = {
			0x51, 0x54, 0x45, 0x45, 0x20, 0x44, 0x65, 0x72,
			0x69, 0x76, 0x65, 0x64, 0x20, 0x48, 0x57, 0x20,
			0x4b, 0x65, 0x79, 0x20, 0x4d, 0x61, 0x6e, 0x61,
			0x67, 0x65, 0x72, 0x20, 0x4b, 0x65, 0x79, 0x20,
			0x4c, 0x61, 0x62, 0x65, 0x6c, 0x00, 0x00, 0x00,
		};

		kdfspec->salt_label_length = MIN((uint32_t)sizeof(hwkm_default_salt_label),
						TME_KDF_SALT_LABEL_BYTES_MAX);
		memcpy(kdfspec->salt_label, hwkm_default_salt_label,
		       kdfspec->salt_label_length);
	} else {
		kdfspec->salt_label_length =
			MIN((uint32_t)kdf->salt_len, TME_KDF_SALT_LABEL_BYTES_MAX);
		memcpy(kdfspec->salt_label, kdf->salt,
		       kdfspec->salt_label_length);
	}
}

int hwkm_nist_keygen_handle(struct hwkm_transaction *t)
{
	TmeExtendedErrorInfo error = {
		.seq_rsp_status = HWKM_TME_SEQ_RSP_INITIAL_VALUE,
	};
	TmeKeyPolicy policy = { };
	TEE_Result res = TEE_SUCCESS;
	int rc = HWKM_SUCCESS;
	bool safe_to_continue = true;

	if (!t || !t->hdl)
		return HWKM_ERR_INVALID_ARG;

	rc = hwkm_serialize_policy(&policy, &t->cmd.keygen.policy);
	if (rc)
		return rc;

	res = tme_hwkm_generate_key(t->cmd.keygen.dks, policy,
				    TME_CRED_SLOT_ID_NONE, &error);
	if (res)
		rc = hwkm_aggregate_error_info(&error, &safe_to_continue,
					       t->cmd.op);

	t->rsp.status = rc;
	return safe_to_continue ? HWKM_SUCCESS : HWKM_ERR_GENERIC;
}

int hwkm_system_kdf_handle(struct hwkm_transaction *t)
{
	TmeExtendedErrorInfo error = {
		.seq_rsp_status = HWKM_TME_SEQ_RSP_INITIAL_VALUE,
	};
	TmeKDFSpec kdfspec = { };
	TEE_Result res = TEE_SUCCESS;
	int rc = HWKM_SUCCESS;
	bool safe_to_continue = true;

	if (!t || !t->hdl)
		return HWKM_ERR_INVALID_ARG;

	if (t->cmd.kdf.ctx_len > sizeof(t->cmd.kdf.ctx))
		return HWKM_ERR_INVALID_ARG;

	if (t->cmd.kdf.salt_len > sizeof(t->cmd.kdf.salt))
		return HWKM_ERR_INVALID_ARG;

	rc = hwkm_serialize_policy(&kdfspec.policy, &t->cmd.kdf.policy);
	if (rc)
		return rc;

	hwkm_fill_kdf_spec(&kdfspec, &t->cmd.kdf);

	res = tme_hwkm_derive_key(t->cmd.kdf.dks, kdfspec,
				  TME_CRED_SLOT_ID_NONE,
				  TME_ENABLE_OEM_ID, &error);
	if (res)
		rc = hwkm_aggregate_error_info(&error, &safe_to_continue,
					       t->cmd.op);

	t->rsp.status = rc;
	return safe_to_continue ? HWKM_SUCCESS : HWKM_ERR_GENERIC;
}

int hwkm_key_wrap_export_handle(struct hwkm_transaction *t)
{
	TmeExtendedErrorInfo error = {
		.seq_rsp_status = HWKM_TME_SEQ_RSP_INITIAL_VALUE,
	};
	TmeWrappedKey blob = { };
	TEE_Result res = TEE_SUCCESS;
	int rc = HWKM_SUCCESS;
	bool safe_to_continue = true;

	if (!t || !t->hdl)
		return HWKM_ERR_INVALID_ARG;

	res = tme_hwkm_wrap_key(t->cmd.wrap.kwk, t->cmd.wrap.sks,
				TME_CRED_SLOT_ID_NONE, &blob, &error);
	if (res) {
		rc = hwkm_aggregate_error_info(&error, &safe_to_continue,
					       t->cmd.op);
	} else {
		memcpy(t->rsp.wrap.wkb, blob.key,
		       MIN((size_t)blob.length,
			   sizeof(t->rsp.wrap.wkb)));
	}

	memzero_explicit(blob.key, sizeof(blob.key));
	t->rsp.status = rc;
	return safe_to_continue ? HWKM_SUCCESS : HWKM_ERR_GENERIC;
}

int hwkm_key_unwrap_import_handle(struct hwkm_transaction *t)
{
	TmeExtendedErrorInfo error = {
		.seq_rsp_status = HWKM_TME_SEQ_RSP_INITIAL_VALUE,
	};
	TmeWrappedKey blob = { };
	TEE_Result res = TEE_SUCCESS;
	int rc = HWKM_SUCCESS;
	bool safe_to_continue = true;

	if (!t || !t->hdl)
		return HWKM_ERR_INVALID_ARG;

	if (t->hdl->dest != HWKM_KEY_DEST_KM_MASTER)
		return hwkm_slave_import(t);

	blob.length = MIN((uint32_t)sizeof(blob.key),
			  (uint32_t)sizeof(t->cmd.unwrap.wkb));
	memcpy(blob.key, t->cmd.unwrap.wkb, blob.length);

	res = tme_hwkm_unwrap_key(t->cmd.unwrap.dks, t->cmd.unwrap.kwk,
				  TME_CRED_SLOT_ID_NONE,
				  blob, &error);
	if (res)
		rc = hwkm_aggregate_error_info(&error, &safe_to_continue,
					      t->cmd.op);

	memzero_explicit(blob.key, sizeof(blob.key));
	t->rsp.status = rc;
	return safe_to_continue ? HWKM_SUCCESS : HWKM_ERR_GENERIC;
}

int hwkm_key_slot_clear_handle(struct hwkm_transaction *t)
{
	TmeExtendedErrorInfo error = {
		.seq_rsp_status = HWKM_TME_SEQ_RSP_INITIAL_VALUE,
	};
	TEE_Result res = TEE_SUCCESS;
	int rc = HWKM_SUCCESS;
	bool safe_to_continue = true;

	if (!t || !t->hdl)
		return HWKM_ERR_INVALID_ARG;

	if (t->hdl->dest != HWKM_KEY_DEST_KM_MASTER)
		return hwkm_slave_clear(t);

	res = tme_hwkm_clear_key(t->cmd.clear.dks, &error);
	if (res)
		rc = hwkm_aggregate_error_info(&error, &safe_to_continue,
					      t->cmd.op);

	t->rsp.status = rc;
	return safe_to_continue ? HWKM_SUCCESS : HWKM_ERR_GENERIC;
}

int hwkm_key_slot_rdwr_handle(struct hwkm_transaction *t)
{
	TmeExtendedErrorInfo error = {
		.seq_rsp_status = HWKM_TME_SEQ_RSP_INITIAL_VALUE,
	};
	TmeKeyPolicy policy = { };
	TmePlaintextKey key = { };
	TEE_Result res = TEE_SUCCESS;
	int rc = HWKM_SUCCESS;
	bool safe_to_continue = true;

	if (!t || !t->hdl)
		return HWKM_ERR_INVALID_ARG;

	/* HWKM v2 TME path only supports key write/import, not plaintext read. */
	if (!t->cmd.rdwr.is_write)
		return HWKM_ERR_NOT_SUPPORTED;

	rc = hwkm_serialize_policy(&policy, &t->cmd.rdwr.policy);
	if (rc)
		return rc;

	key.length = MIN((uint32_t)sizeof(t->cmd.rdwr.key),
			 (uint32_t)sizeof(key.key));
	memcpy(key.key, t->cmd.rdwr.key, key.length);

	res = tme_hwkm_import_key(t->cmd.rdwr.slot, policy, key,
				  TME_CRED_SLOT_ID_NONE, &error);
	if (res)
		rc = hwkm_aggregate_error_info(&error, &safe_to_continue,
					      t->cmd.op);

	memzero_explicit(key.key, sizeof(key.key));
	t->rsp.status = rc;
	return safe_to_continue ? HWKM_SUCCESS : HWKM_ERR_GENERIC;
}

int hwkm_set_tpkey_handle(struct hwkm_transaction *t)
{
	TmeExtendedErrorInfo error = {
		.seq_rsp_status = HWKM_TME_SEQ_RSP_INITIAL_VALUE,
	};
	TEE_Result res = TEE_SUCCESS;
	int rc = HWKM_SUCCESS;
	bool safe_to_continue = true;

	if (!t || !t->hdl)
		return HWKM_ERR_INVALID_ARG;

	if (t->hdl->dest != HWKM_KEY_DEST_KM_MASTER)
		return HWKM_ERR_INVALID_DEST;

	res = tme_hwkm_broadcast_transport_key(&error);
	if (res)
		rc = hwkm_aggregate_error_info(&error, &safe_to_continue,
					      t->cmd.op);

	t->rsp.status = rc;
	return safe_to_continue ? HWKM_SUCCESS : HWKM_ERR_GENERIC;
}
