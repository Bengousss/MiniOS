/*
 * trace.h - Traces d'exécution, statistiques et graphique
 *
 * Console + fichier texte <scenario>_<POLITIQUE>_trace.txt :
 *   - la chronologie des événements (changements d'état, appels système) ;
 *   - le tableau des durées par processus et les statistiques globales.
 * Page HTML <scenario>_<POLITIQUE>_graphique.html :
 *   - le graphique : périodes d'exécution/blocage + évolution du CPU.
 */
#ifndef MINIOS_TRACE_H
#define MINIOS_TRACE_H

#include "kernel.h"

/* Catégories d'événements sans changement d'état */
#define EV_MEM   "MEMOIRE"
#define EV_SYNC  "SYNC"
#define EV_ERR   "ERREUR"

int  trace_begin(const char *scenario, const char *out_prefix);
void trace_transition(int t, const PCB *p, ProcState from, ProcState to, const char *why);
void trace_info(int t, const PCB *p, const char *kind, const char *msg);
void trace_tick(void);   /* mémorise l'état de chaque processus au tick sys.time */
void trace_end(void);    /* statistiques (console) + graphique (HTML) */

#endif
