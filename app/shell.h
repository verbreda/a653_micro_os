/* SPDX-License-Identifier: MIT
 * Copyright (c) 2024-2026 David Verbree and a653_micro_os contributors
 */

#ifndef SHELL_H
#define SHELL_H

#ifdef __cplusplus
extern "C"
{
#endif

/* ==========================================================================
 * PROTOTYPES
 * ========================================================================== */
/**
 * @brief Create and enqueue the interactive UART shell task.
 *
 * The shell runs at idle priority and prompts on UART0 for commands such as
 * `help`, `echo`, `ps`, `tasks`, `uptime`, and `clear`.
 *
 * @return 0 on success, or -1 if task creation failed.
 */
int shell_create_task(void);

#ifdef __cplusplus
}
#endif

#endif /* SHELL_H */
