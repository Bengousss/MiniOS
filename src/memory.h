/*
 * memory.h - Heap utilisateur simulé
 *
 * Un tableau statique de HEAP_SIZE octets, réservé à l'initialisation.
 * Gestion par free list (triée par adresse), stratégie first-fit,
 * avec découpage des blocs et fusion des blocs libres voisins.
 * Chaque bloc commence par un en-tête stocké DANS le heap (comme malloc).
 */
#ifndef MINIOS_MEMORY_H
#define MINIOS_MEMORY_H

/* Codes de retour de mem_free */
#define MEM_OK            0
#define MEM_ERR_INVALID  -1   /* adresse qui n'est pas un bloc          */
#define MEM_ERR_DOUBLE   -2   /* bloc déjà libre : double libération    */
#define MEM_ERR_OWNER    -3   /* bloc appartenant à un autre processus  */

void           mem_init(void);
int            mem_alloc(int size, int owner);   /* équivalent de malloc : adresse ou -1 */
int            mem_free(int addr, int owner);    /* équivalent de free : MEM_OK ou erreur */
int            mem_used(void);                   /* octets occupés dans le heap */

#endif
