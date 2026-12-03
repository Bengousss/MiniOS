/*
 * pcb.c - Initialisation des PCB et noms lisibles
 */
#include <string.h>
#include "pcb.h"

const char *state_name(ProcState s)
{
    switch (s) {
    case ST_NEW:        return "NEW";
    case ST_READY:      return "READY";
    case ST_RUNNING:    return "RUNNING";
    case ST_BLOCKED:    return "BLOCKED";
    case ST_TERMINATED: return "TERMINATED";
    }
    return "?";
}

const char *op_name(OpCode op)
{
    switch (op) {
    case OP_CPU:    return "CPU";
    case OP_IO:     return "IO";
    case OP_ALLOC:  return "ALLOC";
    case OP_FREE:   return "FREE";
    case OP_LOCK:   return "LOCK";
    case OP_UNLOCK: return "UNLOCK";
    case OP_WAIT:   return "WAIT";
    case OP_SIGNAL: return "SIGNAL";
    case OP_YIELD:  return "YIELD";
    }
    return "?";
}

void pcb_init(PCB *p, int pid, const char *name, int arrival, int priority)
{
    int i;
    memset(p, 0, sizeof(*p));
    p->pid = pid;
    strncpy(p->name, name, NAME_LEN - 1);
    p->name[NAME_LEN - 1] = '\0';
    p->state        = ST_NEW;
    p->priority     = priority;
    p->arrival      = arrival;
    p->first_start  = -1;
    p->finish       = -1;
    p->block_reason = BLK_NONE;
    p->block_obj    = -1;
    p->wake_time    = -1;
    for (i = 0; i < MAX_ALLOCS; i++)
        p->allocs[i] = -1;
}
