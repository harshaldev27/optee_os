/* SPDX-License-Identifier: BSD-2-Clause */
/*
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#ifndef __HWKM_CMD_H__
#define __HWKM_CMD_H__

#include <drivers/hwkm.h>
#include <util.h>

/*
 * HWKM_OP_KEY_UNWRAP_IMPORT - Decrypt a wrapped blob and write the key
 *                             into a slot.
 *
 *   CMD[0] = Operation info.
 *   CMD[1:17] = Wrapped Key Blob.
 *   CMD[18] = CRC (disabled).
 *
 *   RSP[0] = Unused.
 *   RSP[HWKM_OP_KEY_UNWRAP_IMPORT_RSP_ERR_IDX]    = Error status.
 */
/* CMD[0] + blob + CRC. */
#define HWKM_OP_KEY_UNWRAP_IMPORT_CMD_WORDS	19
#define HWKM_OP_KEY_UNWRAP_IMPORT_RSP_WORDS	2	/* RSP[0:1]. */
#define HWKM_OP_KEY_UNWRAP_IMPORT_RSP_ERR_IDX	1

/*
 * HWKM_OP_KEY_SLOT_CLEAR - Zeroize a slot and invalidate its policy word.
 *
 *   CMD[0] = Operation info.
 *   CMD[1] = CRC (disabled).
 *
 *   RSP[0] = Unused.
 *   RSP[HWKM_OP_KEY_SLOT_CLEAR_RSP_ERR_IDX] = Error status
 */
#define HWKM_OP_KEY_SLOT_CLEAR_CMD_WORDS	2	/* CMD[0] + CRC. */
#define HWKM_OP_KEY_SLOT_CLEAR_RSP_WORDS	2	/* RSP[0:1]. */
#define HWKM_OP_KEY_SLOT_CLEAR_RSP_ERR_IDX	1

/* PACK and UNPACK. */

/* Set one field of *@reg to @val, positioned by @mask's lowest set bit. */
static inline void hwkm_pack(uint32_t *reg, uint32_t val, uint32_t mask)
{
	*reg = set_field_u32(*reg, mask, val);
}

/* Store the field of @reg selected by @mask, right-justified, into @dst. */
#define hwkm_unpack(dst, reg, mask) \
	((dst) = (typeof(dst))get_field_u32((reg), (mask)))

/* Operation info - HWKM_OPERATION_INFO_WORDS word. */
#define HWKM_OPERATION_INFO_WORDS	1
#define HWKM_OP_INFO_OP_MASK		GENMASK_32(3, 0)
#define HWKM_OP_INFO_SLOT1_DESC_MASK	GENMASK_32(12, 5)
#define HWKM_OP_INFO_SLOT2_DESC_MASK	GENMASK_32(20, 13)
#define HWKM_OP_INFO_OP_FLAG		BIT(21)
#define HWKM_OP_INFO_CONTEXT_LEN_MASK	GENMASK_32(26, 22)
#define HWKM_OP_INFO_LEN_MASK		GENMASK_32(31, 27)

/*
 * hwkm_pack_op_info() - Pack the CMD[0] operation-info word.
 * @dst: Destination word.
 * @op: Opcode [3:0].
 * @slot1_desc: DKS or SKS depending on opcode.
 * @slot2_desc: KDK, KWK, or 0 depending on opcode.
 * @op_flag: Flag whose meaning depends on opcode.
 * @context_len: Software context length in words, KDF only.
 * @len: Total command length in words.
 */
static inline void hwkm_pack_op_info(uint32_t *dst, uint32_t op,
				    uint8_t slot1_desc,
				    uint8_t slot2_desc, bool op_flag,
				    uint32_t context_len, uint32_t len)
{
	*dst = op & HWKM_OP_INFO_OP_MASK;

	hwkm_pack(dst, slot1_desc, HWKM_OP_INFO_SLOT1_DESC_MASK);
	hwkm_pack(dst, slot2_desc, HWKM_OP_INFO_SLOT2_DESC_MASK);
	hwkm_pack(dst, op_flag, HWKM_OP_INFO_OP_FLAG);
	hwkm_pack(dst, context_len, HWKM_OP_INFO_CONTEXT_LEN_MASK);
	hwkm_pack(dst, len, HWKM_OP_INFO_LEN_MASK);
}

int hwkm_nist_keygen_handle(struct hwkm_transaction *t);

int hwkm_system_kdf_handle(struct hwkm_transaction *t);

int hwkm_key_wrap_export_handle(struct hwkm_transaction *t);

int hwkm_key_unwrap_import_handle(struct hwkm_transaction *t);

int hwkm_key_slot_clear_handle(struct hwkm_transaction *t);

int hwkm_key_slot_rdwr_handle(struct hwkm_transaction *t);

int hwkm_set_tpkey_handle(struct hwkm_transaction *t);

#endif /* __HWKM_CMD_H__ */
