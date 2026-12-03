/*
 * context.h - Commutation de contexte des mini-processus
 *
 * Chaque mini-processus est un vrai thread utilisateur (ULT) : il possède
 * sa propre pile et son propre contexte d'exécution (registres du CPU,
 * dont le pointeur d'instruction et le pointeur de pile). L'ordonnanceur
 * de MiniOS passe de l'un à l'autre en sauvegardant / restaurant ce contexte,
 * sans que le noyau du système hôte ne voie quoi que ce soit.
 *
 *   Linux / macOS : ucontext (getcontext, makecontext, swapcontext)
 *   Windows       : fibers (CreateFiber, SwitchToFiber), l'équivalent de
 *                   ucontext fourni par Windows, qui ne propose pas ucontext
 *
 * Tout se passe dans UN SEUL vrai thread : un seul contexte s'exécute à la
 * fois et c'est toujours l'ordonnanceur qui décide de la commutation, ce qui
 * garde la simulation déterministe.
 */
#ifndef MINIOS_CONTEXT_H
#define MINIOS_CONTEXT_H

/* Prépare le contexte de l'ordonnanceur (à appeler avant toute création) */
int  ctx_init(void);

/*
 * Crée le contexte du processus 'slot' : une pile de STACK_SIZE octets et un
 * point d'entrée 'entry'. Renvoie 0 si OK. *context et *stack reçoivent
 * l'adresse du contexte sauvegardé et de la pile, rangées dans le PCB.
 */
int  ctx_create(int slot, void (*entry)(void), void **context, void **stack);

/* Ordonnanceur -> processus : sauvegarde l'ordonnanceur, reprend le processus */
void ctx_resume(int slot);

/* Processus -> ordonnanceur : sauvegarde le processus, reprend l'ordonnanceur */
void ctx_return(int slot);

/* Libère les contextes créés (fin de simulation) */
void ctx_destroy_all(void);


#endif
