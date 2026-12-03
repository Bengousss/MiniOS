/*
 * kernel.h - Noyau de MiniOS : état global du système et boucle principale
 */
#ifndef MINIOS_KERNEL_H
#define MINIOS_KERNEL_H

#include "config.h"
#include "pcb.h"
#include "queue.h"
#include "scheduler.h"

/* Issue de la simulation */
#define SIM_OK        0
#define SIM_DEADLOCK  1   /* des processus restent bloqués pour toujours */
#define SIM_TIMEOUT   2   /* garde-fou MAX_SIM_TIME atteint               */

typedef struct {
    PCB    procs[MAX_PROCS];      /* table des processus                    */
    int    nprocs;
    Queue  ready;                 /* file READY                             */
    int    terminated[MAX_PROCS]; /* file TERMINATED (ordre de fin)         */
    int    nterm;
    int    running;               /* processus RUNNING, -1 = CPU libre      */
    int    last_run;              /* dernier processus à avoir eu le CPU    */
    int    time;                  /* horloge logique (ticks)                */
    Policy policy;

    /* compteurs globaux */
    int    context_switches;
    int    preemptions;
    int    busy_ticks;
    int    status;
} System;

extern System sys;

/* Prépare le système (copie des PCB chargés, heap, files, contextes) ; 0 si OK */
int  kernel_init(const PCB procs[], int n, Policy pol);

/* Exécute la boucle d'ordonnancement jusqu'à terminaison de tous les processus */
int  kernel_run(void);

/* Libère les contextes des processus (après la simulation) */
void kernel_cleanup(void);

#endif
