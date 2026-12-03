/*
 * loader.c - Lecture et validation du fichier scénario
 *
 * Deux passes : la première lit les déclarations (MUTEX, SEM), la seconde
 * les processus. Toute erreur est signalée avec son numéro de ligne et
 * arrête le chargement.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include "loader.h"
#include "sync.h"

#define LINE_LEN   1024
#define MAX_TOKENS (2 * MAX_INSTR + 8)
#define SEPARATORS " \t\r\n"

/* Conversion stricte d'un entier ; 0 si OK, -1 sinon */
static int parse_int(const char *s, int *out)
{
    char *end;
    long v;
    if (s == NULL || *s == '\0')
        return -1;
    v = strtol(s, &end, 10);
    if (*end != '\0' || v < INT_MIN || v > INT_MAX)
        return -1;
    *out = (int)v;
    return 0;
}

/* Découpe une chaîne en mots ; renvoie le nombre de mots */
static int tokenize(char *s, char *tok[], int max)
{
    int n = 0;
    char *t = strtok(s, SEPARATORS);
    while (t && n < max) {
        tok[n++] = t;
        t = strtok(NULL, SEPARATORS);
    }
    return n;
}

static int parse_op(const char *w, OpCode *op)
{
    static const struct { const char *name; OpCode op; } table[] = {
        {"CPU", OP_CPU}, {"IO", OP_IO}, {"ALLOC", OP_ALLOC}, {"FREE", OP_FREE},
        {"LOCK", OP_LOCK}, {"UNLOCK", OP_UNLOCK}, {"WAIT", OP_WAIT},
        {"SIGNAL", OP_SIGNAL}, {"YIELD", OP_YIELD}
    };
    size_t i;
    for (i = 0; i < sizeof table / sizeof table[0]; i++)
        if (strcmp(w, table[i].name) == 0) {
            *op = table[i].op;
            return 0;
        }
    return -1;
}

#define FAIL(...) do { snprintf(err, errlen, __VA_ARGS__); fclose(f); return -1; } while (0)

int load_scenario(const char *filename, PCB procs[], int max_procs,
                  char *err, size_t errlen)
{
    FILE *f;
    char  line[LINE_LEN];
    char *tok[MAX_TOKENS];
    int   n, lineno, i, k, count = 0;

    sync_reset();
    f = fopen(filename, "r");
    if (!f) {
        snprintf(err, errlen, "impossible d'ouvrir le fichier '%s'", filename);
        return -1;
    }

    /* ---------- Passe 1 : déclarations des ressources ---------- */
    lineno = 0;
    while (fgets(line, sizeof line, f)) {
        char *c = strchr(line, '#');
        lineno++;
        if (c)
            *c = '\0';
        n = tokenize(line, tok, MAX_TOKENS);
        if (n == 0)
            continue;
        if (strcmp(tok[0], "MUTEX") == 0) {
            if (n != 2 || strlen(tok[1]) >= NAME_LEN)
                FAIL("ligne %d : syntaxe attendue 'MUTEX <nom>'", lineno);
            if (sync_add_mutex(tok[1]) < 0)
                FAIL("ligne %d : mutex '%s' en double ou trop de mutex (max %d)",
                     lineno, tok[1], MAX_MUTEX);
        } else if (strcmp(tok[0], "SEM") == 0) {
            int init;
            if (n != 3 || strlen(tok[1]) >= NAME_LEN || parse_int(tok[2], &init) < 0 || init < 0)
                FAIL("ligne %d : syntaxe attendue 'SEM <nom> <valeur >= 0>'", lineno);
            if (sync_add_sem(tok[1], init) < 0)
                FAIL("ligne %d : sémaphore '%s' en double ou trop de sémaphores (max %d)",
                     lineno, tok[1], MAX_SEM);
        }
    }

    /* ---------- Passe 2 : processus ---------- */
    rewind(f);
    lineno = 0;
    while (fgets(line, sizeof line, f)) {
        PCB  *p;
        char *bar, *c = strchr(line, '#');
        int   arrival, prio, nb_alloc = 0;

        lineno++;
        if (c)
            *c = '\0';
        bar = strchr(line, '|');
        if (bar)
            *bar = '\0';                 /* line = en-tête, bar + 1 = programme */

        n = tokenize(line, tok, MAX_TOKENS);
        if (n == 0) {
            if (bar)
                FAIL("ligne %d : nom, arrivée et priorité manquants avant '|'", lineno);
            continue;
        }
        if (strcmp(tok[0], "MUTEX") == 0 || strcmp(tok[0], "SEM") == 0)
            continue;

        /* en-tête : NOM ARRIVEE PRIORITE */
        if (!bar || n != 3 || parse_int(tok[1], &arrival) < 0 || parse_int(tok[2], &prio) < 0)
            FAIL("ligne %d : format attendu 'NOM ARRIVEE PRIORITE | programme'", lineno);
        if (count >= max_procs)
            FAIL("ligne %d : trop de processus (maximum %d)", lineno, max_procs);
        if (strlen(tok[0]) >= NAME_LEN)
            FAIL("ligne %d : nom de processus trop long", lineno);
        for (k = 0; k < count; k++)
            if (strcmp(procs[k].name, tok[0]) == 0)
                FAIL("ligne %d : processus '%s' déjà défini", lineno, tok[0]);
        if (arrival < 0)
            FAIL("ligne %d : date d'arrivée négative", lineno);
        if (prio < 0)
            FAIL("ligne %d : priorité négative", lineno);

        p = &procs[count];
        pcb_init(p, count + 1, tok[0], arrival, prio);

        /* programme : suite d'instructions */
        n = tokenize(bar + 1, tok, MAX_TOKENS);
        if (n == 0)
            FAIL("ligne %d : programme vide après '|'", lineno);
        if (n == MAX_TOKENS)
            FAIL("ligne %d : programme trop long (max %d instructions)", lineno, MAX_INSTR);
        for (i = 0; i < n; i++) {
            OpCode op;
            int arg = 0;
            if (p->prog_len >= MAX_INSTR)
                FAIL("ligne %d : programme trop long (max %d instructions)", lineno, MAX_INSTR);
            if (parse_op(tok[i], &op) < 0)
                FAIL("ligne %d : instruction inconnue '%s'", lineno, tok[i]);

            if (op != OP_YIELD) {                /* toutes sauf YIELD ont un argument */
                if (++i >= n)
                    FAIL("ligne %d : argument manquant après %s", lineno, op_name(op));
                switch (op) {
                case OP_CPU:
                case OP_IO:
                case OP_ALLOC:
                    if (parse_int(tok[i], &arg) < 0 || arg <= 0)
                        FAIL("ligne %d : %s attend un entier > 0 (lu '%s')",
                             lineno, op_name(op), tok[i]);
                    if (op == OP_ALLOC && ++nb_alloc > MAX_ALLOCS)
                        FAIL("ligne %d : trop d'ALLOC (max %d)", lineno, MAX_ALLOCS);
                    break;
                case OP_FREE:
                    if (parse_int(tok[i], &arg) < 0 || arg < 0 || arg >= nb_alloc)
                        FAIL("ligne %d : FREE %s ne correspond à aucun ALLOC précédent "
                             "(les blocs sont numérotés 0, 1, ...)", lineno, tok[i]);
                    break;
                case OP_LOCK:
                case OP_UNLOCK:
                    arg = sync_find_mutex(tok[i]);
                    if (arg < 0)
                        FAIL("ligne %d : mutex '%s' non déclaré", lineno, tok[i]);
                    break;
                case OP_WAIT:
                case OP_SIGNAL:
                    arg = sync_find_sem(tok[i]);
                    if (arg < 0)
                        FAIL("ligne %d : sémaphore '%s' non déclaré", lineno, tok[i]);
                    break;
                case OP_YIELD:
                    break;
                }
            }
            p->prog[p->prog_len].op = op;
            p->prog[p->prog_len].arg = arg;
            p->prog_len++;
        }

        for (k = 0; k < p->prog_len; k++)
            if (p->prog[k].op == OP_CPU)
                p->cpu_total += p->prog[k].arg;
        p->cpu_remaining = p->cpu_total;
        count++;
    }
    fclose(f);

    if (count == 0) {
        snprintf(err, errlen, "le fichier '%s' ne contient aucun processus", filename);
        return -1;
    }
    return count;
}
