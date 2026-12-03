/*
 * config.h - Constantes globales de MiniOS
 *
 * Toutes les tailles sont statiques : MiniOS n'utilise pas malloc pour ses
 * structures internes (comme un vrai noyau qui dimensionne ses tables au boot).
 */
#ifndef MINIOS_CONFIG_H
#define MINIOS_CONFIG_H

#define MAX_PROCS        64     /* nombre max de mini-processus            */
#define MAX_INSTR        64     /* instructions max par programme          */
#define MAX_ALLOCS       16     /* ALLOC max par processus                 */
#define MAX_MUTEX        16     /* mutex max déclarés dans un scénario     */
#define MAX_SEM          16     /* sémaphores max déclarés                 */
#define NAME_LEN         16     /* longueur max d'un nom (P1, M0, ...)     */

#define HEAP_SIZE        8192   /* taille du heap simulé (octets)          */
#define STACK_SIZE       65536  /* pile (vraie) de chaque processus : 64 Ko */

#define MAX_SIM_TIME     100000 /* garde-fou : arrêt si la simulation boucle */

#define DEFAULT_QUANTUM  2      /* quantum par défaut pour RR              */
#define DEFAULT_AGING    3      /* ticks d'attente pour gagner 1 niveau    */

#endif
