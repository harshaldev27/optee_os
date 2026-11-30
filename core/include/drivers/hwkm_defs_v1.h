/* SPDX-License-Identifier: BSD-2-Clause */
/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc.
 */

#ifndef __HWKM_DEFS_V1_H__
#define __HWKM_DEFS_V1_H__

#define HWKM_MAX_KEY_SIZE	32	/* bytes */
#define HWKM_MAX_CTX_SIZE	64	/* bytes */
#define HWKM_MAX_SALT_SIZE	64	/* bytes */
#define HWKM_MAX_BLOB_SIZE	68	/* bytes */

enum hwkm_key_destination {
	HWKM_KEY_DEST_KM_MASTER = 0,
	HWKM_KEY_DEST_GPCE_SLAVE = 1,	/* CRYPTO0 CE slave. */
	HWKM_KEY_DEST_ICE_SLAVE = 2,	/* ICE slave */
};

enum hwkm_key_security_lvl {
	HWKM_KEY_SECURITY_LVL_SW_KEY = 0,
	HWKM_KEY_SECURITY_LVL_MANAGED_KEY,
	HWKM_KEY_SECURITY_LVL_HW_KEY,
};

enum hwkm_key_type {
	HWKM_KEY_TYPE_KDK = 0,		/* Key derivation key. */
	HWKM_KEY_TYPE_KWK,		/* Key wrapping key. */
	HWKM_KEY_TYPE_KSK,		/* Key swap key. */
	HWKM_KEY_TYPE_TPKEY,		/* Transport protection key. */
	HWKM_KEY_TYPE_GENERIC_KEY,
};

/* v1 lineage encoding (kept for API compatibility; not consumed by v1 HAL). */
enum hwkm_key_lineage {
	HWKM_KEY_LINEAGE_NA = 0,
	HWKM_KEY_LINEAGE_NOT_PROVISIONED_UNIQUE = 1,
	HWKM_KEY_LINEAGE_NOT_PROVISIONED_NOT_UNIQUE = 2,
	HWKM_KEY_LINEAGE_PROVISIONED_UNIQUE = 3,
	HWKM_KEY_LINEAGE_UNDEF = 0xFF,
};

/* Master key slot assignments. */
enum hwkm_master_key_slots {
	/* L1 KDKs - HW-only: */
	HWKM_SLOT_NKDK_L1 = 0,
	HWKM_SLOT_PKDK_L1 = 1,
	HWKM_SLOT_SKDK_L1 = 2,
	HWKM_SLOT_UKDK_L1 = 3,
	/* L2 KDKs. */
	HWKM_SLOT_TZ_NKDK_L2 = 4,
	HWKM_SLOT_TZ_PKDK_L2 = 5,
	HWKM_SLOT_TZ_SKDK_L2 = 6,
	HWKM_SLOT_MODEM_PKDK_L2 = 7,
	HWKM_SLOT_MODEM_SKDK_L2 = 8,
	HWKM_SLOT_TZ_UKDK_L2 = 9,
	/* TPKEY pair. */
	HWKM_SLOT_TPKEY_SLOT = 10,
	HWKM_SLOT_TPKEY_ODD_SLOT = 11,
	/* Swap key pair. */
	HWKM_SLOT_TZ_SWAP_KEY_SLOT = 12,
	HWKM_SLOT_TZ_SWAP_KEY_ODD_SLOT = 13,
	/* Wrap key pair. */
	HWKM_SLOT_TZ_WRAP_KEY_SLOT = 14,
	HWKM_SLOT_TZ_WRAP_KEY_ODD_SLOT = 15,
	/* General purpose scratch. */
	HWKM_SLOT_TZ_GENERAL_PURPOSE_SLOT1 = 16,
	HWKM_SLOT_TZ_GENERAL_PURPOSE_SLOT2 = 17,
	/* Persistent shared pairs. */
	HWKM_SLOT_PERSISTENT_SHARED_SLOT_PAIR1 = 18,
	HWKM_SLOT_PERSISTENT_SHARED_SLOT_PAIR1_ODD = 19,
	HWKM_SLOT_PERSISTENT_SHARED_SLOT_PAIR2 = 20,
	HWKM_SLOT_PERSISTENT_SHARED_SLOT_PAIR2_ODD = 21,
	/* Mixing key. */
	HWKM_SLOT_TZ_MIXING_KEY_SLOT = 22,
};

enum hwkm_algo {
	HWKM_ALGO_AES128_ECB = 0,
	HWKM_ALGO_AES256_ECB = 1,
	HWKM_ALGO_AES128_CBC = 4,
	HWKM_ALGO_AES256_CBC = 5,
	HWKM_ALGO_AES256_SIV = 12,
	HWKM_ALGO_AES128_CTR = 13,
	HWKM_ALGO_AES256_CTR = 14,
	HWKM_ALGO_AES128_XTS = 15,
	HWKM_ALGO_AES256_XTS = 16,
	HWKM_ALGO_AES128_CMAC = 19,
	HWKM_ALGO_AES256_CMAC = 20,
};

#endif /* __HWKM_DEFS_V1_H__ */
