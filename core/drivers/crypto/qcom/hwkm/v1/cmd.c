// SPDX-License-Identifier: BSD-2-Clause
/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc.
 */

#include <assert.h>
#include <hwkm_cmd.h>
#include <hwkm_transaction.h>
#include <string.h>
#include <string_ext.h>
#include <util.h>

/*
 * Command packet format:
 * Each command starts with a CMD[0] operation-info word that encodes the
 * opcode, slot indices, flags, and total packet length. Subsequent words
 * carry the policy, BSVE, software context, and a CRC word (always 0 while
 * CRC checking is disabled).
 */

static_assert(HWKM_OP_NIST_KEYGEN == 0x0);
static_assert(HWKM_OP_SYSTEM_KDF == 0x1);
static_assert(HWKM_OP_KEY_WRAP_EXPORT == 0x3);
static_assert(HWKM_OP_KEY_UNWRAP_IMPORT == 0x4);
static_assert(HWKM_OP_KEY_SLOT_CLEAR == 0x5);
static_assert(HWKM_OP_KEY_SLOT_RDWR == 0x6);
static_assert(HWKM_OP_SET_TPKEY == 0x7);

/* Command and response formats. */

/* Shared macros: */

#define HWKM_KEY_POLICY_WORDS		2
#define HWKM_BSVE_WORDS			3
#define HWKM_KEY_BLOB_WORDS		17
#define HWKM_SOFTWARE_CONTEXT_WORDS	16
#define HWKM_KEY_RDWR_WORDS		8

static_assert(HWKM_KEY_BLOB_WORDS * sizeof(uint32_t) == HWKM_MAX_BLOB_SIZE);
static_assert(HWKM_SOFTWARE_CONTEXT_WORDS * sizeof(uint32_t) ==
	HWKM_MAX_CTX_SIZE);
static_assert(HWKM_KEY_RDWR_WORDS * sizeof(uint32_t) == HWKM_MAX_KEY_SIZE);

/*
 * HWKM_OP_NIST_KEYGEN - Generate a fresh key into a slot via hardware PRNG.
 *
 *   CMD[0] = Operation info.
 *   CMD[1:2] = Policy.
 *   CMD[3] = CRC (disabled).
 *
 *   RSP[0] = Unused.
 *   RSP[HWKM_OP_NIST_KEYGEN_RSP_ERR_IDX] = Error status.
 */
#define HWKM_OP_NIST_KEYGEN_CMD_WORDS	4	/* CMD[0] + policy + CRC. */
#define HWKM_OP_NIST_KEYGEN_RSP_WORDS	2	/* RSP[0:1]. */
#define HWKM_OP_NIST_KEYGEN_RSP_ERR_IDX	1

/*
 * HWKM_OP_SYSTEM_KDF - Derive a child key from a KDK slot via hardware KDF.
 *
 *   CMD[0] = Operation info.
 *   CMD[1:2] = Policy.
 *   CMD[3] = BSVE[0] if bsve is enabled, 0 otherwise.
 *   CMD[4:5] = BSVE[1:2] only if bsve is enabled.
 *   CMD[n:n + m] = Software Context (SC), where n = 4 or 6 depending on BSVE,
 *                  and m is SC length.
 *   CMD[n + m + 1] = CRC (disabled).
 *
 *   RSP[0] = Unused.
 *   RSP[HWKM_OP_SYSTEM_KDF_RSP_ERR_IDX] = Error status.
 */
/* CMD[0] + policy + BSVE[0] + CRC (minimum, excluding context). */
#define HWKM_OP_SYSTEM_KDF_CMD_WORDS	4
#define HWKM_OP_SYSTEM_KDF_RSP_WORDS	2	/* RSP[0:1]. */
#define HWKM_OP_SYSTEM_KDF_RSP_ERR_IDX	1

/*
 * HWKM_OP_KEY_WRAP_EXPORT - Encrypt a slot under a KWK/KSK and return the blob.
 *
 *   CMD[0] = Operation info.
 *   CMD[1:3] = BSVE.
 *   CMD[4] = CRC (disabled).
 *
 *   RSP[0] = Unused.
 *   RSP[1] = Error status.
 *   RSP[HWKM_OP_KEY_WRAP_EXPORT_RSP_BLOB_IDX:
 *       HWKM_OP_KEY_WRAP_EXPORT_RSP_BLOB_IDX + HWKM_KEY_BLOB_WORDS - 1]
 *        = Wrapped Key Blob.
 */
/* CMD[0] + BSVE + CRC. */
#define HWKM_OP_KEY_WRAP_EXPORT_CMD_WORDS	5
#define HWKM_OP_KEY_WRAP_EXPORT_RSP_WORDS	19	/* RSP[0:1] + blob. */
#define HWKM_OP_KEY_WRAP_EXPORT_RSP_ERR_IDX	1
#define HWKM_OP_KEY_WRAP_EXPORT_RSP_BLOB_IDX 2

/*
 * HWKM_OP_KEY_SLOT_RDWR - Read or write raw key material for a SW_KEY slot.
 *
 *   CMD[0] = Operation info.
 *   CMD[1:2] = Written policy (0 if read).
 *   CMD[3:10] = Written key value (0 if read).
 *   CMD[11] = CRC (disabled).
 *
 *   RSP[0] = Unused.
 *   RSP[HWKM_OP_KEY_SLOT_RDWR_RSP_ERR_IDX] = Error status.
 *   RSP[HWKM_OP_KEY_SLOT_RDWR_RSP_POLICY_IDX:
 *       HWKM_OP_KEY_SLOT_RDWR_RSP_POLICY_IDX + HWKM_KEY_POLICY_WORDS - 1]
 *        = Read policy (0 if write).
 *   RSP[HWKM_OP_KEY_SLOT_RDWR_RSP_READ_KEY_IDX:
 *       HWKM_OP_KEY_SLOT_RDWR_RSP_READ_KEY_IDX + HWKM_KEY_RDWR_WORDS -1]
 *        = Read key value (0 if write).
 */
/* CMD[0] + policy + key + CRC. */
#define HWKM_OP_KEY_SLOT_RDWR_CMD_WORDS		12
/* RSP[0:1] + policy + key. */
#define HWKM_OP_KEY_SLOT_RDWR_RSP_WORDS		12
#define HWKM_OP_KEY_SLOT_RDWR_RSP_ERR_IDX	1
#define HWKM_OP_KEY_SLOT_RDWR_RSP_POLICY_IDX	2
#define HWKM_OP_KEY_SLOT_RDWR_RSP_READ_KEY_IDX	4

/*
 * HWKM_OP_SET_TPKEY - Install a slot as the active transport protection key.
 *
 *   CMD[0] = Operation info.
 *   CMD[1] = CRC (disabled).
 *
 *   RSP[0] = Unused.
 *   RSP[HWKM_OP_SET_TPKEY_RSP_ERR_IDX] = Error status.
 */
#define HWKM_OP_SET_TPKEY_CMD_WORDS	2	/* CMD[0] + CRC. */
#define HWKM_OP_SET_TPKEY_RSP_WORDS	2	/* RSP[0:1]. */
#define HWKM_OP_SET_TPKEY_RSP_ERR_IDX	1

/* Key policy - HWKM_KEY_POLICY_WORDS words. */
#define HWKM_KEY_POL_WRAP_WITH_TPKEY	BIT(2)
#define HWKM_KEY_POL_HW_DEST_MASK	GENMASK_32(6, 3)
#define HWKM_KEY_POL_SEC_LVL_MASK	GENMASK_32(10, 9)
#define HWKM_KEY_POL_SWAP_EXPORT	BIT(11)
#define HWKM_KEY_POL_WRAP_EXPORT	BIT(12)
#define HWKM_KEY_POL_KEY_TYPE_MASK	GENMASK_32(15, 13)
#define HWKM_KEY_POL_KDF_DEPTH_MASK	GENMASK_32(23, 16)
#define HWKM_KEY_POL_DECRYPT		BIT(24)
#define HWKM_KEY_POL_ENCRYPT		BIT(25)
#define HWKM_KEY_POL_ALG_MASK		GENMASK_32(31, 26)
#define HWKM_KEY_POL_KM_BY_TZ		BIT(0)
#define HWKM_KEY_POL_KM_BY_NSEC		BIT(1)
#define HWKM_KEY_POL_KM_BY_MODEM	BIT(2)
#define HWKM_KEY_POL_KM_BY_SPU		BIT(3)

/* Wrapping BSVE - HWKM_BSVE_WORDS words, word 0 only (words 1:2 reserved). */
#define HWKM_WRAP_BSVE_KEY_POL_VER	BIT(0)
#define HWKM_WRAP_BSVE_APPS_SEC		BIT(1)
#define HWKM_WRAP_BSVE_MSA_SEC		BIT(2)
#define HWKM_WRAP_BSVE_LCM_FUSE_ROW	BIT(3)
#define HWKM_WRAP_BSVE_BOOT_STAGE_OTP	BIT(4)

/* KDF BSVE - HWKM_BSVE_WORDS words. */
#define HWKM_KDF_BSVE_MKS		GENMASK_32(7, 0)
#define HWKM_KDF_BSVE_KEY_POL_VER	BIT(8)
#define HWKM_KDF_BSVE_APPS_SEC		BIT(9)
#define HWKM_KDF_BSVE_MSA_SEC		BIT(10)
#define HWKM_KDF_BSVE_LCM_FUSE_ROW	BIT(11)
#define HWKM_KDF_BSVE_BOOT_STAGE_OTP	BIT(12)
#define HWKM_KDF_BSVE_SWC		BIT(13)
#define HWKM_KDF_BSVE_CHILD_KEY_POL	BIT(14)
#define HWKM_KDF_BSVE_MKS_EN		BIT(15)

static void hwkm_pack_key_policy(uint32_t dst[HWKM_KEY_POLICY_WORDS],
				 const struct hwkm_key_policy *src)
{
	memset(dst, 0, HWKM_KEY_POLICY_WORDS * sizeof(uint32_t));
	/* Word 0: */
	hwkm_pack(&dst[0], src->wrap_with_tpkey_allowed,
		  HWKM_KEY_POL_WRAP_WITH_TPKEY);
	hwkm_pack(&dst[0], src->hw_destination, HWKM_KEY_POL_HW_DEST_MASK);
	hwkm_pack(&dst[0], src->security_lvl, HWKM_KEY_POL_SEC_LVL_MASK);
	hwkm_pack(&dst[0], src->swap_export_allowed, HWKM_KEY_POL_SWAP_EXPORT);
	hwkm_pack(&dst[0], src->wrap_export_allowed, HWKM_KEY_POL_WRAP_EXPORT);
	hwkm_pack(&dst[0], src->key_type, HWKM_KEY_POL_KEY_TYPE_MASK);
	hwkm_pack(&dst[0], src->kdf_depth, HWKM_KEY_POL_KDF_DEPTH_MASK);
	hwkm_pack(&dst[0], src->dec_allowed, HWKM_KEY_POL_DECRYPT);
	hwkm_pack(&dst[0], src->enc_allowed, HWKM_KEY_POL_ENCRYPT);
	hwkm_pack(&dst[0], src->alg_allowed, HWKM_KEY_POL_ALG_MASK);
	/* Word 1: */
	hwkm_pack(&dst[1], src->km_by_tz_allowed, HWKM_KEY_POL_KM_BY_TZ);
	hwkm_pack(&dst[1], src->km_by_nsec_allowed, HWKM_KEY_POL_KM_BY_NSEC);
	hwkm_pack(&dst[1], src->km_by_modem_allowed, HWKM_KEY_POL_KM_BY_MODEM);
	hwkm_pack(&dst[1], src->km_by_spu_allowed, HWKM_KEY_POL_KM_BY_SPU);
}

static void hwkm_unpack_key_policy(struct hwkm_key_policy *dst,
				   const uint32_t src[HWKM_KEY_POLICY_WORDS])
{
	memset(dst, 0, sizeof(*dst));
	/* Word 0: */
	hwkm_unpack(dst->wrap_with_tpkey_allowed, src[0],
		    HWKM_KEY_POL_WRAP_WITH_TPKEY);
	hwkm_unpack(dst->hw_destination, src[0], HWKM_KEY_POL_HW_DEST_MASK);
	hwkm_unpack(dst->security_lvl, src[0], HWKM_KEY_POL_SEC_LVL_MASK);
	hwkm_unpack(dst->swap_export_allowed, src[0], HWKM_KEY_POL_SWAP_EXPORT);
	hwkm_unpack(dst->wrap_export_allowed, src[0], HWKM_KEY_POL_WRAP_EXPORT);
	hwkm_unpack(dst->key_type, src[0], HWKM_KEY_POL_KEY_TYPE_MASK);
	hwkm_unpack(dst->kdf_depth, src[0], HWKM_KEY_POL_KDF_DEPTH_MASK);
	hwkm_unpack(dst->dec_allowed, src[0], HWKM_KEY_POL_DECRYPT);
	hwkm_unpack(dst->enc_allowed, src[0], HWKM_KEY_POL_ENCRYPT);
	hwkm_unpack(dst->alg_allowed, src[0], HWKM_KEY_POL_ALG_MASK);
	/* Word 1: */
	hwkm_unpack(dst->km_by_tz_allowed, src[1], HWKM_KEY_POL_KM_BY_TZ);
	hwkm_unpack(dst->km_by_nsec_allowed, src[1], HWKM_KEY_POL_KM_BY_NSEC);
	hwkm_unpack(dst->km_by_modem_allowed, src[1], HWKM_KEY_POL_KM_BY_MODEM);
	hwkm_unpack(dst->km_by_spu_allowed, src[1], HWKM_KEY_POL_KM_BY_SPU);
}

/* Leaves @dst zeroed (BSVE disabled) if @src->enabled is false. */
static void hwkm_pack_wrap_bsve(uint32_t dst[HWKM_BSVE_WORDS],
				const struct hwkm_bsve *src)
{
	memset(dst, 0, HWKM_BSVE_WORDS * sizeof(uint32_t));

	if (!src->enabled)
		return;

	hwkm_pack(&dst[0], src->km_key_policy_ver_en,
		  HWKM_WRAP_BSVE_KEY_POL_VER);
	hwkm_pack(&dst[0], src->km_apps_secure_en, HWKM_WRAP_BSVE_APPS_SEC);
	hwkm_pack(&dst[0], src->km_msa_secure_en, HWKM_WRAP_BSVE_MSA_SEC);
	hwkm_pack(&dst[0], src->km_lcm_fuse_en, HWKM_WRAP_BSVE_LCM_FUSE_ROW);
	hwkm_pack(&dst[0], src->km_boot_stage_otp_en,
		  HWKM_WRAP_BSVE_BOOT_STAGE_OTP);
}

/* Leaves @dst zeroed (BSVE disabled) if @src->enabled is false. */
static void hwkm_pack_kdf_bsve(uint32_t dst[HWKM_BSVE_WORDS],
			       const struct hwkm_bsve *src, uint8_t mks)
{
	uint64_t digest = 0;

	memset(dst, 0, HWKM_BSVE_WORDS * sizeof(uint32_t));

	if (!src->enabled)
		return;

	digest = src->km_fuse_region_sha_digest_en;
	/* Word 0: */
	hwkm_pack(&dst[0], mks, HWKM_KDF_BSVE_MKS);
	hwkm_pack(&dst[0], src->km_key_policy_ver_en,
		  HWKM_KDF_BSVE_KEY_POL_VER);
	hwkm_pack(&dst[0], src->km_apps_secure_en, HWKM_KDF_BSVE_APPS_SEC);
	hwkm_pack(&dst[0], src->km_msa_secure_en, HWKM_KDF_BSVE_MSA_SEC);
	hwkm_pack(&dst[0], src->km_lcm_fuse_en, HWKM_KDF_BSVE_LCM_FUSE_ROW);
	hwkm_pack(&dst[0], src->km_boot_stage_otp_en,
		  HWKM_KDF_BSVE_BOOT_STAGE_OTP);
	hwkm_pack(&dst[0], src->km_swc_en, HWKM_KDF_BSVE_SWC);
	/* Digest bits [17:0] -> word 0 [31:14]. */
	dst[0] |= (uint32_t)(digest & GENMASK_64(17, 0)) << 14;
	/* Word 1: */
	/* Digest bits [49:18] -> word 1 [31:0]. */
	dst[1] = (uint32_t)((digest >> 18) & GENMASK_64(31, 0));
	/* Word 2: */
	/* Digest bits [63:50] -> word 2 [13:0]. */
	dst[2] |= (uint32_t)((digest >> 50) & GENMASK_64(13, 0));
	hwkm_pack(&dst[2], src->km_child_key_policy_en,
		  HWKM_KDF_BSVE_CHILD_KEY_POL);
	hwkm_pack(&dst[2], src->km_mks_en, HWKM_KDF_BSVE_MKS_EN);
}

/*
 * hwkm_reverse_bytes() - Reverse @len bytes of @buf in-place.
 *
 * The HWKM hardware stores and returns key material in the opposite byte order
 * to the canonical software representation. Apply this function before writing
 * a key into a command packet and after reading a key from a response packet.
 */
static void hwkm_reverse_bytes(uint8_t *buf, size_t len)
{
	size_t left = 0;
	size_t right = len - 1;

	assert(len > 0);

	while (left < right) {
		uint8_t tmp = buf[left];

		buf[left++] = buf[right];
		buf[right--] = tmp;
	}
}

/*
 * hwkm_reorder_kdf_ctx() - Reverse the context bytes in 8-byte chunks.
 *
 * To satisfy NIST SP800-108 KAT compliance the hardware expects the software
 * context to have its byte order swapped on each 8-byte (64-bit) boundary
 * before being written to the command packet.
 *
 * Example: 00 01 02 03 04 05 06 07  ->  07 06 05 04 03 02 01 00
 */
static void hwkm_reorder_kdf_ctx(uint8_t *buf, size_t len)
{
	size_t i = 0;

	for (i = 0; i < len; i += sizeof(uint64_t))
		hwkm_reverse_bytes(buf + i, MIN(sizeof(uint64_t), len - i));
}

int hwkm_nist_keygen_handle(struct hwkm_transaction *t)
{
	uint32_t cmd[HWKM_OP_NIST_KEYGEN_CMD_WORDS] = { };
	uint32_t rsp[HWKM_OP_NIST_KEYGEN_RSP_WORDS] = { };
	int rc = HWKM_ERR_GENERIC;

	if (!t || !t->hdl)
		return HWKM_ERR_INVALID_ARG;

	/* CMD[0]: */
	hwkm_pack_op_info(&cmd[0], HWKM_OP_NIST_KEYGEN, t->cmd.keygen.dks,
			  0, false, 0, ARRAY_SIZE(cmd));
	/* CMD[1:2]: */
	hwkm_pack_key_policy(&cmd[HWKM_OPERATION_INFO_WORDS],
			     &t->cmd.keygen.policy);

	rc = run_transaction(t, cmd, ARRAY_SIZE(cmd), rsp, ARRAY_SIZE(rsp));
	/* On success, RSP[1]: */
	if (rc == HWKM_SUCCESS)
		t->rsp.status = rsp[HWKM_OP_NIST_KEYGEN_RSP_ERR_IDX];

	memzero_explicit(cmd, sizeof(cmd));
	memzero_explicit(rsp, sizeof(rsp));

	return rc;
}

int hwkm_system_kdf_handle(struct hwkm_transaction *t)
{
	uint32_t cmd[HWKM_OP_SYSTEM_KDF_CMD_WORDS +
		     HWKM_BSVE_WORDS + HWKM_SOFTWARE_CONTEXT_WORDS] = { };
	uint32_t rsp[HWKM_OP_SYSTEM_KDF_RSP_WORDS] = { };
	int rc = HWKM_ERR_GENERIC;
	size_t ctx_words = 0;
	size_t cmd_words = 0;
	size_t ctx_idx = 0;

	if (!t || !t->hdl)
		return HWKM_ERR_INVALID_ARG;

	if (t->cmd.kdf.ctx_len > sizeof(t->cmd.kdf.ctx))
		return HWKM_ERR_INVALID_ARG;

	ctx_words = ROUNDUP_DIV(t->cmd.kdf.ctx_len, sizeof(uint32_t));
	ctx_idx = HWKM_OPERATION_INFO_WORDS + HWKM_KEY_POLICY_WORDS;
	if (t->cmd.kdf.bsve.enabled)
		ctx_idx += HWKM_BSVE_WORDS;
	else
		ctx_idx++;

	/* Total command length. */
	cmd_words = ctx_idx + ctx_words + 1 /* CRC */;
	if (cmd_words > ARRAY_SIZE(cmd))
		return HWKM_ERR_INVALID_ARG;

	/* CMD[0]: */
	hwkm_pack_op_info(&cmd[0], HWKM_OP_SYSTEM_KDF, t->cmd.kdf.dks,
			  t->cmd.kdf.kdk, t->cmd.kdf.bsve.enabled, ctx_words,
			  /* incl. CRC, excl. context. */
			  ctx_idx + 1);
	/* CMD[1:2]: */
	hwkm_pack_key_policy(&cmd[HWKM_OPERATION_INFO_WORDS],
			     &t->cmd.kdf.policy);

	if (t->cmd.kdf.bsve.enabled) {
		/* CMD[3:5]: */
		hwkm_pack_kdf_bsve(&cmd[HWKM_OPERATION_INFO_WORDS +
					HWKM_KEY_POLICY_WORDS],
				   &t->cmd.kdf.bsve, t->cmd.kdf.mks);
	}

	if (t->cmd.kdf.ctx_len) {
		/* CMD[n:], if software context exists: */
		memcpy(&cmd[ctx_idx], t->cmd.kdf.ctx, t->cmd.kdf.ctx_len);
		hwkm_reorder_kdf_ctx((uint8_t *)&cmd[ctx_idx],
				     t->cmd.kdf.ctx_len);
	}

	rc = run_transaction(t, cmd, cmd_words, rsp, ARRAY_SIZE(rsp));
	/* On success, RSP[1]: */
	if (rc == HWKM_SUCCESS)
		t->rsp.status = rsp[HWKM_OP_SYSTEM_KDF_RSP_ERR_IDX];

	memzero_explicit(cmd, sizeof(cmd));
	memzero_explicit(rsp, sizeof(rsp));

	return rc;
}

int hwkm_key_wrap_export_handle(struct hwkm_transaction *t)
{
	uint32_t cmd[HWKM_OP_KEY_WRAP_EXPORT_CMD_WORDS] = { };
	uint32_t rsp[HWKM_OP_KEY_WRAP_EXPORT_RSP_WORDS] = { };
	int rc = HWKM_ERR_GENERIC;

	if (!t || !t->hdl)
		return HWKM_ERR_INVALID_ARG;

	/* CMD[0]: */
	hwkm_pack_op_info(&cmd[0], HWKM_OP_KEY_WRAP_EXPORT, t->cmd.wrap.sks,
			  t->cmd.wrap.kwk, false, 0, ARRAY_SIZE(cmd));
	/* CMD[1:3]: */
	hwkm_pack_wrap_bsve(&cmd[HWKM_OPERATION_INFO_WORDS],
			    &t->cmd.wrap.bsve);

	rc = run_transaction(t, cmd, ARRAY_SIZE(cmd), rsp, ARRAY_SIZE(rsp));
	/* On success, RSP[1]: */
	if (rc == HWKM_SUCCESS) {
		t->rsp.status = rsp[HWKM_OP_KEY_WRAP_EXPORT_RSP_ERR_IDX];
		/* On operation success, RSP[2:18]: */
		if (!t->rsp.status) {
			memcpy(t->rsp.wrap.wkb,
			       &rsp[HWKM_OP_KEY_WRAP_EXPORT_RSP_BLOB_IDX],
			       HWKM_MAX_BLOB_SIZE);
		}
	}

	memzero_explicit(cmd, sizeof(cmd));
	memzero_explicit(rsp, sizeof(rsp));

	return rc;
}

int hwkm_key_unwrap_import_handle(struct hwkm_transaction *t)
{
	uint32_t cmd[HWKM_OP_KEY_UNWRAP_IMPORT_CMD_WORDS] = { };
	uint32_t rsp[HWKM_OP_KEY_UNWRAP_IMPORT_RSP_WORDS] = { };
	int rc = HWKM_ERR_GENERIC;

	if (!t || !t->hdl)
		return HWKM_ERR_INVALID_ARG;

	/* CMD[0]: */
	hwkm_pack_op_info(&cmd[0], HWKM_OP_KEY_UNWRAP_IMPORT,
			  t->cmd.unwrap.dks, t->cmd.unwrap.kwk, false, 0,
			  ARRAY_SIZE(cmd));
	/* CMD[1:17]: */
	memcpy(&cmd[HWKM_OPERATION_INFO_WORDS], t->cmd.unwrap.wkb,
	       HWKM_MAX_BLOB_SIZE);

	rc = run_transaction(t, cmd, ARRAY_SIZE(cmd), rsp, ARRAY_SIZE(rsp));
	/* On success, RSP[1]: */
	if (rc == HWKM_SUCCESS)
		t->rsp.status = rsp[HWKM_OP_KEY_UNWRAP_IMPORT_RSP_ERR_IDX];

	memzero_explicit(cmd, sizeof(cmd));
	memzero_explicit(rsp, sizeof(rsp));

	return rc;
}

int hwkm_key_slot_clear_handle(struct hwkm_transaction *t)
{
	uint32_t cmd[HWKM_OP_KEY_SLOT_CLEAR_CMD_WORDS] = { };
	uint32_t rsp[HWKM_OP_KEY_SLOT_CLEAR_RSP_WORDS] = { };
	int rc = HWKM_ERR_GENERIC;

	if (!t || !t->hdl)
		return HWKM_ERR_INVALID_ARG;

	/* CMD[0]: */
	hwkm_pack_op_info(&cmd[0], HWKM_OP_KEY_SLOT_CLEAR, t->cmd.clear.dks,
			  0, t->cmd.clear.is_double_key, 0, ARRAY_SIZE(cmd));

	rc = run_transaction(t, cmd, ARRAY_SIZE(cmd), rsp, ARRAY_SIZE(rsp));
	/* On success, RSP[1]: */
	if (rc == HWKM_SUCCESS)
		t->rsp.status = rsp[HWKM_OP_KEY_SLOT_CLEAR_RSP_ERR_IDX];

	memzero_explicit(cmd, sizeof(cmd));
	memzero_explicit(rsp, sizeof(rsp));

	return rc;
}

int hwkm_key_slot_rdwr_handle(struct hwkm_transaction *t)
{
	uint32_t cmd[HWKM_OP_KEY_SLOT_RDWR_CMD_WORDS] = { };
	uint32_t rsp[HWKM_OP_KEY_SLOT_RDWR_RSP_WORDS] = { };
	int rc = HWKM_ERR_GENERIC;

	if (!t || !t->hdl)
		return HWKM_ERR_INVALID_ARG;

	/* CMD[0]: */
	hwkm_pack_op_info(&cmd[0], HWKM_OP_KEY_SLOT_RDWR, t->cmd.rdwr.slot,
			  0, t->cmd.rdwr.is_write, 0, ARRAY_SIZE(cmd));

	if (t->cmd.rdwr.is_write) {
		/* CMD[1:2]: */
		hwkm_pack_key_policy(&cmd[HWKM_OPERATION_INFO_WORDS],
				     &t->cmd.rdwr.policy);
		/* CMD[3:10]: */
		memcpy(&cmd[HWKM_OPERATION_INFO_WORDS + HWKM_KEY_POLICY_WORDS],
		       t->cmd.rdwr.key, HWKM_MAX_KEY_SIZE);
		hwkm_reverse_bytes((uint8_t *)&cmd[HWKM_OPERATION_INFO_WORDS +
						   HWKM_KEY_POLICY_WORDS],
				   HWKM_MAX_KEY_SIZE);
	}

	rc = run_transaction(t, cmd, ARRAY_SIZE(cmd), rsp, ARRAY_SIZE(rsp));
	/* On success, RSP[1]: */
	if (rc == HWKM_SUCCESS) {
		t->rsp.status = rsp[HWKM_OP_KEY_SLOT_RDWR_RSP_ERR_IDX];
		if (!t->cmd.rdwr.is_write && !t->rsp.status) {
			uint32_t *rsp_policy =
				&rsp[HWKM_OP_KEY_SLOT_RDWR_RSP_POLICY_IDX];

			/* RSP[2:3]: */
			hwkm_unpack_key_policy(&t->rsp.rdwr.policy, rsp_policy);
			/* RSP[4:11]: */
			memcpy(t->rsp.rdwr.key,
			       &rsp[HWKM_OP_KEY_SLOT_RDWR_RSP_READ_KEY_IDX],
			       HWKM_MAX_KEY_SIZE);
			hwkm_reverse_bytes(t->rsp.rdwr.key, HWKM_MAX_KEY_SIZE);
		}
	}

	memzero_explicit(cmd, sizeof(cmd));
	memzero_explicit(rsp, sizeof(rsp));

	return rc;
}

int hwkm_set_tpkey_handle(struct hwkm_transaction *t)
{
	uint32_t cmd[HWKM_OP_SET_TPKEY_CMD_WORDS] = { };
	uint32_t rsp[HWKM_OP_SET_TPKEY_RSP_WORDS] = { };
	int rc = HWKM_ERR_GENERIC;

	if (!t || !t->hdl)
		return HWKM_ERR_INVALID_ARG;

	if (t->hdl->dest != HWKM_KEY_DEST_KM_MASTER)
		return HWKM_ERR_INVALID_DEST;

	/* CMD[0]: */
	hwkm_pack_op_info(&cmd[0], HWKM_OP_SET_TPKEY, t->cmd.set_tpkey.sks,
			  0, false, 0, ARRAY_SIZE(cmd));

	rc = run_transaction(t, cmd, ARRAY_SIZE(cmd), rsp, ARRAY_SIZE(rsp));
	/* On success, RSP[1]: */
	if (rc == HWKM_SUCCESS)
		t->rsp.status = rsp[HWKM_OP_SET_TPKEY_RSP_ERR_IDX];

	memzero_explicit(cmd, sizeof(cmd));
	memzero_explicit(rsp, sizeof(rsp));

	return rc;
}
