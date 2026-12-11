# SPDX-License-Identifier: BSD-2-Clause
# Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.

incdirs-y += include

srcs-y += hwkm.c
srcs-y += transaction.c
srcs-y += ice.c
ifeq ($(CFG_QCOM_HWKM_VER),2)
srcs-y += v2/cmd.c
srcs-y += v2/init.c
srcs-y += v2/huk.c
else
srcs-y += v1/cmd.c
srcs-y += v1/init.c
srcs-y += v1/huk.c
endif

