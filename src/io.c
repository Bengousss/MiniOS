/*
 * io.c - File I/O triée par date de réveil
 */
#include "config.h"
#include "io.h"

typedef struct {
    int proc;
    int wake;
} IoEntry;

static IoEntry io_queue[MAX_PROCS];
static int     io_count = 0;

void io_reset(void)
{
    io_count = 0;
}

void io_start(int p, int wake_time)
{
    int i;
    if (io_count >= MAX_PROCS)
        return;
    /* insertion triée ; à date égale, ordre d'arrivée dans la file (stable) */
    i = io_count;
    while (i > 0 && io_queue[i - 1].wake > wake_time) {
        io_queue[i] = io_queue[i - 1];
        i--;
    }
    io_queue[i].proc = p;
    io_queue[i].wake = wake_time;
    io_count++;
}

int io_pop_ready(int now)
{
    int p, i;
    if (io_count == 0 || io_queue[0].wake > now)
        return -1;
    p = io_queue[0].proc;
    for (i = 1; i < io_count; i++)
        io_queue[i - 1] = io_queue[i];
    io_count--;
    return p;
}

int io_pending(void)
{
    return io_count;
}
