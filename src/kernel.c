/*
 * kernel.c - Moteur de MiniOS
 *
 * Chaque mini-processus est un vrai thread utilisateur : il exécute la
 * fonction process_main() sur sa propre pile, dans son propre contexte
 * (ucontext / fibers, cf. context.h). L'ordonnanceur tourne dans le contexte
 * principal et passe d'un processus à l'autre par commutation de contexte.
 *
 * Simulation à temps discret : une itération de la boucle = 1 tick.
 * Déroulement d'un tick t (même moteur pour toutes les politiques, cf. TP4) :
 *
 *   1. admission   : NEW -> READY pour les processus arrivés (contexte créé)
 *   2. réveils I/O : BLOCKED -> READY pour les I/O terminées à t
 *   3. préemption  : la politique peut retirer le CPU au processus courant
 *                    (après 1 et 2 : les arrivées passent avant la réinsertion)
 *   4. élection    : si le CPU est libre, la politique choisit un processus ;
 *                    l'ordonnanceur lui rend la main (ctx_resume) et il exécute
 *                    ses appels système jusqu'à demander une unité de CPU
 *   5. exécution   : le processus RUNNING consomme 1 unité de CPU
 *   6. comptabilité: temps READY / BLOCKED de chacun, trace du tick
 *   7. fin du tick : le processus reprend à t+1 ; si son instruction CPU est
 *                    finie, il enchaîne ses appels système (I/O, LOCK...)
 *
 * Un processus rend toujours la main à l'ordonnanceur (ctx_return) :
 * avant chaque unité de CPU, quand il se bloque, cède le CPU ou se termine.
 * C'est ce qui permet à l'ordonnanceur de le préempter entre deux unités.
 */
#include <stdio.h>
#include <string.h>
#include "kernel.h"
#include "context.h"
#include "memory.h"
#include "sync.h"
#include "io.h"
#include "trace.h"

System sys;

static int  quantum_used;   /* unités consommées par le processus courant */
static char msg[400];

/* ------------------------------------------------------------------ */
/*  Transitions d'état (toutes passent par ici -> toutes sont tracées) */
/* ------------------------------------------------------------------ */

static void set_state(int p, ProcState s, const char *why)
{
    PCB *pc = &sys.procs[p];
    ProcState old = pc->state;
    pc->state = s;
    trace_transition(sys.time, pc, old, s, why);
}

static void make_ready(int p, const char *why)
{
    PCB *pc = &sys.procs[p];
    pc->block_reason = BLK_NONE;
    pc->block_obj = -1;
    pc->ready_since = sys.time;
    queue_push(&sys.ready, p);
    set_state(p, ST_READY, why);
}

static void wake_from_sync(int p, const char *what)
{
    snprintf(msg, sizeof msg, "obtient %s", what);
    make_ready(p, msg);
}

/* ================================================================== */
/*  CÔTÉ PROCESSUS : code exécuté sur la pile du mini-processus        */
/* ================================================================== */

/* Le processus rend la main à l'ordonnanceur (sauvegarde de son contexte) */
static void give_back(int p)
{
    ctx_return(p);
    /* ... l'exécution reprend ici quand l'ordonnanceur le relance */
}

/* Demande une unité de CPU : le processus s'arrête jusqu'à l'avoir reçue */
static void use_cpu_unit(int p)
{
    sys.procs[p].waits_cpu = 1;
    give_back(p);
}

/* Bloque le processus courant puis rend la main */
static void block_me(int p, BlockReason why, int obj, const char *txt)
{
    PCB *pc = &sys.procs[p];
    pc->block_reason = why;
    pc->block_obj = obj;
    sys.running = -1;
    set_state(p, ST_BLOCKED, txt);
    give_back(p);
}

/* Libère tout ce que le processus possède encore, puis TERMINATED */
static void terminate(int p)
{
    PCB *pc = &sys.procs[p];
    int k, woken;

    /* mutex encore détenus (d'après le PCB) : libération forcée */
    for (k = 0; k < sync_nb_mutex(); k++) {
        if (pc->held_mutex[k]) {
            pc->held_mutex[k] = 0;
            snprintf(msg, sizeof msg, ": fini en détenant %s|libéré par l'OS",
                     sync_mutex(k)->name);
            trace_info(sys.time, pc, EV_ERR, msg);
            mutex_unlock(k, p, &woken);
            if (woken >= 0) {
                sys.procs[woken].held_mutex[k] = 1;
                wake_from_sync(woken, sync_mutex(k)->name);
            }
        }
    }
    /* fuites mémoire : blocs jamais libérés */
    for (k = 0; k < pc->n_allocs; k++) {
        if (pc->alloc_state[k] == H_ALLOCATED) {
            snprintf(msg, sizeof msg, ": fuite de %d o|récupérée par l'OS", pc->alloc_size[k]);
            trace_info(sys.time, pc, EV_ERR, msg);
            mem_free(pc->allocs[k], pc->pid);
            pc->alloc_state[k] = H_FREED;
        }
    }
    pc->finish = sys.time;
    sys.terminated[sys.nterm++] = p;
    if (sys.running == p)
        sys.running = -1;
    set_state(p, ST_TERMINATED, "");
}

/* --- Appels système (instantanés) ----------------------------------- */

static void sys_io(int p, int duration)
{
    PCB *pc = &sys.procs[p];
    pc->wake_time = sys.time + duration;
    io_start(p, pc->wake_time);
    snprintf(msg, sizeof msg, "I/O de %d u, fin à t=%d", duration, pc->wake_time);
    block_me(p, BLK_IO, -1, msg);
}

static void sys_alloc(int p, int size)
{
    PCB *pc = &sys.procs[p];
    int k = pc->n_allocs++;
    pc->alloc_size[k] = size;
    pc->allocs[k] = mem_alloc(size, pc->pid);
    if (pc->allocs[k] < 0) {
        pc->alloc_state[k] = H_FAILED;
        snprintf(msg, sizeof msg, ": ALLOC %d o|aucun bloc libre assez grand", size);
        trace_info(sys.time, pc, EV_ERR, msg);
    } else {
        pc->alloc_state[k] = H_ALLOCATED;
        snprintf(msg, sizeof msg, "ALLOC %d o|tas : %d / %d o", size, mem_used(), HEAP_SIZE);
        trace_info(sys.time, pc, EV_MEM, msg);
    }
}

static void sys_free(int p, int k)
{
    PCB *pc = &sys.procs[p];
    if (pc->alloc_state[k] == H_ALLOCATED) {
        int r = mem_free(pc->allocs[k], pc->pid);
        pc->alloc_state[k] = H_FREED;
        snprintf(msg, sizeof msg, r == MEM_OK ? "FREE %d o" : ": FREE %d o|refusé par l'allocateur", pc->alloc_size[k]);
        trace_info(sys.time, pc, r == MEM_OK ? EV_MEM : EV_ERR, msg);
    } else if (pc->alloc_state[k] == H_FREED) {
        snprintf(msg, sizeof msg, ": double FREE|bloc #%d déjà libéré, ignoré", k);
        trace_info(sys.time, pc, EV_ERR, msg);
    } else {
        snprintf(msg, sizeof msg, ": FREE|bloc #%d jamais alloué, ignoré", k);
        trace_info(sys.time, pc, EV_ERR, msg);
    }
}

static void sys_lock(int p, int m)
{
    PCB *pc = &sys.procs[p];
    int r = mutex_lock(m, p);
    if (r == SYNC_ACQUIRED) {
        pc->held_mutex[m] = 1;
        snprintf(msg, sizeof msg, "LOCK %s", sync_mutex(m)->name);
        trace_info(sys.time, pc, EV_SYNC, msg);
    } else if (r == SYNC_BLOCK) {
        snprintf(msg, sizeof msg, "%s pris par %s", sync_mutex(m)->name,
                 sys.procs[sync_mutex(m)->owner].name);
        block_me(p, BLK_MUTEX, m, msg);
        /* réveillé : le mutex lui a été transmis par UNLOCK */
    } else {
        snprintf(msg, sizeof msg, ": LOCK %s|déjà détenu, ignoré",
                 sync_mutex(m)->name);
        trace_info(sys.time, pc, EV_ERR, msg);
    }
}

static void sys_unlock(int p, int m)
{
    PCB *pc = &sys.procs[p];
    int woken, r = mutex_unlock(m, p, &woken);
    if (r == SYNC_ERROR) {
        snprintf(msg, sizeof msg, ": UNLOCK %s|sans le détenir, ignoré", sync_mutex(m)->name);
        trace_info(sys.time, pc, EV_ERR, msg);
        return;
    }
    snprintf(msg, sizeof msg, "UNLOCK %s|%s%s", sync_mutex(m)->name,
             woken >= 0 ? "transmis à " : "", woken >= 0 ? sys.procs[woken].name : "");
    trace_info(sys.time, pc, EV_SYNC, msg);
    pc->held_mutex[m] = 0;
    if (woken >= 0) {
        sys.procs[woken].held_mutex[m] = 1;          /* transmis */
        wake_from_sync(woken, sync_mutex(m)->name);
    }
}

static void sys_wait(int p, int s)
{
    PCB *pc = &sys.procs[p];
    if (sem_wait_op(s, p) == SYNC_ACQUIRED) {
        pc->sem_tokens[s]++;
        snprintf(msg, sizeof msg, "WAIT %s|jetons restants : %d",
                 sync_sem(s)->name, sync_sem(s)->count);
        trace_info(sys.time, pc, EV_SYNC, msg);
    } else {
        snprintf(msg, sizeof msg, "%s : plus de jeton", sync_sem(s)->name);
        block_me(p, BLK_SEM, s, msg);
        /* réveillé : le jeton lui a été transmis par SIGNAL */
    }
}

static void sys_signal(int p, int s)
{
    PCB *pc = &sys.procs[p];
    int woken;
    if (pc->sem_tokens[s] > 0)
        pc->sem_tokens[s]--;
    sem_signal_op(s, &woken);
    snprintf(msg, sizeof msg, "SIGNAL %s|%s%s", sync_sem(s)->name,
             woken >= 0 ? "jeton transmis à " : "", woken >= 0 ? sys.procs[woken].name : "");
    trace_info(sys.time, pc, EV_SYNC, msg);
    if (woken >= 0) {
        char what[64];
        sys.procs[woken].sem_tokens[s]++;            /* jeton transmis */
        snprintf(what, sizeof what, "un jeton de %s", sync_sem(s)->name);
        wake_from_sync(woken, what);
    }
}

static void sys_yield(int p)
{
    /* suspension volontaire : le processus rend le CPU et retourne en READY */
    sys.running = -1;
    make_ready(p, "YIELD : cède le CPU");
    give_back(p);
}

/*
 * Point d'entrée de TOUS les mini-processus (via makecontext / CreateFiber).
 * Il s'exécute sur la pile du processus : à chaque commutation, ses registres
 * et sa pile d'appels sont conservés avec son contexte, et il reprend
 * exactement là où il s'était arrêté. Le compteur ordinal du programme
 * (pc->pc) et le temps restant (pc->remaining) sont aussi tenus dans le PCB.
 */
static void process_main(void)
{
    int p = sys.running;                 /* le processus qu'on vient d'élire */
    PCB *pc = &sys.procs[p];

    for (pc->pc = 0; pc->pc < pc->prog_len; pc->pc++) {
        Instruction in = pc->prog[pc->pc];
        switch (in.op) {
        case OP_CPU:
            for (pc->remaining = in.arg; pc->remaining > 0; pc->remaining--)
                use_cpu_unit(p);         /* rend la main avant chaque unité */
            break;
        case OP_IO:     sys_io(p, in.arg);     break;
        case OP_ALLOC:  sys_alloc(p, in.arg);  break;
        case OP_FREE:   sys_free(p, in.arg);   break;
        case OP_LOCK:   sys_lock(p, in.arg);   break;
        case OP_UNLOCK: sys_unlock(p, in.arg); break;
        case OP_WAIT:   sys_wait(p, in.arg);   break;
        case OP_SIGNAL: sys_signal(p, in.arg); break;
        case OP_YIELD:  sys_yield(p);          break;
        }
    }
    terminate(p);
    give_back(p);                        /* ne sera plus jamais relancé */
}

/* ================================================================== */
/*  CÔTÉ ORDONNANCEUR : contexte principal                             */
/* ================================================================== */

/* Relance un processus : il s'exécute jusqu'à rendre la main */
static void run_process(int p)
{
    sys.procs[p].waits_cpu = 0;
    ctx_resume(p);
}

static void admit_arrivals(void)
{
    int i;
    for (i = 0; i < sys.nprocs; i++) {
        PCB *p = &sys.procs[i];
        if (p->state != ST_NEW || p->arrival > sys.time)
            continue;
        /* création du thread utilisateur : pile + contexte d'exécution */
        if (ctx_create(i, process_main, &p->context, &p->stack) < 0) {
            if (!p->wait_logged) {
                trace_info(sys.time, p, EV_ERR,
                           ": contexte impossible|admission différée");
                p->wait_logged = 1;
            }
            continue;
        }
        make_ready(i, "");
    }
}

static void check_preemption(void)
{
    int pos, cand, p = sys.running;

    if (p < 0)
        return;
    pos = sched_preempt(&sys.policy, &sys.ready, sys.procs, p, quantum_used, sys.time);
    if (pos < 0) {
        /* RR : quantum épuisé mais personne n'attend -> nouveau quantum */
        if (sys.policy.id == POL_RR && quantum_used >= sys.policy.quantum)
            quantum_used = 0;
        return;
    }
    cand = queue_get(&sys.ready, pos);
    if (sys.policy.id == POL_RR)
        snprintf(msg, sizeof msg, "quantum épuisé");
    else
        snprintf(msg, sizeof msg, "préempté par %s (prio %d < %d)", sys.procs[cand].name,
                 sched_effective_priority(&sys.policy, &sys.procs[cand], sys.time),
                 sys.procs[p].run_prio);
    /* son contexte est déjà sauvegardé : il attend une unité de CPU */
    sys.preemptions++;
    sys.running = -1;
    make_ready(p, msg);
}

static void dispatch(int p)
{
    PCB *pc = &sys.procs[p];

    if (sys.last_run != p)
        sys.context_switches++;          /* on charge un autre contexte */
    quantum_used = 0;
    pc->run_prio = sched_effective_priority(&sys.policy, pc, sys.time);
    if (pc->first_start < 0)
        pc->first_start = sys.time;
    sys.running = p;
    sys.last_run = p;

    if (sys.policy.id == POL_RR)
        msg[0] = '\0';
    else if (pc->run_prio != pc->priority)
        snprintf(msg, sizeof msg, "prio %d (vieillie, %d au départ)", pc->run_prio, pc->priority);
    else
        snprintf(msg, sizeof msg, "prio %d", pc->run_prio);
    set_state(p, ST_RUNNING, msg);

    /* Un processus préempté s'était arrêté en attendant une unité de CPU :
       il la recevra à l'étape 5. Sinon (nouveau, réveillé, après YIELD), on le
       relance pour qu'il exécute ses appels système jusqu'au prochain calcul. */
    if (!pc->waits_cpu)
        run_process(p);
}

/* Tant que le CPU est libre et que des processus sont prêts : élire */
static void schedule(void)
{
    int guard = 0;
    while (sys.running < 0 && !queue_empty(&sys.ready) && guard++ < 4 * MAX_PROCS) {
        int pos = sched_select(&sys.policy, &sys.ready, sys.procs, sys.time);
        dispatch(queue_remove_at(&sys.ready, pos));   /* peut bloquer : on réélit */
    }
}

/* ------------------------------------------------------------------ */
/*  Fin de simulation bloquée                                           */
/* ------------------------------------------------------------------ */

static int future_arrivals(void)
{
    int i;
    for (i = 0; i < sys.nprocs; i++)
        if (sys.procs[i].state == ST_NEW && sys.procs[i].arrival > sys.time)
            return 1;
    return 0;
}

static void report_stuck(void)
{
    int i;
    trace_info(sys.time, NULL, EV_ERR,
               ": INTERBLOCAGE|plus aucun processus ne peut avancer");
    for (i = 0; i < sys.nprocs; i++) {
        const PCB *p = &sys.procs[i];
        if (p->state == ST_BLOCKED && p->block_reason == BLK_MUTEX) {
            int o = sync_mutex(p->block_obj)->owner;
            snprintf(msg, sizeof msg, ": bloqué sur %s|détenu par %s", sync_mutex(p->block_obj)->name,
                     o >= 0 ? sys.procs[o].name : "personne");
            trace_info(sys.time, p, EV_ERR, msg);
        } else if (p->state == ST_BLOCKED && p->block_reason == BLK_SEM) {
            snprintf(msg, sizeof msg, ": bloqué sur %s|0 jeton, aucun SIGNAL à venir",
                     sync_sem(p->block_obj)->name);
            trace_info(sys.time, p, EV_ERR, msg);
        } else if (p->state == ST_NEW) {
            trace_info(sys.time, p, EV_ERR, ": jamais admis|contexte impossible à créer");
        }
    }
}

/* ------------------------------------------------------------------ */
/*  API                                                                 */
/* ------------------------------------------------------------------ */

int kernel_init(const PCB procs[], int n, Policy pol)
{
    memset(&sys, 0, sizeof sys);
    memcpy(sys.procs, procs, sizeof(PCB) * (size_t)n);
    sys.nprocs = n;
    sys.policy = pol;
    sys.running = -1;
    sys.last_run = -1;
    queue_init(&sys.ready);
    mem_init();
    io_reset();
    quantum_used = 0;
    return ctx_init();
}

int kernel_run(void)
{
    int i, p;

    while (sys.nterm < sys.nprocs) {
        if (sys.time >= MAX_SIM_TIME) {
            trace_info(sys.time, NULL, EV_ERR, ": durée maximale|arrêt de la simulation");
            sys.status = SIM_TIMEOUT;
            break;
        }

        /* 1-2. arrivées et fins d'I/O */
        admit_arrivals();
        while ((p = io_pop_ready(sys.time)) >= 0)
            make_ready(p, "fin d'I/O");

        /* 3-4. préemption éventuelle puis élection */
        check_preemption();
        schedule();

        if (sys.nterm == sys.nprocs)
            break;
        if (sys.running < 0 && queue_empty(&sys.ready) && io_pending() == 0
            && !future_arrivals()) {
            report_stuck();
            sys.status = SIM_DEADLOCK;
            break;
        }

        /* 5. exécution d'une unité de temps CPU */
        if (sys.running >= 0) {
            quantum_used++;
            sys.procs[sys.running].cpu_remaining--;
            sys.busy_ticks++;
        }

        /* 6. comptabilité du tick [t, t+1[ */
        trace_tick();
        for (i = 0; i < sys.nprocs; i++) {
            PCB *pc = &sys.procs[i];
            if (pc->state == ST_READY)
                pc->time_ready++;
            else if (pc->state == ST_BLOCKED)
                pc->time_blocked++;
        }
        sys.time++;

        /* 7. le processus reprend à t+1 : s'il a fini son instruction CPU,
              il exécute ses appels système suivants (peut bloquer, finir) */
        if (sys.running >= 0)
            run_process(sys.running);
    }

    return sys.status;
}

void kernel_cleanup(void)
{
    ctx_destroy_all();
}
