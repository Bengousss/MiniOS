/*
 * context.c - Commutation de contexte : ucontext (POSIX) ou fibers (Windows)
 *
 * Les deux implémentations offrent exactement la même interface (context.h) :
 * le reste de MiniOS ne sait pas laquelle est utilisée.
 */
#if !defined(_WIN32) && !defined(_XOPEN_SOURCE)
#define _XOPEN_SOURCE 700   /* déclare getcontext / makecontext / swapcontext */
#endif

#include <stdio.h>
#include "config.h"
#include "context.h"

#ifdef _WIN32
/* ==================================================================== */
/*  Windows : fibers                                                     */
/* ==================================================================== */
#include <windows.h>

static LPVOID sched_fiber = NULL;          /* contexte de l'ordonnanceur  */
static LPVOID fibers[MAX_PROCS];           /* un contexte par processus   */
static void (*entries[MAX_PROCS])(void);   /* point d'entrée de chacun    */

static VOID CALLBACK fiber_start(LPVOID param)
{
    int slot = (int)(INT_PTR)param;
    entries[slot]();       /* ne revient jamais : le processus se termine
                              en rendant la main à l'ordonnanceur */
}

int ctx_init(void)
{
    if (sched_fiber == NULL) {
        /* le thread principal devient lui-même une fiber : l'ordonnanceur */
        sched_fiber = ConvertThreadToFiber(NULL);
        if (sched_fiber == NULL)
            return -1;
    }
    return 0;
}

int ctx_create(int slot, void (*entry)(void), void **context, void **stack)
{
    if (fibers[slot] != NULL)              /* reste d'une simulation précédente */
        DeleteFiber(fibers[slot]);
    entries[slot] = entry;
    /* la fiber alloue elle-même sa pile de STACK_SIZE octets */
    fibers[slot] = CreateFiber(STACK_SIZE, fiber_start, (LPVOID)(INT_PTR)slot);
    if (fibers[slot] == NULL)
        return -1;
    *context = fibers[slot];
    *stack = NULL;
    return 0;
}

void ctx_resume(int slot) { SwitchToFiber(fibers[slot]); }
void ctx_return(int slot) { (void)slot; SwitchToFiber(sched_fiber); }

void ctx_destroy_all(void)
{
    int i;
    for (i = 0; i < MAX_PROCS; i++)
        if (fibers[i]) {
            DeleteFiber(fibers[i]);
            fibers[i] = NULL;
        }
}


#else
/* ==================================================================== */
/*  Linux / macOS : ucontext                                             */
/* ==================================================================== */
#include <ucontext.h>

static ucontext_t sched_ctx;               /* contexte de l'ordonnanceur  */
static ucontext_t proc_ctx[MAX_PROCS];     /* un contexte par processus   */

/* Piles des processus : réservées statiquement, une par processus */
static _Alignas(16) unsigned char stacks[MAX_PROCS][STACK_SIZE];

int ctx_init(void)
{
    return 0;   /* sched_ctx est rempli par le premier swapcontext */
}

int ctx_create(int slot, void (*entry)(void), void **context, void **stack)
{
    ucontext_t *uc = &proc_ctx[slot];
    if (getcontext(uc) < 0)
        return -1;
    uc->uc_stack.ss_sp = stacks[slot];       /* la pile du processus       */
    uc->uc_stack.ss_size = STACK_SIZE;
    uc->uc_link = &sched_ctx;                /* si entry() revenait : retour
                                                à l'ordonnanceur           */
    makecontext(uc, entry, 0);               /* point d'entrée du processus */
    *context = uc;
    *stack = stacks[slot];
    return 0;
}

/* swapcontext(a, b) : sauvegarde le contexte courant dans a, charge b */
void ctx_resume(int slot) { swapcontext(&sched_ctx, &proc_ctx[slot]); }
void ctx_return(int slot) { swapcontext(&proc_ctx[slot], &sched_ctx); }

void ctx_destroy_all(void)
{
    /* rien à libérer : piles statiques, contextes réinitialisés à la création */
}


#endif
