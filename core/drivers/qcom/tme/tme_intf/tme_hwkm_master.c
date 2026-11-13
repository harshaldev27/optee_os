// SPDX-License-Identifier: BSD-2-Clause
/*
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * TME use case: HWKM master APIs.
 */

#include <drivers/qcom/tme/tme_intf.h>
#include <drivers/qcom/tme/tme_intf_defs.h>
#include <stddef.h>
#include <stdint.h>
#include <tee_api_types.h>

#include "tme_message.h"
#include "tme_tags.h"

static TEE_Result tme_hwkm_update_extended_error_info(TmeExtendedErrorInfo *error_info,
					      TmeExtendedErrorInfo result)
{
	if (!error_info)
		return TEE_ERROR_BAD_PARAMETERS;

	error_info->tme_error_status = result.tme_error_status;
	error_info->seq_error_status = result.seq_error_status;
	error_info->seq_kp_error_status0 = result.seq_kp_error_status0;
	error_info->seq_kp_error_status1 = result.seq_kp_error_status1;
	error_info->seq_rsp_status = result.seq_rsp_status;

	if (error_info->tme_error_status || error_info->seq_error_status ||
	    error_info->seq_kp_error_status0 || error_info->seq_kp_error_status1)
		return TEE_ERROR_GENERIC;

	return TEE_SUCCESS;
}

TEE_Result tme_hwkm_clear_key(TmeKID key_id, TmeExtendedErrorInfo *error_info)
{
	tmeHwkmClearKeyReq_t req = { };
	tmeHwkmClearKeyRsp_t rsp = { };
	size_t response_len = sizeof(rsp);
	TEE_Result res = TEE_ERROR_BAD_PARAMETERS;

	if (!error_info)
		return TEE_ERROR_BAD_PARAMETERS;

	req.cmd.code = TME_HWKM_CMD_CLEAR_KEY;
	req.key_id = key_id;

	res = tme_transceive_message(TME_MSG_CBOR_TAG_HWKM,
				     &req, sizeof(req),
				     &rsp, sizeof(rsp),
				     &response_len);
	if (res != TEE_SUCCESS)
		return res;

	if (response_len != sizeof(rsp))
		return TEE_ERROR_GENERIC;

	return tme_hwkm_update_extended_error_info(error_info, rsp);
}

TEE_Result tme_hwkm_generate_key(TmeKID key_id, TmeKeyPolicy policy,
				 TmeCredSlotId cred_slot,
				 TmeExtendedErrorInfo *error_info)
{
	tmeHwkmGenerateKeyReq_t req = { };
	tmeHwkmGenerateKeyRsp_t rsp = { };
	size_t response_len = sizeof(rsp);
	TEE_Result res = TEE_ERROR_BAD_PARAMETERS;

	if (!error_info)
		return TEE_ERROR_BAD_PARAMETERS;

	req.cmd.code = TME_HWKM_CMD_GENERATE_KEY;
	req.key_id = key_id;
	req.key_policy = policy;
	req.cred_slot = cred_slot;

	res = tme_transceive_message(TME_MSG_CBOR_TAG_HWKM,
				     &req, sizeof(req),
				     &rsp, sizeof(rsp),
				     &response_len);
	if (res != TEE_SUCCESS)
		return res;

	if (response_len != sizeof(rsp))
		return TEE_ERROR_GENERIC;

	return tme_hwkm_update_extended_error_info(error_info, rsp);
}

TEE_Result tme_hwkm_derive_key(TmeKID key_id, TmeKDFSpec kdf_info,
			       TmeCredSlotId cred_slot,
			       TmeDisableOemId disable_oem_id,
			       TmeExtendedErrorInfo *error_info)
{
	tmeHwkmDeriveKeyDisableOemIdReq_t req = { };
	tmeHwkmDeriveKeyRsp_t rsp = { };
	size_t response_len = sizeof(rsp);
	TEE_Result res = TEE_ERROR_BAD_PARAMETERS;

	if (!error_info)
		return TEE_ERROR_BAD_PARAMETERS;

	req.cmd.code = TME_HWKM_CMD_DERIVE_KEY_WITH_DISABLE_OEM_ID;
	req.key_id = key_id;
	req.kdf_info = kdf_info;
	req.cred_slot = cred_slot;
	req.disable_oem_id = disable_oem_id;

	res = tme_transceive_message(TME_MSG_CBOR_TAG_HWKM,
				     &req, sizeof(req),
				     &rsp, sizeof(rsp),
				     &response_len);
	if (res != TEE_SUCCESS)
		return res;

	if (response_len != sizeof(rsp))
		return TEE_ERROR_GENERIC;

	return tme_hwkm_update_extended_error_info(error_info, rsp);
}

TEE_Result tme_hwkm_wrap_key(TmeKID kw_key_id, TmeKID target_key_id,
			     TmeCredSlotId cred_slot,
			     TmeWrappedKey *wrapped,
			     TmeExtendedErrorInfo *error_info)
{
	tmeHwkmWrapKeyReq_t req = { };
	tmeHwkmWrapKeyRsp_t rsp = { };
	size_t response_len = sizeof(rsp);
	TEE_Result res = TEE_ERROR_BAD_PARAMETERS;

	if (!wrapped || !error_info)
		return TEE_ERROR_BAD_PARAMETERS;

	req.cmd.code = TME_HWKM_CMD_WRAP_KEY;
	req.kw_key_id = kw_key_id;
	req.target_key_id = target_key_id;
	req.cred_slot = cred_slot;

	res = tme_transceive_message(TME_MSG_CBOR_TAG_HWKM,
				     &req, sizeof(req),
				     &rsp, sizeof(rsp),
				     &response_len);
	if (res != TEE_SUCCESS)
		return res;

	if (response_len != sizeof(rsp))
		return TEE_ERROR_GENERIC;

	res = tme_hwkm_update_extended_error_info(error_info, rsp.status);
	if (res != TEE_SUCCESS)
		return res;

	*wrapped = rsp.wrapped_key;

	return TEE_SUCCESS;
}

TEE_Result tme_hwkm_unwrap_key(TmeKID key_id, TmeKID kw_key_id,
			       TmeCredSlotId cred_slot,
			       TmeWrappedKey wrapped,
			       TmeExtendedErrorInfo *error_info)
{
	tmeHwkmUnwrapKeyReq_t req = { };
	tmeHwkmUnwrapKeyRsp_t rsp = { };
	size_t response_len = sizeof(rsp);
	TEE_Result res = TEE_ERROR_BAD_PARAMETERS;

	if (!error_info)
		return TEE_ERROR_BAD_PARAMETERS;

	req.cmd.code = TME_HWKM_CMD_UNWRAP_KEY;
	req.key_id = key_id;
	req.kw_key_id = kw_key_id;
	req.wrapped = wrapped;
	req.cred_slot = cred_slot;

	res = tme_transceive_message(TME_MSG_CBOR_TAG_HWKM,
				     &req, sizeof(req),
				     &rsp, sizeof(rsp),
				     &response_len);
	if (res != TEE_SUCCESS)
		return res;

	if (response_len != sizeof(rsp))
		return TEE_ERROR_GENERIC;

	return tme_hwkm_update_extended_error_info(error_info, rsp);
}

TEE_Result tme_hwkm_import_key(TmeKID key_id, TmeKeyPolicy policy,
			       TmePlaintextKey key_material,
			       TmeCredSlotId cred_slot,
			       TmeExtendedErrorInfo *error_info)
{
	tmeHwkmImportKeyReq_t req = { };
	tmeHwkmImportKeyRsp_t rsp = { };
	size_t response_len = sizeof(rsp);
	TEE_Result res = TEE_ERROR_BAD_PARAMETERS;

	if (!error_info)
		return TEE_ERROR_BAD_PARAMETERS;

	req.cmd.code = TME_HWKM_CMD_IMPORT_KEY;
	req.key_id = key_id;
	req.key_policy = policy;
	req.key_material = key_material;
	req.cred_slot = cred_slot;

	res = tme_transceive_message(TME_MSG_CBOR_TAG_HWKM,
				     &req, sizeof(req),
				     &rsp, sizeof(rsp),
				     &response_len);
	if (res != TEE_SUCCESS)
		return res;

	if (response_len != sizeof(rsp))
		return TEE_ERROR_GENERIC;

	return tme_hwkm_update_extended_error_info(error_info, rsp);
}

TEE_Result tme_hwkm_broadcast_transport_key(TmeExtendedErrorInfo *error_info)
{
	tmeHwkmBroadcastTpKeyReq_t req = {
		.cmd.code = TME_HWKM_CMD_BROADCAST_TP_KEY,
	};
	tmeHwkmBroadcastTpKeyRsp_t rsp = { };
	size_t response_len = sizeof(rsp);
	TEE_Result res = TEE_ERROR_BAD_PARAMETERS;

	if (!error_info)
		return TEE_ERROR_BAD_PARAMETERS;

	res = tme_transceive_message(TME_MSG_CBOR_TAG_HWKM,
				     &req, sizeof(req),
				     &rsp, sizeof(rsp),
				     &response_len);
	if (res != TEE_SUCCESS)
		return res;

	if (response_len != sizeof(rsp))
		return TEE_ERROR_GENERIC;

	return tme_hwkm_update_extended_error_info(error_info, rsp);
}

TEE_Result tme_hwkm_clear_credential_slot(TmeCredSlotId cred_slot,
					  TmeExtendedErrorInfo *error_info)
{
	tmeHwkmClearCredentialSlotReq_t req = { };
	tmeHwkmClearCredentialSlotRsp_t rsp = { };
	size_t response_len = sizeof(rsp);
	TEE_Result res = TEE_ERROR_BAD_PARAMETERS;

	if (!error_info)
		return TEE_ERROR_BAD_PARAMETERS;

	req.cmd.code = TME_HWKM_CMD_CLEAR_CREDENTIAL_SLOT;
	req.cred_slot = cred_slot;

	res = tme_transceive_message(TME_MSG_CBOR_TAG_HWKM,
				     &req, sizeof(req),
				     &rsp, sizeof(rsp),
				     &response_len);
	if (res != TEE_SUCCESS)
		return res;

	if (response_len != sizeof(rsp))
		return TEE_ERROR_GENERIC;

	return tme_hwkm_update_extended_error_info(error_info, rsp);
}
