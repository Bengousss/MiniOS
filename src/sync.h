/*
 * sync.h - Mutex et sémaphores de MiniOS
 *
 * Nos mini-processus sont des threads utilisateur (ULT) : on ne peut PAS
 * utiliser pthread_mutex / sem_t (TP3) car un blocage réel bloquerait tout
 * MiniOS. Ces primitives sont donc implémentées par MiniOS lui-même :
 * un processus qui doit attendre est mis dans la file d'attente de la
 * ressource et passe à l'état BLOCKED ; le noyau gère les transitions.
 *
 * Politique de réveil : FIFO, avec transfert direct ("handoff") du mutex
 * ou du jeton au processus réveillé -> pas de famine sur une ressource.
 */
#ifndef MINIOS_SYNC_H
#define MINIOS_SYNC_H

#include "config.h"
#include "queue.h"

typedef struct {
    char  name[NAME_LEN];
    int   owner;        /* indice du processus détenteur, -1 si libre */
    Queue waiting;      /* processus bloqués sur ce mutex             */
} Mutex;

typedef struct {
    char  name[NAME_LEN];
    int   initial;
    int   count;        /* jetons disponibles                          */
    Queue waiting;      /* processus bloqués sur ce sémaphore          */
} Semaphore;

/* Résultats des opérations */
#define SYNC_ACQUIRED   1    /* ressource obtenue, le processus continue */
#define SYNC_BLOCK      0    /* le processus doit être bloqué            */
#define SYNC_ERROR     -1    /* opération illégale (ignorée)             */

void sync_reset(void);
int  sync_add_mutex(const char *name);            /* indice ou -1 */
int  sync_add_sem(const char *name, int initial); /* indice ou -1 */
int  sync_find_mutex(const char *name);
int  sync_find_sem(const char *name);
int  sync_nb_mutex(void);
Mutex     *sync_mutex(int m);
Semaphore *sync_sem(int s);

int  mutex_lock(int m, int p);                  /* SYNC_ACQUIRED / SYNC_BLOCK / SYNC_ERROR */
int  mutex_unlock(int m, int p, int *woken);    /* *woken = processus réveillé ou -1 */
int  sem_wait_op(int s, int p);                 /* SYNC_ACQUIRED / SYNC_BLOCK */
void sem_signal_op(int s, int *woken);

#endif
