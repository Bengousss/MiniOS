/*
 * generator.c - Générateur de scénarios aléatoires
 */
#include <stdio.h>
#include "config.h"
#include "generator.h"

static unsigned state = 1;

static unsigned next_rand(void)
{
    /* xorshift32 : simple, portable et reproductible */
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

/* entier uniforme dans [lo, hi] */
static int rnd(int lo, int hi)
{
    return lo + (int)(next_rand() % (unsigned)(hi - lo + 1));
}

int generate_scenario(const char *path, int nprocs, unsigned seed)
{
    FILE *f;
    int i, arrival = 0;

    if (nprocs < 1 || nprocs > MAX_PROCS)
        return -1;
    f = fopen(path, "w");
    if (!f)
        return -1;
    state = seed ? seed : 1;

    fprintf(f, "# Scénario généré automatiquement (graine %u, %d processus)\n", seed, nprocs);
    fprintf(f, "# NOM ARRIVEE PRIORITE | programme\n");
    fprintf(f, "MUTEX M0\nMUTEX M1\nSEM S0 2\n\n");

    for (i = 0; i < nprocs; i++) {
        int seg, nseg = rnd(3, 6), nalloc = 0, len = 0, k;
        int last_cpu = 0;

        if (i > 0)
            arrival += rnd(0, 3);
        fprintf(f, "P%-3d %3d %d |", i + 1, arrival, rnd(0, 4));

        for (seg = 0; seg < nseg && len < MAX_INSTR - 12; seg++) {
            int r = rnd(1, 100);
            if (r <= 40 && last_cpu)
                r = 41;                    /* évite "CPU a CPU b" : on fait une I/O */
            last_cpu = r <= 40;
            if (r <= 40) {
                fprintf(f, " CPU %d", rnd(1, 5));
                len += 1;
            } else if (r <= 60) {
                fprintf(f, " IO %d", rnd(2, 6));
                len += 1;
            } else if (r <= 75) {
                int m = rnd(0, 1);
                fprintf(f, " LOCK M%d CPU %d UNLOCK M%d", m, rnd(1, 3), m);
                len += 3;
            } else if (r <= 85) {
                fprintf(f, " WAIT S0 CPU %d SIGNAL S0", rnd(1, 3));
                len += 3;
            } else if (nalloc < 3) {
                fprintf(f, " ALLOC %d", 16 * rnd(2, 32));
                nalloc++;
                len += 1;
            } else {
                fprintf(f, " YIELD");
                len += 1;
            }
        }
        /* libération de tous les blocs alloués */
        for (k = 0; k < nalloc; k++)
            fprintf(f, " FREE %d", k);
        if (!last_cpu || nalloc > 0)
            fprintf(f, " CPU %d", rnd(1, 3));
        fputc('\n', f);
    }
    fclose(f);
    return 0;
}
