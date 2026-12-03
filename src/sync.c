/*
 * sync.c - Implémentation des mutex et sémaphores à jetons
 */
#include <string.h>
#include "sync.h"

static Mutex     mutexes[MAX_MUTEX];
static Semaphore sems[MAX_SEM];
static int       nb_mutex = 0;
static int       nb_sem = 0;

void sync_reset(void)
{
    nb_mutex = 0;
    nb_sem = 0;
}

int sync_add_mutex(const char *name)
{
    Mutex *m;
    if (nb_mutex >= MAX_MUTEX || sync_find_mutex(name) >= 0)
        return -1;
    m = &mutexes[nb_mutex];
    memset(m, 0, sizeof *m);
    strncpy(m->name, name, NAME_LEN - 1);
    m->owner = -1;
    queue_init(&m->waiting);
    return nb_mutex++;
}

int sync_add_sem(const char *name, int initial)
{
    Semaphore *s;
    if (nb_sem >= MAX_SEM || initial < 0 || sync_find_sem(name) >= 0)
        return -1;
    s = &sems[nb_sem];
    memset(s, 0, sizeof *s);
    strncpy(s->name, name, NAME_LEN - 1);
    s->initial = initial;
    s->count = initial;
    queue_init(&s->waiting);
    return nb_sem++;
}

int sync_find_mutex(const char *name)
{
    int i;
    for (i = 0; i < nb_mutex; i++)
        if (strcmp(mutexes[i].name, name) == 0)
            return i;
    return -1;
}

int sync_find_sem(const char *name)
{
    int i;
    for (i = 0; i < nb_sem; i++)
        if (strcmp(sems[i].name, name) == 0)
            return i;
    return -1;
}

int        sync_nb_mutex(void) { return nb_mutex; }
Mutex     *sync_mutex(int m)   { return &mutexes[m]; }
Semaphore *sync_sem(int s)     { return &sems[s]; }

/* --- Mutex ------------------------------------------------------------ */

int mutex_lock(int m, int p)
{
    Mutex *mx = &mutexes[m];
    if (mx->owner == -1) {          /* libre : on le prend */
        mx->owner = p;
        return SYNC_ACQUIRED;
    }
    if (mx->owner == p)             /* déjà détenu : auto-interblocage */
        return SYNC_ERROR;
    queue_push(&mx->waiting, p);    /* déjà pris : on attend */
    return SYNC_BLOCK;
}

int mutex_unlock(int m, int p, int *woken)
{
    Mutex *mx = &mutexes[m];
    *woken = -1;
    if (mx->owner != p)             /* seul le détenteur peut libérer */
        return SYNC_ERROR;
    if (!queue_empty(&mx->waiting)) {
        /* transfert direct au premier processus en attente */
        mx->owner = queue_pop(&mx->waiting);
        *woken = mx->owner;
    } else {
        mx->owner = -1;
    }
    return SYNC_ACQUIRED;
}

/* --- Sémaphores à compteur ------------------------------------------- */

int sem_wait_op(int s, int p)
{
    Semaphore *sm = &sems[s];
    if (sm->count > 0) {            /* un jeton disponible */
        sm->count--;
        return SYNC_ACQUIRED;
    }
    queue_push(&sm->waiting, p);    /* compteur nul : blocage */
    return SYNC_BLOCK;
}

void sem_signal_op(int s, int *woken)
{
    Semaphore *sm = &sems[s];
    *woken = -1;
    if (!queue_empty(&sm->waiting))
        *woken = queue_pop(&sm->waiting);   /* le jeton passe directement */
    else
        sm->count++;
}
