/* SPDX-License-Identifier: BSD-2-Clause */
/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc.
 *
 * Hardware Key Manager (HWKM) response-error bit definitions.
 */

#ifndef __HWKM_ERRNO_H__
#define __HWKM_ERRNO_H__

#include <util.h>

/* Error status bitmap at RSP[*_RSP_ERR_IDX]. */

#define HWKM_RSP_ERR_SUCCESS                            0U
/* Common errors (bits 0 - 7, present in every opcode response). */
#define HWKM_ERR_RSP_FIFO_UNDERFLOW			BIT(0)
#define HWKM_ERR_CMD_FIFO_OVERFLOW			BIT(1)
#define HWKM_ERR_OPCODE_UNSUPPORTED			BIT(2)
#define HWKM_ERR_INVALID_OPCODE				BIT(3)
#define HWKM_ERR_INCORRECT_CMD_LENGTH			BIT(4)
#define HWKM_ERR_CRC_CHECK				BIT(5)
#define HWKM_ERR_BBAC_ACCESS				BIT(6)

struct hwkm_err_desc {
	uint32_t status;
	const char *name;
};

#define HWKM_ERR_ENTRY(m) { .status = (m), .name = #m }

#if !defined(CFG_QCOM_HWKM_VER)
#define CFG_QCOM_HWKM_VER 1
#endif

#if (CFG_QCOM_HWKM_VER == 1)
#include <drivers/hwkm_errno_v1.h>
#elif (CFG_QCOM_HWKM_VER == 2)
#include <drivers/hwkm_errno_v2.h>
#else
#error "Unsupported CFG_QCOM_HWKM_VER"
#endif

static inline const char *hwkm_err2str(uint32_t status)
{
	size_t i = 0;

	for (i = 0; i < ARRAY_SIZE(hwkm_err_table); i++)
		if (hwkm_err_table[i].status == status)
			return hwkm_err_table[i].name;

	return "Unknown";
}

#endif /* __HWKM_ERRNO_H__ */
