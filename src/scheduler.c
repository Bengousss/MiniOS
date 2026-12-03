/*
 * scheduler.c - Implémentation des trois politiques
 *
 * En cas d'égalité de priorité, on choisit le processus le plus ancien
 * dans la file READY (ordre FIFO), et un processus en cours n'est jamais
 * préempté par un processus de même priorité.
 */
#include <ctype.h>
#include "scheduler.h"

static int ieq(const char *a, const char *b)
{
    while (*a && *b) {
        if (toupper((unsigned char)*a) != toupper((unsigned char)*b))
            return 0;
        a++;
        b++;
    }
    return *a == *b;
}

int policy_parse(const char *s, PolicyId *id)
{
    if (ieq(s, "RR"))                               { *id = POL_RR;    return 0; }
    if (ieq(s, "PRIO") || ieq(s, "PRIORITY"))       { *id = POL_PRIO;  return 0; }
    if (ieq(s, "AGING") || ieq(s, "PRIO_AGING"))    { *id = POL_AGING; return 0; }
    return -1;
}

const char *policy_name(PolicyId id)
{
    switch (id) {
    case POL_RR:    return "RR";
    case POL_PRIO:  return "PRIO";
    case POL_AGING: return "AGING";
    }
    return "?";
}

const char *policy_description(PolicyId id)
{
    switch (id) {
    case POL_RR:    return "Round Robin (équitable)";
    case POL_PRIO:  return "Priorité fixe préemptive";
    case POL_AGING: return "Priorité préemptive avec vieillissement";
    }
    return "?";
}

int sched_effective_priority(const Policy *pol, const PCB *p, int now)
{
    if (pol->id == POL_AGING && p->state == ST_READY) {
        int bonus = (now - p->ready_since) / pol->aging_step;
        int eff = p->priority - bonus;
        return eff < 0 ? 0 : eff;
    }
    return p->priority;
}

/* Position du processus prêt de meilleure priorité effective (FIFO si égalité) */
static int best_priority_pos(const Policy *pol, const Queue *ready,
                             const PCB procs[], int now)
{
    int i, best = -1, best_prio = 0;
    for (i = 0; i < queue_size(ready); i++) {
        int eff = sched_effective_priority(pol, &procs[queue_get(ready, i)], now);
        if (best < 0 || eff < best_prio) {   /* '<' strict : garde le plus ancien */
            best = i;
            best_prio = eff;
        }
    }
    return best;
}

int sched_select(const Policy *pol, const Queue *ready, const PCB procs[], int now)
{
    if (queue_empty(ready))
        return -1;
    switch (pol->id) {
    case POL_RR:
        return 0;                           /* tête de la file FIFO */
    case POL_PRIO:
    case POL_AGING:
        return best_priority_pos(pol, ready, procs, now);
    }
    return 0;
}

int sched_preempt(const Policy *pol, const Queue *ready, const PCB procs[],
                  int running, int quantum_used, int now)
{
    int pos;
    if (running < 0 || queue_empty(ready))
        return -1;
    switch (pol->id) {
    case POL_RR:
        /* quantum épuisé : le suivant dans la file prend la main */
        return quantum_used >= pol->quantum ? 0 : -1;
    case POL_PRIO:
    case POL_AGING:
        /* un processus prêt strictement plus prioritaire arrive */
        pos = best_priority_pos(pol, ready, procs, now);
        if (sched_effective_priority(pol, &procs[queue_get(ready, pos)], now)
            < procs[running].run_prio)
            return pos;
        return -1;
    }
    return -1;
}
