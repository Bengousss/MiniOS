/*
 * main.c - Point d'entrée de MiniOS
 *
 * Utilisation :
 *   minios                                   menu : choix de l'algorithme et du scénario
 *   minios <RR|PRIO|AGING> <scenario> [n]    n = quantum (RR) ou pas de vieillissement (AGING)
 *   minios gen <fichier> <nb_processus> [graine]   génère un scénario aléatoire
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "config.h"
#include "pcb.h"
#include "loader.h"
#include "kernel.h"
#include "trace.h"
#include "generator.h"

#ifdef _WIN32
#include <windows.h>
#endif

static PCB loaded[MAX_PROCS];

/* "scenarios/demo.txt" -> "demo" */
static void file_stem(const char *path, char *out, size_t len)
{
    const char *base = path, *c;
    char *dot;
    for (c = path; *c; c++)
        if (*c == '/' || *c == '\\')
            base = c + 1;
    snprintf(out, len, "%s", base);
    dot = strrchr(out, '.');
    if (dot && dot != out)
        *dot = '\0';
}

static int run_simulation(const char *file, PolicyId pid, int param)
{
    char err[256], stem[128], prefix[256];
    Policy pol;
    int n = load_scenario(file, loaded, MAX_PROCS, err, sizeof err);

    if (n < 0) {
        fprintf(stderr, "Erreur de chargement : %s\n", err);
        return -1;
    }
    pol.id = pid;
    pol.quantum = (pid == POL_RR && param > 0) ? param : DEFAULT_QUANTUM;
    pol.aging_step = (pid == POL_AGING && param > 0) ? param : DEFAULT_AGING;

    file_stem(file, stem, sizeof stem);
    snprintf(prefix, sizeof prefix, "%s_%s", stem, policy_name(pid));

    printf("\n=== MiniOS | %s | %d processus | %s ===\n\n", file, n, policy_description(pid));
    if (kernel_init(loaded, n, pol) < 0) {
        fprintf(stderr, "Impossible d'initialiser les contextes d'exécution\n");
        return -1;
    }
    if (trace_begin(stem, prefix) < 0)
        return -1;
    kernel_run();
    trace_end();
    kernel_cleanup();
    return sys.status == SIM_OK ? 0 : 2;
}

/* ------------------------------------------------------------------ */
/*  Menu de démarrage                                                   */
/* ------------------------------------------------------------------ */

/* Scénarios proposés dans le menu (chemins relatifs au dossier MiniOS) */
static const struct {
    const char *name;
    const char *file;
    const char *desc;
} SCENARIOS[] = {
    {"demo",   "scenarios/demo.txt",   "fonctionnement (I/O, mutex, sémaphore, mémoire, YIELD)"},
    {"famine", "scenarios/famine.txt", "comparaison des algorithmes (famine)"},
    {"validation", "scenarios/validation.txt", "calcul pur, résultats vérifiables à la main"},
    {"charge", "scenarios/charge.txt", "robustesse (20 processus)"}
};
#define NB_SCENARIOS ((int)(sizeof SCENARIOS / sizeof SCENARIOS[0]))
#define RANDOM_FILE  "scenarios/aleatoire.txt"

static void read_line(const char *prompt, char *buf, size_t len)
{
    size_t n;
    printf("%s", prompt);
    fflush(stdout);
    if (!fgets(buf, (int)len, stdin)) {
        buf[0] = '\0';
        return;
    }
    n = strlen(buf);
    while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r' || buf[n - 1] == ' '))
        buf[--n] = '\0';
}

/* Lit un entier > 0 ; renvoie 'def' si l'entrée est vide ou invalide */
static int read_int(const char *prompt, int def)
{
    char buf[64];
    int v;
    read_line(prompt, buf, sizeof buf);
    v = atoi(buf);
    return v > 0 ? v : def;
}

/* Demande un numéro entre min et max, jusqu'à obtenir une réponse valide.
   Renvoie -1 si l'entrée est fermée. */
static int ask_choice(int min, int max)
{
    char buf[64], *end;
    long v;
    for (;;) {
        read_line("Choix : ", buf, sizeof buf);
        if (buf[0] == '\0' && feof(stdin))
            return -1;
        v = strtol(buf, &end, 10);
        if (buf[0] != '\0' && *end == '\0' && v >= min && v <= max)
            return (int)v;
        printf("  Choix invalide : tapez un nombre entre %d et %d.\n", min, max);
    }
}

static int file_exists(const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f)
        return 0;
    fclose(f);
    return 1;
}

/* 1re question : l'algorithme. Renvoie 0, ou -1 pour quitter */
static int ask_policy(PolicyId *pid)
{
    int c;
    printf("\nAlgorithme d'ordonnancement :\n"
           "  1. Round Robin (équitable)\n"
           "  2. Priorité préemptive\n"
           "  3. Priorité + vieillissement\n"
           "  0. Quitter\n");
    c = ask_choice(0, 3);
    if (c <= 0)
        return -1;
    *pid = c == 1 ? POL_RR : c == 2 ? POL_PRIO : POL_AGING;
    return 0;
}

/* 2e question : le scénario. Renvoie 0, ou -1 pour revenir au choix de l'algorithme */
static int ask_scenario(char *file, size_t len)
{
    int i, c;
    for (;;) {
        printf("\nScénario :\n");
        for (i = 0; i < NB_SCENARIOS; i++)
            printf("  %d. %-11s %s\n", i + 1, SCENARIOS[i].name, SCENARIOS[i].desc);
        printf("  %d. %-12s générer un nouveau scénario\n", NB_SCENARIOS + 1, "aléatoire");
        printf("  %d. %-11s taper le chemin d'un fichier\n", NB_SCENARIOS + 2, "autre");
        printf("  0. retour au choix de l'algorithme\n");
        c = ask_choice(0, NB_SCENARIOS + 2);
        if (c <= 0)
            return -1;

        if (c <= NB_SCENARIOS) {
            snprintf(file, len, "%s", SCENARIOS[c - 1].file);
        } else if (c == NB_SCENARIOS + 1) {
            int n = read_int("Nombre de processus [8] : ", 8);
            int seed = read_int("Graine [42] : ", 42);
            if (generate_scenario(RANDOM_FILE, n, (unsigned)seed) != 0) {
                printf("  Échec de la génération (1 à %d processus).\n", MAX_PROCS);
                continue;
            }
            printf("  Scénario de %d processus écrit dans %s\n", n, RANDOM_FILE);
            snprintf(file, len, "%s", RANDOM_FILE);
        } else {
            read_line("Chemin du fichier : ", file, len);
            if (file[0] == '\0')
                continue;
        }
        if (file_exists(file))
            return 0;
        printf("  Fichier introuvable : %s\n", file);
    }
}

/* 3e question : le paramètre de l'algorithme (Entrée = valeur par défaut) */
static int ask_param(PolicyId pid)
{
    if (pid == POL_RR)
        return read_int("Quantum [2] : ", DEFAULT_QUANTUM);
    if (pid == POL_AGING)
        return read_int("Unités d'attente pour gagner 1 niveau de priorité [3] : ", DEFAULT_AGING);
    return 0;
}

static void interactive_menu(void)
{
    char file[256];
    PolicyId pid;

    printf("\n========== MiniOS ==========\n");
    if (!file_exists(SCENARIOS[0].file))
        printf("Attention : dossier scenarios introuvable. Lancez MiniOS depuis le dossier "
               "MiniOS,\nou utilisez l'option « autre » avec le chemin complet d'un fichier.\n");

    for (;;) {
        if (ask_policy(&pid) < 0)
            return;
        if (ask_scenario(file, sizeof file) < 0)
            continue;

        for (;;) {
            int c;
            run_simulation(file, pid, ask_param(pid));
            printf("\nEt maintenant ?\n"
                   "  1. Relancer ce scénario avec un autre algorithme\n"
                   "  2. Choisir un autre algorithme et un autre scénario\n"
                   "  0. Quitter\n");
            c = ask_choice(0, 2);
            if (c <= 0)
                return;
            if (c == 2)
                break;
            if (ask_policy(&pid) < 0)
                return;
        }
    }
}

static void usage(const char *prog)
{
    printf("Utilisation :\n"
           "  %s                                    menu (algorithme puis scénario)\n"
           "  %s RR    <scenario.txt> [quantum]\n"
           "  %s PRIO  <scenario.txt>\n"
           "  %s AGING <scenario.txt> [pas]\n"
           "  %s gen   <sortie.txt> <nb_processus> [graine]\n",
           prog, prog, prog, prog, prog);
}

int main(int argc, char **argv)
{
    PolicyId pid;

#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);   /* accents corrects dans la console Windows */
#endif

    if (argc == 1) {
        interactive_menu();
        return 0;
    }

    if (strcmp(argv[1], "gen") == 0) {
        unsigned seed = argc >= 5 ? (unsigned)strtoul(argv[4], NULL, 10) : 42;
        if (argc < 4 || atoi(argv[3]) <= 0) {
            usage(argv[0]);
            return 1;
        }
        if (generate_scenario(argv[2], atoi(argv[3]), seed) != 0) {
            fprintf(stderr, "Échec de la génération (1 à %d processus)\n", MAX_PROCS);
            return 1;
        }
        printf("Scénario de %d processus écrit dans %s (graine %u)\n", atoi(argv[3]), argv[2], seed);
        return 0;
    }

    if (argc < 3 || policy_parse(argv[1], &pid) < 0) {
        usage(argv[0]);
        return 1;
    }
    if (argc >= 4 && atoi(argv[3]) <= 0) {
        fprintf(stderr, "Paramètre invalide : %s (entier > 0 attendu)\n", argv[3]);
        return 1;
    }
    return run_simulation(argv[2], pid, argc >= 4 ? atoi(argv[3]) : 0) < 0 ? 1 : 0;
}
