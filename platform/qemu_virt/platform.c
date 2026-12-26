/* SPDX-License-Identifier: MIT
 * Copyright (c) 2024-2026 David Verbree and a653_micro_os contributors
 */

/* ==========================================================================
 * INCLUDES
 * ========================================================================== */
#include "platform.h"
#include "board.h"
#include "gic.h"

/* ==========================================================================
 * DEFINITIONS
 * ========================================================================== */
void platform_init(void)
{
    gic_initialize();
}
