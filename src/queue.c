/*
 * queue.c - File FIFO circulaire
 */
#include "queue.h"

void queue_init(Queue *q)
{
    q->head = 0;
    q->count = 0;
}

int queue_empty(const Queue *q) { return q->count == 0; }
int queue_size(const Queue *q)  { return q->count; }

int queue_push(Queue *q, int v)
{
    if (q->count >= MAX_PROCS)
        return -1;
    q->items[(q->head + q->count) % MAX_PROCS] = v;
    q->count++;
    return 0;
}

int queue_pop(Queue *q)
{
    int v;
    if (q->count == 0)
        return -1;
    v = q->items[q->head];
    q->head = (q->head + 1) % MAX_PROCS;
    q->count--;
    return v;
}

int queue_get(const Queue *q, int i)
{
    if (i < 0 || i >= q->count)
        return -1;
    return q->items[(q->head + i) % MAX_PROCS];
}

int queue_remove_at(Queue *q, int i)
{
    int v, k;
    if (i < 0 || i >= q->count)
        return -1;
    v = queue_get(q, i);
    /* décale les éléments suivants d'une case vers la tête */
    for (k = i; k < q->count - 1; k++)
        q->items[(q->head + k) % MAX_PROCS] = q->items[(q->head + k + 1) % MAX_PROCS];
    q->count--;
    return v;
}
