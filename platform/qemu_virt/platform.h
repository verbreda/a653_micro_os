#ifndef PLATFORM_H
#define PLATFORM_H

/* ==========================================================================
 * PROTOTYPES
 * ========================================================================== */
/**
 * @brief Initialize board-specific hardware required before kernel startup.
 *
 * Configures the interrupt controller and platform devices. Must be called
 * before SchedulerInit() and TimerStart().
 */
void platform_init(void);

#endif /* PLATFORM_H */
