/*
 * loader.h - Chargement d'un fichier scénario (.txt)
 *
 * Format ('#' = commentaire) :
 *
 *   MUTEX <nom>                      déclare un mutex
 *   SEM   <nom> <valeur_initiale>    déclare un sémaphore à jetons
 *   <nom> <arrivée> <priorité> | <instructions...>
 *
 *   Instructions : CPU n | IO n | ALLOC n | FREE k |
 *                  LOCK mutex | UNLOCK mutex | WAIT sem | SIGNAL sem | YIELD
 */
#ifndef MINIOS_LOADER_H
#define MINIOS_LOADER_H

#include <stddef.h>
#include "pcb.h"

int load_scenario(const char *filename, PCB procs[], int max_procs,
                  char *err, size_t errlen);

#endif
