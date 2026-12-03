/*
 * pcb.h - Process Control Block et "programme" d'un mini-processus
 *
 * Un mini-processus est un thread utilisateur simulé (ULT, cf. TP3) :
 * il n'existe que dans MiniOS, le noyau Linux/Windows ne le voit pas.
 * Son "code" est une liste d'instructions lue dans le fichier scénario.
 */
#ifndef MINIOS_PCB_H
#define MINIOS_PCB_H

#include "config.h"

/* Les 5 états du modèle classique (TP2) */
typedef enum {
    ST_NEW = 0,
    ST_READY,
    ST_RUNNING,
    ST_BLOCKED,
    ST_TERMINATED
} ProcState;

/* Raison d'un blocage */
typedef enum {
    BLK_NONE = 0,
    BLK_IO,
    BLK_MUTEX,
    BLK_SEM
} BlockReason;

/* Jeu d'instructions des mini-processus */
typedef enum {
    OP_CPU = 0,  /* CPU n     : calcul pendant n unités de temps          */
    OP_IO,       /* IO n      : entrée/sortie bloquante de n unités       */
    OP_ALLOC,    /* ALLOC n   : demande n octets dans le heap simulé      */
    OP_FREE,     /* FREE k    : libère le k-ième bloc alloué (k >= 0)     */
    OP_LOCK,     /* LOCK M    : verrouille le mutex M                     */
    OP_UNLOCK,   /* UNLOCK M  : déverrouille le mutex M                   */
    OP_WAIT,     /* WAIT S    : prend un jeton du sémaphore S             */
    OP_SIGNAL,   /* SIGNAL S  : rend un jeton au sémaphore S              */
    OP_YIELD     /* YIELD     : cède volontairement le CPU (sans argument) */
} OpCode;

typedef struct {
    OpCode op;
    int    arg;  /* durée, taille, n° de bloc ou indice de ressource */
} Instruction;

/* État d'un bloc mémoire du processus (n-ième ALLOC) */
enum { H_UNUSED = 0, H_ALLOCATED, H_FREED, H_FAILED };

typedef struct {
    /* --- Identification --- */
    int  pid;
    char name[NAME_LEN];

    /* --- Ordonnancement --- */
    ProcState   state;
    int         priority;      /* priorité de base : 0 = la plus haute     */
    int         run_prio;      /* priorité effective au moment de l'élection */
    int         ready_since;   /* date d'entrée dans READY (vieillissement) */
    int         wait_logged;   /* admission différée déjà signalée         */

    /* --- Programme, pile et contexte d'exécution --- */
    Instruction prog[MAX_INSTR];
    int         prog_len;
    int         pc;            /* compteur ordinal : instruction en cours  */
    int         remaining;     /* unités restantes sur l'instruction CPU   */
    void       *context;       /* contexte sauvegardé (ucontext_t / fiber) */
    void       *stack;         /* pile du processus (STACK_SIZE octets)    */
    int         waits_cpu;     /* 1 = arrêté en attendant une unité de CPU */

    /* --- Ressources allouées --- */
    int  allocs[MAX_ALLOCS];      /* mémoire : adresses des blocs          */
    int  alloc_size[MAX_ALLOCS];
    int  alloc_state[MAX_ALLOCS]; /* H_UNUSED / H_ALLOCATED / H_FREED / H_FAILED */
    int  n_allocs;
    BlockReason block_reason;     /* I/O, mutex ou sémaphore attendu       */
    int  block_obj;               /* mutex / sémaphore attendu             */
    int  wake_time;               /* I/O : date de réveil                  */
    int  held_mutex[MAX_MUTEX];   /* 1 si le processus détient ce mutex    */
    int  sem_tokens[MAX_SEM];     /* jetons détenus par sémaphore          */

    /* --- Informations temporelles --- */
    int arrival;
    int first_start;           /* début : -1 tant que jamais exécuté       */
    int finish;                /* fin   : -1 tant que non terminé          */
    int cpu_total;             /* somme des CPU n du programme             */
    int cpu_remaining;         /* exécution restante                       */
    int time_ready;            /* durée d'attente (READY)                  */
    int time_blocked;          /* durée de blocage (BLOCKED)               */
} PCB;

const char *state_name(ProcState s);
const char *op_name(OpCode op);
void        pcb_init(PCB *p, int pid, const char *name, int arrival, int priority);

#endif
