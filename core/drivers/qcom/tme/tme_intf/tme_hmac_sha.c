// SPDX-License-Identifier: BSD-2-Clause
/*
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * TME use case: HMAC SHA APIs.
 */

#include <drivers/qcom/tme/tme_intf.h>
#include <drivers/qcom/tme/tme_intf_defs.h>
#include <stddef.h>
#include <stdint.h>
#include <string_ext.h>
#include <tee_api_types.h>
#include <util.h>

#include "tme_message.h"
#include "tme_tags.h"

static TEE_Result tme_update_extended_error_info(TmeExtendedErrorInfo *error_info,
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

TEE_Result tme_hmac_sha(TMEHashAlgID_t hash_algo, TmeKID key_id,
			const uint8_t *in_data, size_t in_data_size,
			uint8_t *out_hmac, size_t *out_hmac_len,
			TmeExtendedErrorInfo *error_info)
{
	tmeShaReq_t req = { };
	tmeShaRsp_t rsp = { };
	size_t response_len = sizeof(rsp);
	TEE_Result res = TEE_ERROR_BAD_PARAMETERS;
	size_t hmac_len = 0;

	if (!out_hmac || !out_hmac_len || !error_info)
		return TEE_ERROR_BAD_PARAMETERS;

	req.algorithm = (uint32_t)hash_algo;
	req.keyID = key_id;
	if (in_data && (uintptr_t)in_data > UINT32_MAX)
		return TEE_ERROR_BAD_PARAMETERS;
	req.data = (uint32_t)(uintptr_t)in_data;
	req.dataSize = in_data_size;

	res = tme_transceive_message(TME_MSG_CBOR_TAG_HMAC_SHA,
				     &req, sizeof(req),
				     &rsp, sizeof(rsp),
				     &response_len);
	if (res != TEE_SUCCESS)
		return res;

	if (response_len != sizeof(rsp))
		return TEE_ERROR_GENERIC;

	res = tme_update_extended_error_info(error_info, rsp.info);
	if (res != TEE_SUCCESS)
		return res;

	hmac_len = MIN(*out_hmac_len, (size_t)rsp.outputLen);
	memcpy(out_hmac, rsp.output, hmac_len);
	if (hmac_len != rsp.outputLen)
		return TEE_ERROR_SHORT_BUFFER;

	*out_hmac_len = hmac_len;

	return TEE_SUCCESS;
}
