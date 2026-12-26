/* SPDX-License-Identifier: MIT
 * Copyright (c) 2024-2026 David Verbree and a653_micro_os contributors
 */

#include <assert.h>
#include <stddef.h>
#include "task_queue.h"

static struct TCB_s tasks[4];

static void test_task_queue_reset_tasks(void)
{
    for (size_t i = 0; i < 4; i++)
    {
        tasks[i].pNext = NULL;
        tasks[i].priority = 0;
    }
}

int main(void)
{
    TCBQueue_t queue;
    task_queue_init(&queue);

    assert(task_queue_pop_head(&queue) == NULL);
    task_queue_add(NULL, &tasks[0]);
    task_queue_add(&queue, NULL);
    task_queue_remove(NULL, &tasks[0]);
    task_queue_remove(&queue, NULL);
    assert(task_queue_pop_head(&queue) == NULL);

    test_task_queue_reset_tasks();
    tasks[0].priority = 1;
    tasks[1].priority = 3;
    tasks[2].priority = 2;
    tasks[3].priority = 3;

    task_queue_add(&queue, &tasks[0]);
    task_queue_add(&queue, &tasks[1]);
    task_queue_add(&queue, &tasks[2]);
    task_queue_add(&queue, &tasks[3]);

    /* Higher priority first, FIFO among equal priorities. */
    assert(queue.pHead == &tasks[1]);
    assert(tasks[1].pNext == &tasks[3]);
    assert(tasks[3].pNext == &tasks[2]);
    assert(tasks[2].pNext == &tasks[0]);
    assert(tasks[0].pNext == NULL);

    task_queue_remove(&queue, &tasks[3]);
    assert(tasks[1].pNext == &tasks[2]);
    assert(tasks[3].pNext == NULL);

    task_queue_remove(&queue, &tasks[1]);
    assert(queue.pHead == &tasks[2]);

    task_queue_remove(&queue, &tasks[0]);
    assert(tasks[2].pNext == NULL);

    assert(task_queue_pop_head(&queue) == &tasks[2]);
    assert(queue.pHead == NULL);
    assert(task_queue_pop_head(&queue) == NULL);

    return 0;
}
