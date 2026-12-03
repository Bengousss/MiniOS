/*
 * queue.h - File FIFO d'indices de processus (tableau circulaire, cf. TP4 A2)
 *
 * Utilisée pour la file READY, les files d'attente des mutex et des
 * sémaphores. Le retrait au milieu (queue_remove_at) sert aux politiques
 * à priorité qui ne prennent pas forcément la tête de file.
 */
#ifndef MINIOS_QUEUE_H
#define MINIOS_QUEUE_H

#include "config.h"

typedef struct {
    int items[MAX_PROCS];
    int head;   /* indice du premier élément */
    int count;  /* nombre d'éléments         */
} Queue;

void queue_init(Queue *q);
int  queue_empty(const Queue *q);
int  queue_size(const Queue *q);
int  queue_push(Queue *q, int v);           /* 0 si OK, -1 si pleine     */
int  queue_pop(Queue *q);                   /* -1 si vide                */
int  queue_get(const Queue *q, int i);      /* i-ème élément depuis la tête */
int  queue_remove_at(Queue *q, int i);      /* retire le i-ème, le renvoie */

#endif
