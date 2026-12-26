#include <assert.h>
#include <stddef.h>
#include "task_queue.h"

static struct TCB_s tasks[4];

static void reset_tasks(void)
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
    TaskQueueInit(&queue);

    assert(TaskQueuePopHead(&queue) == NULL);
    TaskQueueAdd(NULL, &tasks[0]);
    TaskQueueAdd(&queue, NULL);
    TaskQueueRemove(NULL, &tasks[0]);
    TaskQueueRemove(&queue, NULL);
    assert(TaskQueuePopHead(&queue) == NULL);

    reset_tasks();
    tasks[0].priority = 1;
    tasks[1].priority = 3;
    tasks[2].priority = 2;
    tasks[3].priority = 3;

    TaskQueueAdd(&queue, &tasks[0]);
    TaskQueueAdd(&queue, &tasks[1]);
    TaskQueueAdd(&queue, &tasks[2]);
    TaskQueueAdd(&queue, &tasks[3]);

    /* Higher priority first, FIFO among equal priorities. */
    assert(queue.pHead == &tasks[1]);
    assert(tasks[1].pNext == &tasks[3]);
    assert(tasks[3].pNext == &tasks[2]);
    assert(tasks[2].pNext == &tasks[0]);
    assert(tasks[0].pNext == NULL);

    TaskQueueRemove(&queue, &tasks[3]);
    assert(tasks[1].pNext == &tasks[2]);
    assert(tasks[3].pNext == NULL);

    TaskQueueRemove(&queue, &tasks[1]);
    assert(queue.pHead == &tasks[2]);

    TaskQueueRemove(&queue, &tasks[0]);
    assert(tasks[2].pNext == NULL);

    assert(TaskQueuePopHead(&queue) == &tasks[2]);
    assert(queue.pHead == NULL);
    assert(TaskQueuePopHead(&queue) == NULL);

    return 0;
}
