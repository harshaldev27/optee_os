/* SPDX-License-Identifier: BSD-2-Clause */
/*
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#ifndef DRIVERS_QCOM_TME_TME_INTF_DEFS_H
#define DRIVERS_QCOM_TME_TME_INTF_DEFS_H

#include <compiler.h>
#include <stdint.h>

/*
 * QFPROM fuse read
 */

/* Address space of a QFPROM fuse */
enum tme_qfprom_addr_space {
	TME_QFPROM_ADDR_SPACE_RAW = 0,		/* Raw address space */
	TME_QFPROM_ADDR_SPACE_CORR,		/* Corrected address space */
	TME_QFPROM_ADDR_SPACE_MAX = 0x7FFFFFFF	/* Last entry */
};

/* Value of a qfprom_api_status that reports no error */
#define TME_QFPROM_NO_ERR		0x0U

/* A QFPROM row is read and written two 32-bit words at a time */
#define TME_QFPROM_FUSE_DATA_WORDS	2U

/* Request payload for TME_MSG_CBOR_TAG_FUSE_READ.*/
struct tme_fuse_read_req {
	/* enum tme_qfprom_addr_space: raw or corrected */
	uint32_t addr_type;
	uint32_t fuse_addr;	/* Address of the fuse to be read */
} __packed;

/* Response payload for TME_MSG_CBOR_TAG_FUSE_READ. */
struct tme_fuse_read_rsp {
	uint32_t status;			/* TME handler status */
	/* Fuse value as read from the QFPROM, low word first */
	uint32_t fuse_data[TME_QFPROM_FUSE_DATA_WORDS];
	uint32_t qfprom_api_status;		/* QFPROM status value */
} __packed;

/*
 * QFPROM fuse write
 */

/* Maximum number of rows TME FW accepts in one FUSE_WRITE_MULTIPLE request. */
#define TME_MAX_FUSE_WRITE_REQ		64U

/* Placeholder written to the caller's qfprom_api_status before the exchange */
#define TME_QFPROM_STATUS_UNSET		0xFFFFFFFFU

/*
 * One row of a fuse-write request.
 *
 * WARNING: fuses are one-time-programmable.  A set bit in data[] permanently
 * blows that fuse bit on real silicon; it cannot be cleared afterwards.  An
 * all-zero data[] blows nothing and is the only non-destructive value.
 */
struct tme_fuse {
	uint32_t addr;				/* Address of the row */
	uint32_t data[TME_QFPROM_FUSE_DATA_WORDS]; /* Value, low word first */
} __packed;

/* Request payload for TME_MSG_CBOR_TAG_FUSE_WRITE_MULTIPLE. */
struct tme_fuse_write_multiple_req {
	/* Rows to write */
	struct tme_fuse fuse_array[TME_MAX_FUSE_WRITE_REQ];
	uint32_t fuse_array_len;	/* Valid entries in fuse_array */
} __packed;

/* Request payload for TME_MSG_CBOR_TAG_FUSE_WRITE_MULTIPLE. */
struct tme_fuse_write_multiple_rsp {
	uint32_t status;	/* TME status, TME_QFPROM_NO_ERR if OK */
	uint32_t addr_err;	/* Address/error detail of the QFPROM driver */
} __packed;

/*
 * QFPROM configuration register write
 */

/* Register identifiers accepted by TME_MSG_CBOR_TAG_WRITE_CONFIG_REGISTER. */
enum tme_config_register_id {
	QFPROM_BIST_CTRL = 1,
	QFPROM_WRITE_DISABLE_STICKY_BIT0,
	QFPROM_WRITE_DISABLE_STICKY_BIT1,
	TME_WRITE_CONFIG_REGISTER_MAX = 0xFF
};

/* Request payload for TME_MSG_CBOR_TAG_WRITE_CONFIG_REGISTER. */
struct tme_write_config_register_req {
	/* enum tme_config_register_id: register to write */
	uint8_t id;
	uint32_t value;		/* Value to write into the register */
} __packed;

/* Response payload for TME_MSG_CBOR_TAG_WRITE_CONFIG_REGISTER. */
struct tme_write_config_register_rsp {
	uint32_t status;	/* TME handler status, 0 if OK */
} __packed;

/*
 * HWKM Master structures
 */
typedef uint32_t TmeKID;

#define TME_KID_CHIP_UNIQUE_SEED	8U
#define TME_KID_CHIP_RAND_BASE		9U
#define TME_KID_FIRST_EE_SLOT		18U

#define TME_KID_CHIP_FAM_L1		(TME_KID_CHIP_RAND_BASE + 1U)
#define TME_KID_TP			(TME_KID_CHIP_RAND_BASE + 2U)

/* Key-policy helpers */
#define TME_KPFULLBITS			64
#define TME_KPHALFBITS			(TME_KPFULLBITS / 2)

#define TME_KPHALF(lit)			UINT32_C(lit)

#define TME_KPVERSION			0x00000004

#define TME_EEID_TME_HW		0x00U
#define TME_EEID_TME_FW		0x01U
#define TME_EEID_TZ		0x02U
#define TME_EEID_HLOS_HYP	0x03U
#define TME_EEID_MDM		0x04U
#define TME_EEID_SPU		0x06U

/* Key Type */
#define TME_KT_Shift		0U
#define TME_KT_Symmetric	(TME_KPHALF(0x00) << TME_KT_Shift)
#define TME_KT_Asymmetric_ECC	(TME_KPHALF(0x01) << TME_KT_Shift)

/* Key Length */
#define TME_KL_Shift		3U
#define TME_KL_128		(TME_KPHALF(0x01) << TME_KL_Shift)
#define TME_KL_192		(TME_KPHALF(0x02) << TME_KL_Shift)
#define TME_KL_224		(TME_KPHALF(0x03) << TME_KL_Shift)
#define TME_KL_256		(TME_KPHALF(0x04) << TME_KL_Shift)
#define TME_KL_384		(TME_KPHALF(0x05) << TME_KL_Shift)
#define TME_KL_512		(TME_KPHALF(0x07) << TME_KL_Shift)
#define TME_KL_521		(TME_KPHALF(0x08) << TME_KL_Shift)

/* Key Profile (aka Key Class) */
#define TME_KP_Shift		7U
#define TME_KP_Generic		(TME_KPHALF(0x00) << TME_KP_Shift)
#define TME_KP_KeyDerivation	(TME_KPHALF(0x01) << TME_KP_Shift)
#define TME_KP_KWK_STORAGE	(TME_KPHALF(0x02) << TME_KP_Shift)
#define TME_KP_KWK_SESSION	(TME_KPHALF(0x03) << TME_KP_Shift)
#define TME_KP_KWK_TRANSPORT	(TME_KPHALF(0x04) << TME_KP_Shift)

/* Key Operation: Crypto operations permitted for a key */
#define TME_KOP_Shift		10U
#define TME_KOP_Encryption	(TME_KPHALF(0x01) << TME_KOP_Shift)
#define TME_KOP_Decryption	(TME_KPHALF(0x02) << TME_KOP_Shift)
#define TME_KOP_MAC		(TME_KPHALF(0x04) << TME_KOP_Shift)
#define TME_KOP_NISTDerive	(TME_KPHALF(0x04) << TME_KOP_Shift)
#define TME_KOP_CMACSign	(TME_KPHALF(0x0D) << TME_KOP_Shift)
#define TME_KOP_CMACVerify	(TME_KPHALF(0x0E) << TME_KOP_Shift)
#define TME_KOP_ECDSASign	(TME_KPHALF(0x01) << TME_KOP_Shift)
#define TME_KOP_ECDHSharedSecret	(TME_KPHALF(0x02) << TME_KOP_Shift)

/* Key Algorithm */
#define TME_KAL_Shift		14U
#define TME_KAL_AES128_ECB	(TME_KPHALF(0x00) << TME_KAL_Shift)
#define TME_KAL_AES256_ECB	(TME_KPHALF(0x01) << TME_KAL_Shift)
#define TME_KAL_DES_ECB		(TME_KPHALF(0x02) << TME_KAL_Shift)
#define TME_KAL_TDES_ECB	(TME_KPHALF(0x03) << TME_KAL_Shift)
#define TME_KAL_AES128_CBC	(TME_KPHALF(0x04) << TME_KAL_Shift)
#define TME_KAL_AES256_CBC	(TME_KPHALF(0x05) << TME_KAL_Shift)
#define TME_KAL_DES_CBC		(TME_KPHALF(0x06) << TME_KAL_Shift)
#define TME_KAL_TDES_CBC	(TME_KPHALF(0x07) << TME_KAL_Shift)
#define TME_KAL_AES128_CCM_TC	(TME_KPHALF(0x08) << TME_KAL_Shift)
#define TME_KAL_AES128_CCM_NTC	(TME_KPHALF(0x09) << TME_KAL_Shift)
#define TME_KAL_AES256_CCM_TC	(TME_KPHALF(0x0A) << TME_KAL_Shift)
#define TME_KAL_AES256_CCM_NTC	(TME_KPHALF(0x0B) << TME_KAL_Shift)
#define TME_KAL_AES256_SIV	(TME_KPHALF(0x0C) << TME_KAL_Shift)
#define TME_KAL_AES128_CTR	(TME_KPHALF(0x0D) << TME_KAL_Shift)
#define TME_KAL_AES256_CTR	(TME_KPHALF(0x0E) << TME_KAL_Shift)
#define TME_KAL_AES128_XTS	(TME_KPHALF(0x0F) << TME_KAL_Shift)
#define TME_KAL_AES256_XTS	(TME_KPHALF(0x10) << TME_KAL_Shift)
#define TME_KAL_SHA1_HMAC	(TME_KPHALF(0x11) << TME_KAL_Shift)
#define TME_KAL_SHA256_HMAC	(TME_KPHALF(0x12) << TME_KAL_Shift)
#define TME_KAL_AES128_CMAC	(TME_KPHALF(0x13) << TME_KAL_Shift)
#define TME_KAL_AES256_CMAC	(TME_KPHALF(0x14) << TME_KAL_Shift)
#define TME_KAL_SHA384_HMAC	(TME_KPHALF(0x15) << TME_KAL_Shift)
#define TME_KAL_SHA512_HMAC	(TME_KPHALF(0x16) << TME_KAL_Shift)
#define TME_KAL_AES128_GCM	(TME_KPHALF(0x17) << TME_KAL_Shift)
#define TME_KAL_AES256_GCM	(TME_KPHALF(0x18) << TME_KAL_Shift)
#define TME_KAL_KASUMI		(TME_KPHALF(0x19) << TME_KAL_Shift)
#define TME_KAL_SNOW3G		(TME_KPHALF(0x1A) << TME_KAL_Shift)
#define TME_KAL_ZUC		(TME_KPHALF(0x1B) << TME_KAL_Shift)
#define TME_KAL_PRINCE		(TME_KPHALF(0x1C) << TME_KAL_Shift)
#define TME_KAL_SIPHASH		(TME_KPHALF(0x1D) << TME_KAL_Shift)
#define TME_KAL_KDF_NIST	(TME_KPHALF(0x20) << TME_KAL_Shift)
#define TME_KAL_KDF_HKDF	(TME_KPHALF(0x21) << TME_KAL_Shift)
#define TME_KAL_ECC_ALGO_ECDSA	(TME_KPHALF(0x00) << TME_KAL_Shift)
#define TME_KAL_ECC_ALGO_ECDH	(TME_KPHALF(0x01) << TME_KAL_Shift)
#define TME_KAL_ECC_ALGO_EDDSA	(TME_KPHALF(0x02) << TME_KAL_Shift)
#define TME_KAL_ECC_CURVE_NIST	(TME_KPHALF(0x00) << TME_KAL_Shift)
#define TME_KAL_ECC_CURVE_BPOOL	(TME_KPHALF(0x08) << TME_KAL_Shift)
#define TME_KAL_ECC_CURVE_ED25519 (TME_KPHALF(0x18) << TME_KAL_Shift)

/* Key Security Level */
#define TME_KSL_Shift		20U
#define TME_KSL_SWKey		(TME_KPHALF(0x00) << TME_KSL_Shift)
#define TME_KSL_HWManagedKey	(TME_KPHALF(0x01) << TME_KSL_Shift)
#define TME_KSL_HWKey		(TME_KPHALF(0x02) << TME_KSL_Shift)

/* Key Owner */
#define TME_KO_Shift		26U
#define TME_KO_TZ		(TME_KPHALF(0x02) << TME_KO_Shift)

/* Key Lineage */
#define TME_KLI_Shift		30U
#define TME_KLI_NA		(TME_KPHALF(0x00) << TME_KLI_Shift)
#define TME_KLI_NP_CU		(TME_KPHALF(0x01) << TME_KLI_Shift)
#define TME_KLI_P_NCU		(TME_KPHALF(0x02) << TME_KLI_Shift)
#define TME_KLI_P_CU		(TME_KPHALF(0x03) << TME_KLI_Shift)

/* Key Wrapping Constraints */
#define TME_KWC_Shift		(33 - TME_KPHALFBITS)
#define TME_KWC_Wrappable_KWK	(TME_KPHALF(0x02) << TME_KWC_Shift)
#define TME_KWC_Wrappable_KTP	(TME_KPHALF(0x04) << TME_KWC_Shift)
#define TME_KWC_Wrappable_KSK	(TME_KPHALF(0x08) << TME_KWC_Shift)

/* Key Destination */
#define TME_KD_Shift		(38 - TME_KPHALFBITS)
#define TME_KD_TME_HW		(TME_KPHALF(0x01) << TME_KD_Shift)
#define TME_KD_ICE		(TME_KPHALF(0x02) << TME_KD_Shift)
#define TME_KD_GPCE		(TME_KPHALF(0x04) << TME_KD_Shift)

/* Key Policy Version */
#define TME_KPV_Shift		(44 - TME_KPHALFBITS)
#define TME_KPV_Version		(TME_KPHALF(TME_KPVERSION) << TME_KPV_Shift)

/* Key Authorised Users */
#define TME_KAU_Shift		(48 - TME_KPHALFBITS)
#define TME_KAU_FROM_EEID(tme_eeid)	((1U << TME_KAU_Shift) << (tme_eeid))
#define TME_KAU_TME_HW		TME_KAU_FROM_EEID(TME_EEID_TME_HW)
#define TME_KAU_TME_FW		TME_KAU_FROM_EEID(TME_EEID_TME_FW)
#define TME_KAU_TZ		TME_KAU_FROM_EEID(TME_EEID_TZ)
#define TME_KAU_HLOS_HYP	TME_KAU_FROM_EEID(TME_EEID_HLOS_HYP)
#define TME_KAU_MDM		TME_KAU_FROM_EEID(TME_EEID_MDM)
#define TME_KAU_SPU		TME_KAU_FROM_EEID(TME_EEID_SPU)


typedef struct {
	uint32_t low;
	uint32_t high;
} __packed TmeKeyPolicy;

typedef uint32_t TmeCredSlotId;
#define TME_CRED_SLOT_ID_NONE	0U


typedef uint32_t TmeDisableOemId;

#define TME_ENABLE_OEM_ID	0U

typedef uint32_t TmeKDFCryptoAlgo;
#define TME_KDF_SW_CONTEXT_BYTES_MAX	128U
#define TME_KDF_SALT_LABEL_BYTES_MAX	64U

typedef uint32_t TmeKDFSecurityContext;

#define TME_HA_SHA256_SIZE	32U
#define TME_HA_SHA384_SIZE	48U
#define TME_HA_SHA512_SIZE	64U

typedef uint32_t TMEHashAlgID_t;
#define TME_HA_INVALID		0x00U
#define TME_HA_SHA256		0x02U
#define TME_HA_SHA384		0x03U
#define TME_HA_SHA512		0x05U

#define TME_KSC_SOCSecBootState		0x00000002U
#define TME_KSC_SOCDebugState		0x00000004U
#define TME_KSC_TMELifecycleState	0x00000008U
#define TME_KSC_BootStageOTP		0x00000010U
#define TME_KSC_SWContext		0x00000020U
#define TME_KSC_ChildKeyPolicy		0x00000040U
#define TME_KSC_MixingKey		0x00000080U
#define TME_KSC_OEMMRCHash		0x00010000U

typedef struct {
	TmeKDFCryptoAlgo kdf_algo;
	TmeKID input_key;
	TmeKID mix_key;
	TmeKID l2_key;
	TmeKeyPolicy policy;
	uint8_t sw_context[TME_KDF_SW_CONTEXT_BYTES_MAX];
	uint32_t sw_context_length;
	TmeKDFSecurityContext security_context;
	uint8_t salt_label[TME_KDF_SALT_LABEL_BYTES_MAX];
	uint32_t salt_label_length;
	uint32_t prf_digest_algo;
} __packed TmeKDFSpec;

#define TME_WK_CONTEXT_BYTES_MAX	100U

typedef struct {
	uint8_t key[TME_WK_CONTEXT_BYTES_MAX];
	uint32_t length;
} __packed TmeWrappedKey;

#define TME_PT_KEY_BYTES_MAX	68U

typedef struct {
	uint8_t key[TME_PT_KEY_BYTES_MAX];
	uint32_t length;
} __packed TmePlaintextKey;

typedef struct {
	uint32_t tme_error_status;
	uint32_t seq_error_status;
	uint32_t seq_kp_error_status0;
	uint32_t seq_kp_error_status1;
	uint32_t seq_rsp_status;
} __packed TmeExtendedErrorInfo;

typedef struct {
	uint32_t algorithm;
	uint32_t data;
	uint32_t dataSize;
	uint32_t keyID;
} __packed tmeShaReq_t;

typedef struct {
	TmeExtendedErrorInfo info;
	uint8_t output[TME_HA_SHA512_SIZE];
	uint32_t outputLen;
} __packed tmeShaRsp_t;

typedef struct {
	uint32_t code;
} __packed TmeHwkmMasterCmd;

#define TME_HWKM_CMD_CLEAR_KEY				0U
#define TME_HWKM_CMD_GENERATE_KEY			1U

#define TME_HWKM_CMD_WRAP_KEY				3U
#define TME_HWKM_CMD_UNWRAP_KEY				4U
#define TME_HWKM_CMD_IMPORT_KEY				5U
#define TME_HWKM_CMD_BROADCAST_TP_KEY			6U
#define TME_HWKM_CMD_CLEAR_CREDENTIAL_SLOT		7U
#define TME_HWKM_CMD_DERIVE_KEY_WITH_DISABLE_OEM_ID	8U

typedef struct {
	TmeHwkmMasterCmd cmd;
	TmeKID key_id;
} __packed tmeHwkmClearKeyReq_t;

typedef TmeExtendedErrorInfo tmeHwkmClearKeyRsp_t;

typedef struct {
	TmeHwkmMasterCmd cmd;
	TmeCredSlotId cred_slot;
} __packed tmeHwkmClearCredentialSlotReq_t;

typedef TmeExtendedErrorInfo tmeHwkmClearCredentialSlotRsp_t;

typedef struct {
	TmeHwkmMasterCmd cmd;
	TmeKID key_id;
	TmeKeyPolicy key_policy;
	TmeCredSlotId cred_slot;
} __packed tmeHwkmGenerateKeyReq_t;

typedef TmeExtendedErrorInfo tmeHwkmGenerateKeyRsp_t;

typedef struct {
	TmeHwkmMasterCmd cmd;
	TmeKID key_id;
	TmeKDFSpec kdf_info;
	TmeCredSlotId cred_slot;
} __packed tmeHwkmDeriveKeyReq_t;

typedef struct {
	TmeHwkmMasterCmd cmd;
	TmeKID key_id;
	TmeKDFSpec kdf_info;
	TmeCredSlotId cred_slot;
	TmeDisableOemId disable_oem_id;
} __packed tmeHwkmDeriveKeyDisableOemIdReq_t;

typedef TmeExtendedErrorInfo tmeHwkmDeriveKeyRsp_t;

typedef struct {
	TmeHwkmMasterCmd cmd;
	TmeKID kw_key_id;
	TmeKID target_key_id;
	TmeCredSlotId cred_slot;
} __packed tmeHwkmWrapKeyReq_t;

typedef struct {
	TmeExtendedErrorInfo status;
	TmeWrappedKey wrapped_key;
} __packed tmeHwkmWrapKeyRsp_t;

typedef struct {
	TmeHwkmMasterCmd cmd;
	TmeKID key_id;
	TmeKID kw_key_id;
	TmeWrappedKey wrapped;
	TmeCredSlotId cred_slot;
} __packed tmeHwkmUnwrapKeyReq_t;

typedef TmeExtendedErrorInfo tmeHwkmUnwrapKeyRsp_t;

typedef struct {
	TmeHwkmMasterCmd cmd;
	TmeKID key_id;
	TmeKeyPolicy key_policy;
	TmePlaintextKey key_material;
	TmeCredSlotId cred_slot;
} __packed tmeHwkmImportKeyReq_t;

typedef TmeExtendedErrorInfo tmeHwkmImportKeyRsp_t;

typedef struct {
	TmeHwkmMasterCmd cmd;
} __packed tmeHwkmBroadcastTpKeyReq_t;

typedef TmeExtendedErrorInfo tmeHwkmBroadcastTpKeyRsp_t;

/*
 * Antirollback version update
 */

/*
 * Response payload for TME_MSG_CBOR_TAG_UPDATE_ROLLBACK_VERSION.
 *
 * There is no matching request struct: the message carries an empty payload.
 * TME FW already holds the image versions recorded during authentication and
 * decides for itself which antirollback fuses to blow, so the caller has
 * nothing to send.
 */
struct tme_update_rollback_version_rsp {
	uint32_t status;	/* TME handler status, 0 if OK */
	uint32_t err_addr;	/* Address of the failing fuse if status != 0 */
} __packed;

/*
 * Get Antirollback version
 */

/* Used for oem_is_valid and qti_is_valid */
#define TME_ARB_VERSION_IS_INVALID	0U
#define TME_ARB_VERSION_IS_VALID	1U

/* Request payload for TME_MSG_CBOR_TAG_GET_ARB_VERSION. */
struct tme_get_arb_version_req {
	uint32_t sw_id;		/* Software image to get the ARB version of */
} __packed;

/* Response payload for TME_MSG_CBOR_TAG_GET_ARB_VERSION. */
struct tme_get_arb_version_rsp {
	uint8_t oem_version;	/* OEM ARB version, if oem_is_valid */
	uint8_t qti_version;	/* QTI ARB version, if qti_is_valid */
	uint8_t oem_is_valid;
	uint8_t qti_is_valid;
} __packed;

#endif /* DRIVERS_QCOM_TME_TME_INTF_DEFS_H */
