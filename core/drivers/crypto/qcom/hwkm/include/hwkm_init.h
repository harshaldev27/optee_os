/* SPDX-License-Identifier: BSD-2-Clause */
/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc.
 */

#ifndef __HWKM_INIT_H__
#define __HWKM_INIT_H__

#include <tee_api_types.h>
#include <types_ext.h>

TEE_Result hwkm_master_init(vaddr_t base);
TEE_Result hwkm_generate_tp_and_swap_keys(void);

#endif /* __HWKM_INIT_H__ */
