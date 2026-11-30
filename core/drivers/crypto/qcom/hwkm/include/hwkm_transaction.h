/* SPDX-License-Identifier: BSD-2-Clause */
/*
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#ifndef __HWKM_TRANSACTION_H__
#define __HWKM_TRANSACTION_H__

#include <drivers/hwkm.h>

int run_transaction(const struct hwkm_transaction *t,
		    const uint32_t *cmd, size_t cmd_words,
		    uint32_t *rsp, size_t rsp_words);

#endif /* __HWKM_TRANSACTION_H__ */
