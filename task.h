
#ifndef INC_TASK_H
#define INC_TASK_H

#ifdef __cplusplus
    extern "C" {
#endif

#include <stddef.h>
#include <stdint.h>
#include "task.h"

#define portDISABLE_INTERRUPTS()                       \
    __asm volatile ( "MSR DAIFSET, #2" ::: "memory" ); \
    __asm volatile ( "DSB SY" );                       \
    __asm volatile ( "ISB SY" );

#define portENABLE_INTERRUPTS()                        \
    __asm volatile ( "MSR DAIFCLR, #2" ::: "memory" ); \
    __asm volatile ( "DSB SY" );                       \
    __asm volatile ( "ISB SY" );



#define configMAX_TASK_NAME_LEN 32

typedef void (* TaskFunction_t)( void);

#define portSTACK_TYPE size_t
#define configSTACK_DEPTH_TYPE StackType_t
typedef portSTACK_TYPE StackType_t;

#define portSTACK_GROWTH         ( -1 )
#define portTICK_PERIOD_MS       ( ( TickType_t ) 1000 / configTICK_RATE_HZ )
#define portBYTE_ALIGNMENT       16
#define portPOINTER_SIZE_TYPE    uint64_t


#if portBYTE_ALIGNMENT == 32
    #define portBYTE_ALIGNMENT_MASK    ( 0x001f )
#elif portBYTE_ALIGNMENT == 16
    #define portBYTE_ALIGNMENT_MASK    ( 0x000f )
#elif portBYTE_ALIGNMENT == 8
    #define portBYTE_ALIGNMENT_MASK    ( 0x0007 )
#elif portBYTE_ALIGNMENT == 4
    #define portBYTE_ALIGNMENT_MASK    ( 0x0003 )
#elif portBYTE_ALIGNMENT == 2
    #define portBYTE_ALIGNMENT_MASK    ( 0x0001 )
#elif portBYTE_ALIGNMENT == 1
    #define portBYTE_ALIGNMENT_MASK    ( 0x0000 )
#else /* if portBYTE_ALIGNMENT == 32 */
    #error "Invalid portBYTE_ALIGNMENT definition"
#endif /* if portBYTE_ALIGNMENT == 32 */


typedef struct tskTaskControlBlock
{
    volatile StackType_t * pxTopOfStack; /**< Points to the location of the last item placed on the tasks stack.  THIS MUST BE THE FIRST MEMBER OF THE TCB STRUCT. */
    StackType_t * pxStack;                      /**< Points to the start of the stack. */

    char pcTaskName[ configMAX_TASK_NAME_LEN ]; 
} * TaskHandle_t;


#define portNVIC_INT_CTRL_REG     ( *( ( volatile uint32_t * ) 0xe000ed04 ) )
#define portNVIC_PENDSVSET_BIT    ( 1UL << 28UL )

TaskHandle_t CreateTask(const char * name, TaskFunction_t pxTaskCode, 
    StackType_t * const puxStackBuffer, const configSTACK_DEPTH_TYPE uxStackDepth);

void vPortTaskUsesFPU( void );

void vPortYield( void );

void vPortEnterCritical( void ) ;

void vPortExitCritical( void ) ;

void vPortRestoreTaskContext( void );

void resched(void);

#ifdef __cplusplus
    }
#endif
#endif