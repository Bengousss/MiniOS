/*
 * scheduler.h - Politiques d'ordonnancement (séparées du moteur, cf. TP4)
 *
 * Le noyau ne connaît que deux questions qu'il pose à la politique :
 *   1. select  : quel processus de la file READY élire quand le CPU est libre ?
 *   2. preempt : faut-il retirer le CPU au processus courant ?
 *
 * Politiques fournies :
 *   RR     équitable      : tourniquet, quantum q, file FIFO
 *   PRIO   priorité       : priorité fixe préemptive (0 = plus prioritaire)
 *   AGING  prio + équité  : priorité préemptive avec vieillissement -
 *                           un processus gagne 1 niveau tous les
 *                           'aging_step' ticks passés dans READY
 */
#ifndef MINIOS_SCHEDULER_H
#define MINIOS_SCHEDULER_H

#include "pcb.h"
#include "queue.h"

typedef enum { POL_RR = 0, POL_PRIO, POL_AGING } PolicyId;

typedef struct {
    PolicyId id;
    int      quantum;      /* RR    */
    int      aging_step;   /* AGING */
} Policy;

int         policy_parse(const char *s, PolicyId *id);
const char *policy_name(PolicyId id);
const char *policy_description(PolicyId id);

/* Priorité effective d'un processus prêt à l'instant 'now' */
int sched_effective_priority(const Policy *pol, const PCB *p, int now);

/* Position (dans 'ready') du processus à élire, -1 si file vide */
int sched_select(const Policy *pol, const Queue *ready, const PCB procs[], int now);

/*
 * Faut-il préempter le processus 'running' ?
 * Renvoie la position du candidat dans 'ready' (>= 0) ou -1 (pas de préemption).
 * quantum_used : unités consommées par 'running' depuis son élection.
 */
int sched_preempt(const Policy *pol, const Queue *ready, const PCB procs[],
                  int running, int quantum_used, int now);

#endif
