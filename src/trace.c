/*
 * trace.c - Journal des événements, statistiques et graphique HTML
 *
 * Chronologie et statistiques : affichées dans la console ET écrites dans
 * le fichier de trace (texte).
 * Graphique : pendant la simulation, l'état de chaque processus est mémorisé
 * à chaque tick ; à la fin, ces états sont dessinés dans une page HTML
 * autonome (SVG, aucune bibliothèque) : statistiques, diagramme de Gantt,
 * utilisation du CPU et durées par processus.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "trace.h"

/* État d'un processus pendant un tick (pour le graphique) */
enum { TL_ABSENT = 0, TL_READY, TL_RUNNING, TL_BLK_IO, TL_BLK_SYNC };

static FILE          *trace_file = NULL;
static char           trace_path[600];
static char           html_path[600];
static char           scenario_name[128];
static unsigned char *tl = NULL;       /* tl[t * MAX_PROCS + p] = état du processus p au tick t */
static int           *tl_cpu = NULL;   /* processus RUNNING à chaque tick (-1 = CPU inactif)  */
static int            tl_ticks = 0, tl_cap = 0;
static int            last_t = -1;     /* dernier temps écrit dans la chronologie */

/* printf vers la console ET vers le fichier de trace */
static void out(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    if (trace_file) {
        va_start(ap, fmt);
        vfprintf(trace_file, fmt, ap);
        va_end(ap);
    }
}

int trace_begin(const char *scenario, const char *out_prefix)
{
    snprintf(scenario_name, sizeof scenario_name, "%s", scenario);
    snprintf(trace_path, sizeof trace_path, "%s_trace.txt", out_prefix);
    snprintf(html_path, sizeof html_path, "%s_graphique.html", out_prefix);
    free(tl);
    free(tl_cpu);
    tl = NULL;
    tl_cpu = NULL;
    tl_ticks = tl_cap = 0;

    trace_file = fopen(trace_path, "w");
    if (!trace_file) {
        fprintf(stderr, "Impossible de créer %s\n", trace_path);
        return -1;
    }
    last_t = -1;
    out("Chronologie des événements\n");
    out("  temps  proc.  événement\n");
    out("  -----  -----  ---------------------------------------------\n");
    return 0;
}

/* Écrit s puis complète avec des espaces jusqu'à 'width' caractères
   (compte les caractères UTF-8, pas les octets : accents et flèches) */
static void out_col(const char *s, int width)
{
    int n = 0;
    const char *c;
    for (c = s; *c; c++)
        if (((unsigned char)*c & 0xC0) != 0x80)
            n++;
    out("%s", s);
    if (n >= width && width > 7)        /* colonne trop courte : 2 espaces minimum */
        width = n + 2;
    for (; n < width; n++)
        out(" ");
}

/* Début de ligne : le temps n'est écrit que lorsqu'il change */
static void line_start(int t, const PCB *p)
{
    char ts[16] = "";
    if (t != last_t) {
        snprintf(ts, sizeof ts, "t=%d", t);
        last_t = t;
    }
    out("  ");
    out_col(ts, 7);
    out_col(p ? p->name : "OS", 7);
}

/* Une ligne : action (colonne fixe) + détail facultatif */
static void line_end(const char *action, const char *detail)
{
    if (detail && *detail) {
        out_col(action, 24);
        out("%s\n", detail);
    } else {
        out("%s\n", action);
    }
}

void trace_transition(int t, const PCB *p, ProcState from, ProcState to, const char *why)
{
    char st[40];
    snprintf(st, sizeof st, "%s → %s", state_name(from), state_name(to));
    line_start(t, p);
    line_end(st, why);
}

/* msg = "action|détail" (le détail est facultatif) */
void trace_info(int t, const PCB *p, const char *kind, const char *msg)
{
    char action[200];
    const char *bar = strchr(msg, '|');
    size_t n = bar ? (size_t)(bar - msg) : strlen(msg);
    if (n >= sizeof action)
        n = sizeof action - 1;
    snprintf(action, sizeof action, "%s%.*s", strcmp(kind, EV_ERR) == 0 ? "ERREUR " : "", (int)n, msg);
    line_start(t, p);
    line_end(action, bar ? bar + 1 : NULL);
}

void trace_tick(void)
{
    int i, t = sys.time;
    if (t >= tl_cap) {
        int ncap = tl_cap ? tl_cap * 2 : 256;
        unsigned char *a;
        int *b;
        while (ncap <= t)
            ncap *= 2;
        a = (unsigned char *)realloc(tl, (size_t)ncap * MAX_PROCS);
        if (!a)
            return;
        tl = a;
        b = (int *)realloc(tl_cpu, sizeof(int) * (size_t)ncap);
        if (!b)
            return;
        tl_cpu = b;
        tl_cap = ncap;
    }
    for (i = 0; i < sys.nprocs; i++) {
        const PCB *p = &sys.procs[i];
        unsigned char c = TL_ABSENT;                /* pas arrivé ou terminé */
        if (p->state == ST_RUNNING)
            c = TL_RUNNING;
        else if (p->state == ST_READY || (p->state == ST_NEW && p->arrival <= t))
            c = TL_READY;
        else if (p->state == ST_BLOCKED)
            c = p->block_reason == BLK_IO ? TL_BLK_IO : TL_BLK_SYNC;
        tl[(size_t)t * MAX_PROCS + (size_t)i] = c;
    }
    tl_cpu[t] = sys.running;
    tl_ticks = t + 1;
}

/* ------------------------------------------------------------------ */

static void print_table(void)
{
    int i, finished = 0, started = 0;
    double resp = 0, turn = 0;

    out("\n=====================================================================================\n");
    out(" RÉSULTATS  -  %s", policy_description(sys.policy.id));
    if (sys.policy.id == POL_RR)
        out("  (quantum = %d)", sys.policy.quantum);
    if (sys.policy.id == POL_AGING)
        out("  (+1 niveau de priorité toutes les %d unités d'attente)", sys.policy.aging_step);
    out("\n=====================================================================================\n");
    out("Processus  Arrivée  Prio  Début    Fin  Calcul  Attente  Blocage  Restant  Retour  Réponse\n");

    for (i = 0; i < sys.nprocs; i++) {
        const PCB *p = &sys.procs[i];
        char deb[16] = "-", fin[16] = "-", ret[16] = "-", rep[16] = "-";
        if (p->first_start >= 0) {
            snprintf(deb, sizeof deb, "%d", p->first_start);
            snprintf(rep, sizeof rep, "%d", p->first_start - p->arrival);
            resp += p->first_start - p->arrival;
            started++;
        }
        if (p->finish >= 0) {
            snprintf(fin, sizeof fin, "%d", p->finish);
            snprintf(ret, sizeof ret, "%d", p->finish - p->arrival);
            turn += p->finish - p->arrival;
            finished++;
        }
        out("%-9s %8d %5d %6s %6s %7d %8d %8d %8d %7s %8s\n", p->name, p->arrival, p->priority,
            deb, fin, p->cpu_total - p->cpu_remaining, p->time_ready, p->time_blocked,
            p->cpu_remaining, ret, rep);
    }

    out("-------------------------------------------------------------------------------------\n");
    out("Processus terminés         : %d / %d\n", finished, sys.nprocs);
    out("Temps de réponse moyen     : %.2f\n", started ? resp / started : 0.0);
    out("Temps de retour moyen      : %.2f\n", finished ? turn / finished : 0.0);
    out("Taux d'utilisation du CPU  : %.1f %% (%d / %d unités)\n",
        sys.time ? 100.0 * sys.busy_ticks / sys.time : 0.0, sys.busy_ticks, sys.time);
    out("Changements de contexte    : %d\n", sys.context_switches);
    if (sys.status == SIM_DEADLOCK)
        out("*** Simulation arrêtée : des processus restent bloqués définitivement ***\n");
    if (sys.status == SIM_TIMEOUT)
        out("*** Simulation arrêtée : durée maximale atteinte ***\n");
}

/* ------------------------------------------------------------------ */
/*  Graphique HTML                                                      */
/* ------------------------------------------------------------------ */

#define X0      112     /* marge gauche (noms des processus)       */
#define ROW_H   30      /* hauteur d'une ligne du Gantt            */
#define BAR_H   16      /* hauteur d'une barre                     */
#define CPU_GAP 14      /* espace entre la ligne CPU et les autres */

static double cell_width(void)
{
    double cw = tl_ticks > 0 ? 900.0 / tl_ticks : 10.0;   /* tient dans la page */
    if (cw > 150) cw = 150;
    if (cw < 2) cw = 2;
    return cw;
}

/* Pas de graduation "rond" pour que les étiquettes ne se chevauchent pas */
static int tick_step(double cw)
{
    static const int steps[] = {1, 2, 5, 10, 20, 25, 50, 100, 200, 250, 500, 1000,
                                2000, 5000, 10000, 20000, 50000};
    size_t i;
    for (i = 0; i < sizeof steps / sizeof steps[0]; i++)
        if (steps[i] * cw >= 42)
            return steps[i];
    return 100000;
}

static void html_text(FILE *f, const char *s)
{
    for (; *s; s++) {
        if (*s == '<')      fputs("&lt;", f);
        else if (*s == '>') fputs("&gt;", f);
        else if (*s == '&') fputs("&amp;", f);
        else                fputc(*s, f);
    }
}

static const char *state_class(int code)
{
    switch (code) {
    case TL_RUNNING:  return "run";
    case TL_READY:    return "ready";
    case TL_BLK_IO:   return "io";
    case TL_BLK_SYNC: return "sync";
    }
    return NULL;
}

static const char *state_label(int code)
{
    switch (code) {
    case TL_RUNNING:  return "en exécution";
    case TL_READY:    return "en attente (READY)";
    case TL_BLK_IO:   return "bloqué en I/O";
    case TL_BLK_SYNC: return "bloqué sur un mutex / sémaphore";
    }
    return "";
}

/* Graduations verticales + numéros de temps sous l'axe */
static void html_axis(FILE *f, double cw, int y_top, int y_bot)
{
    int t, step = tick_step(cw);
    for (t = 0; t <= tl_ticks; t += step) {
        double x = X0 + t * cw;
        fprintf(f, "<line class=\"grid\" x1=\"%.1f\" y1=\"%d\" x2=\"%.1f\" y2=\"%d\"/>"
                   "<text class=\"tick\" x=\"%.1f\" y=\"%d\" text-anchor=\"middle\">%d</text>\n",
                x, y_top, x, y_bot, x, y_bot + 18, t);
    }
}

/* Une barre arrondie avec une infobulle ; 2 px d'écart entre deux barres voisines */
static void html_bar(FILE *f, const char *cls, double x, int y, int h, double w,
                     const char *who, const char *what, int t0, int t1)
{
    fprintf(f, "<rect class=\"%s\" x=\"%.1f\" y=\"%d\" width=\"%.1f\" height=\"%d\" rx=\"4\"><title>",
            cls, x + 1, y, w > 3 ? w - 2 : 1, h);
    html_text(f, who);
    fprintf(f, " : %s de t=%d à t=%d (%d u)</title></rect>", what, t0, t1, t1 - t0);
}

/* Diagramme de Gantt : ligne CPU + une ligne par processus */
static void html_gantt(FILE *f)
{
    double cw = cell_width(), width = cw * tl_ticks;
    int i, t;
    int y_proc = 4 + ROW_H + CPU_GAP;               /* haut de la 1re ligne processus */
    int y_end  = y_proc + sys.nprocs * ROW_H;

    fprintf(f, "<svg class=\"chart\" width=\"%d\" height=\"%d\" role=\"img\" "
               "aria-label=\"Diagramme de Gantt\">\n", X0 + (int)width + 24, y_end + 28);

    /* bandes alternées pour suivre une ligne à l'oeil */
    for (i = 0; i < sys.nprocs; i += 2)
        fprintf(f, "<rect class=\"band\" x=\"0\" y=\"%d\" width=\"%.1f\" height=\"%d\" rx=\"6\"/>",
                y_proc + i * ROW_H, X0 + width + 8, ROW_H);
    fputc('\n', f);
    html_axis(f, cw, 4, y_end);

    /* ligne CPU : quel processus occupe le processeur */
    fprintf(f, "<text class=\"name\" x=\"14\" y=\"%d\">CPU</text>\n", 4 + ROW_H / 2 + 4);
    for (t = 0; t < tl_ticks;) {
        int who = tl_cpu[t], t0 = t;
        double x = X0 + t0 * cw, w;
        while (t < tl_ticks && tl_cpu[t] == who)
            t++;
        w = (t - t0) * cw;
        html_bar(f, who >= 0 ? "cpu" : "idle", x, 4 + 3, ROW_H - 6, w,
                 who >= 0 ? sys.procs[who].name : "CPU", who >= 0 ? "a le CPU" : "inactif", t0, t);
        if (who >= 0 && w > 7.5 * strlen(sys.procs[who].name) + 8) {
            fprintf(f, "<text class=\"in\" x=\"%.1f\" y=\"%d\" text-anchor=\"middle\">",
                    x + w / 2, 4 + ROW_H / 2 + 4);
            html_text(f, sys.procs[who].name);
            fputs("</text>", f);
        }
        fputc('\n', f);
    }

    /* une ligne par processus : nom, priorité, puis ses périodes */
    for (i = 0; i < sys.nprocs; i++) {
        int y = y_proc + i * ROW_H, yb = y + (ROW_H - BAR_H) / 2;
        fprintf(f, "<text class=\"name\" x=\"14\" y=\"%d\">", y + ROW_H / 2 + 4);
        html_text(f, sys.procs[i].name);
        fprintf(f, "</text><text class=\"prio\" x=\"%d\" y=\"%d\" text-anchor=\"end\">prio %d</text>",
                X0 - 12, y + ROW_H / 2 + 4, sys.procs[i].priority);
        for (t = 0; t < tl_ticks;) {
            int code = tl[(size_t)t * MAX_PROCS + (size_t)i], t0 = t;
            while (t < tl_ticks && tl[(size_t)t * MAX_PROCS + (size_t)i] == code)
                t++;
            if (state_class(code))
                html_bar(f, state_class(code), X0 + t0 * cw, yb, BAR_H, (t - t0) * cw,
                         sys.procs[i].name, state_label(code), t0, t);
        }
        if (sys.procs[i].finish >= 0) {     /* trait vertical = fin du processus */
            fprintf(f, "<line class=\"end\" x1=\"%.1f\" y1=\"%d\" x2=\"%.1f\" y2=\"%d\"><title>",
                    X0 + cw * sys.procs[i].finish, yb - 4, X0 + cw * sys.procs[i].finish, yb + BAR_H + 4);
            html_text(f, sys.procs[i].name);
            fprintf(f, " : terminé à t=%d</title></line>", sys.procs[i].finish);
        }
        fputc('\n', f);
    }
    fputs("</svg>\n", f);
}

/* Évolution de l'utilisation du CPU : sur une fenêtre glissante et cumulée */
static void html_cpu_chart(FILE *f, int window)
{
    const int top = 12, h = 160;
    double cw = cell_width(), width = cw * tl_ticks;
    int t, k, busy = 0;

    fprintf(f, "<svg class=\"chart\" width=\"%d\" height=\"%d\" role=\"img\" "
               "aria-label=\"Utilisation du CPU\">\n", X0 + (int)width + 24, top + h + 34);
    for (k = 0; k <= 4; k++) {
        double y = top + h - h * k / 4.0;
        fprintf(f, "<line class=\"%s\" x1=\"%d\" y1=\"%.1f\" x2=\"%.1f\" y2=\"%.1f\"/>"
                   "<text class=\"tick\" x=\"%d\" y=\"%.1f\" text-anchor=\"end\">%d %%</text>\n",
                k ? "grid" : "base", X0, y, X0 + width, y, X0 - 12, y + 4, 25 * k);
    }
    html_axis(f, cw, top + h, top + h);

    /* courbe 1 : occupation sur les 'window' derniers ticks (+ aire sous la courbe) */
    fprintf(f, "<polygon class=\"area\" points=\"%.1f,%d ", X0 + 0.5 * cw, top + h);
    for (t = 0; t < tl_ticks; t++) {
        int b = 0, n = 0;
        for (k = t - window + 1; k <= t; k++)
            if (k >= 0) {
                n++;
                b += tl_cpu[k] >= 0;
            }
        fprintf(f, "%.1f,%.1f ", X0 + (t + 0.5) * cw, top + h - (double)h * b / n);
    }
    fprintf(f, "%.1f,%d\"/>\n", X0 + (tl_ticks - 0.5) * cw, top + h);

    fputs("<polyline class=\"l1\" points=\"", f);
    for (t = 0; t < tl_ticks; t++) {
        int b = 0, n = 0;
        for (k = t - window + 1; k <= t; k++)
            if (k >= 0) {
                n++;
                b += tl_cpu[k] >= 0;
            }
        fprintf(f, "%.1f,%.1f ", X0 + (t + 0.5) * cw, top + h - (double)h * b / n);
    }
    fputs("\"/>\n", f);

    /* courbe 2 : utilisation cumulée depuis t = 0 */
    fputs("<polyline class=\"l2\" points=\"", f);
    for (t = 0; t < tl_ticks; t++) {
        busy += tl_cpu[t] >= 0;
        fprintf(f, "%.1f,%.1f ", X0 + (t + 0.5) * cw, top + h - (double)h * busy / (t + 1));
    }
    fputs("\"/>\n</svg>\n", f);
}

/* Indicateurs globaux (mêmes calculs que le tableau de la console) */
static void html_metric(FILE *f, const char *value, const char *unit, const char *label)
{
    fprintf(f, "<div class=\"metric\"><span class=\"value\">%s<small>%s</small></span>"
               "<span class=\"label\">%s</span>", value, unit, label);
}

static void html_summary(FILE *f)
{
    int i, finished = 0, started = 0;
    double resp = 0, turn = 0, usage = sys.time ? 100.0 * sys.busy_ticks / sys.time : 0.0;
    char buf[64];

    for (i = 0; i < sys.nprocs; i++) {
        const PCB *p = &sys.procs[i];
        if (p->first_start >= 0) {
            resp += p->first_start - p->arrival;
            started++;
        }
        if (p->finish >= 0) {
            turn += p->finish - p->arrival;
            finished++;
        }
    }
    fputs("<section class=\"metrics\" aria-label=\"Indicateurs\">\n", f);
    snprintf(buf, sizeof buf, "%.1f", usage);
    html_metric(f, buf, " %", "Utilisation du CPU");
    fprintf(f, "<span class=\"meter\"><i style=\"width:%.1f%%\"></i></span></div>\n", usage);
    if (started) snprintf(buf, sizeof buf, "%.2f", resp / started);
    else         snprintf(buf, sizeof buf, "–");
    html_metric(f, buf, started ? " u" : "", "Temps de réponse moyen");
    fputs("</div>\n", f);
    if (finished) snprintf(buf, sizeof buf, "%.2f", turn / finished);
    else          snprintf(buf, sizeof buf, "–");
    html_metric(f, buf, finished ? " u" : "", "Temps de retour moyen");
    fputs("</div>\n", f);
    snprintf(buf, sizeof buf, "%d", sys.context_switches);
    html_metric(f, buf, "", "Changements de contexte");
    fputs("</div>\n", f);
    snprintf(buf, sizeof buf, "%d", finished);
    {
        char unit[32];
        snprintf(unit, sizeof unit, " / %d", sys.nprocs);
        html_metric(f, buf, unit, "Processus terminés");
    }
    fputs("</div>\n</section>\n", f);
}

/* Durées par processus */
static void html_cell(FILE *f, int ok, int v)
{
    if (ok) fprintf(f, "<td>%d</td>", v);
    else    fputs("<td class=\"none\">–</td>", f);
}

static void html_table(FILE *f)
{
    int i;
    fputs("<div class=\"scroll\"><table>\n<thead><tr><th>Processus</th><th>Arrivée</th>"
          "<th>Priorité</th><th>Début</th><th>Fin</th><th>Calcul</th><th>Attente</th>"
          "<th>Blocage</th><th>Retour</th><th>Réponse</th></tr></thead>\n<tbody>\n", f);
    for (i = 0; i < sys.nprocs; i++) {
        const PCB *p = &sys.procs[i];
        fputs("<tr><td>", f);
        html_text(f, p->name);
        fprintf(f, "</td><td>%d</td><td>%d</td>", p->arrival, p->priority);
        html_cell(f, p->first_start >= 0, p->first_start);
        html_cell(f, p->finish >= 0, p->finish);
        fprintf(f, "<td>%d</td><td>%d</td><td>%d</td>", p->cpu_total - p->cpu_remaining,
                p->time_ready, p->time_blocked);
        html_cell(f, p->finish >= 0, p->finish - p->arrival);
        html_cell(f, p->first_start >= 0, p->first_start - p->arrival);
        fputs("</tr>\n", f);
    }
    fputs("</tbody></table></div>\n", f);
}

/* Feuille de style : deux thèmes (clair / sombre) suivant le réglage du système */
static const char *HTML_STYLE =
    "<style>\n"
    ":root{color-scheme:light dark;"
    "--page:#eef1f5;--sheet:#ffffff;--ink:#1b2230;--muted:#687284;--line:#e3e7ed;--band:#f5f7fa;"
    "--run:#3557d0;--ready:#daaa45;--io:#3fab9a;--sync:#c74b6b;--idle:#dde1e7;--on-run:#ffffff;"
    "--display:Bahnschrift,'DIN Alternate','Segoe UI Variable Display','Segoe UI',system-ui,sans-serif;"
    "--text:'Segoe UI Variable Text','Segoe UI',system-ui,-apple-system,Roboto,sans-serif}\n"
    "@media (prefers-color-scheme:dark){:root{"
    "--page:#12161c;--sheet:#1b2029;--ink:#e6e9ee;--muted:#8b93a3;--line:#2a303b;--band:#20262f;"
    "--run:#5f7fea;--ready:#bd923c;--io:#37ac9a;--sync:#c24e6a;--idle:#2e3542;--on-run:#ffffff}}\n"
    "*{box-sizing:border-box}\n"
    "body{margin:0;background:var(--page);color:var(--ink);font:15px/1.55 var(--text);"
    "font-variant-numeric:tabular-nums;-webkit-font-smoothing:antialiased}\n"
    "main{max-width:1180px;margin:0 auto;padding:56px 40px 64px}\n"
    "header{display:grid;grid-template-columns:1fr auto;gap:8px 48px;align-items:end;margin-bottom:40px}\n"
    ".brand{grid-column:1/-1;display:flex;align-items:center;gap:10px;font:500 15px var(--display)}\n"
    ".brand span{color:var(--muted);font:400 14px var(--text);margin-left:6px;padding-left:12px;border-left:1px solid var(--line)}\n"
    ".brand b{display:inline-grid;place-items:center;width:26px;height:26px;border-radius:7px;"
    "background:var(--ink);color:var(--page);font:600 13px var(--display)}\n"
    "h1{font:600 clamp(40px,6vw,64px)/1 var(--display);letter-spacing:-.02em;margin:18px 0 0}\n"
    "h1 span{display:block;font-weight:300;color:var(--muted);font-size:.5em;letter-spacing:0;margin-top:12px}\n"
    "dl.meta{display:grid;grid-template-columns:auto auto;gap:4px 20px;margin:0;font-size:14px}\n"
    "dl.meta dt{color:var(--muted)}dl.meta dd{margin:0;text-align:right}\n"
    ".metrics{display:flex;flex-wrap:wrap;background:var(--sheet);border-radius:18px;"
    "padding:8px 0;margin-bottom:20px}\n"
    ".metric{flex:1 1 170px;padding:18px 28px;display:flex;flex-direction:column;gap:6px}\n"
    ".metric+.metric{border-left:1px solid var(--line)}\n"
    ".metric .value{font:500 34px/1 var(--display);letter-spacing:-.01em}\n"
    ".metric small{font-size:15px;font-weight:400;color:var(--muted)}\n"
    ".metric .label{color:var(--muted);font-size:13px}\n"
    ".meter{display:block;height:4px;border-radius:2px;background:var(--line);overflow:hidden;margin-top:4px}\n"
    ".meter i{display:block;height:100%;background:var(--run);border-radius:2px}\n"
    ".alert{background:var(--sheet);border-left:4px solid var(--sync);border-radius:10px;"
    "padding:14px 20px;margin:0 0 20px}\n"
    ".sheet{background:var(--sheet);border-radius:18px;padding:26px 28px 22px;margin-bottom:20px}\n"
    ".sheet-head{display:flex;flex-wrap:wrap;justify-content:space-between;align-items:baseline;"
    "gap:10px 32px;margin-bottom:18px}\n"
    "h2{font:500 20px/1.2 var(--display);margin:0}\n"
    ".note{color:var(--muted);font-size:13px;margin:4px 0 0}\n"
    ".legend{display:flex;flex-wrap:wrap;gap:6px 18px;font-size:13px;color:var(--muted);margin:0;padding:0;list-style:none}\n"
    ".legend li{display:inline-flex;align-items:center;gap:7px}\n"
    ".legend i{width:12px;height:12px;border-radius:4px;display:inline-block}\n"
    ".legend i.line{width:18px;height:3px;border-radius:2px}\n"
    ".legend i.dash{width:18px;height:0;border-top:2px dashed var(--ink);border-radius:0}\n"
    ".legend i.end{width:2px;height:14px;border-radius:1px;background:var(--ink)}\n"
    ".scroll{overflow-x:auto}\n"
    ".chart{display:block;font-family:var(--text)}\n"
    ".chart text{fill:var(--ink);font-size:12px}\n"
    ".chart .name{font:600 13px var(--display)}\n"
    ".chart .prio,.chart .tick{fill:var(--muted);font-size:11px}\n"
    ".chart .in{fill:var(--on-run);font:600 11px var(--display);pointer-events:none}\n"
    ".chart .band{fill:var(--band)}\n"
    ".chart .grid{stroke:var(--line);stroke-width:1}\n"
    ".chart .base{stroke:var(--muted);stroke-width:1;opacity:.5}\n"
    ".chart .end{stroke:var(--ink);stroke-width:2;stroke-linecap:round}\n"
    ".run,.cpu{fill:var(--run)}.ready{fill:var(--ready)}.io{fill:var(--io)}"
    ".sync{fill:var(--sync)}.idle{fill:var(--idle)}\n"
    ".chart rect[class]:not(.band):hover{opacity:.72}\n"
    ".chart .area{fill:var(--run);opacity:.12}\n"
    ".chart .l1{fill:none;stroke:var(--run);stroke-width:2;stroke-linejoin:round}\n"
    ".chart .l2{fill:none;stroke:var(--ink);stroke-width:1.5;stroke-dasharray:5 4;opacity:.75}\n"
    "table{border-collapse:collapse;width:100%;font-size:14px}\n"
    "th,td{padding:10px 14px;text-align:right;white-space:nowrap}\n"
    "th{color:var(--muted);font-weight:400;font-size:13px;border-bottom:1px solid var(--line)}\n"
    "td{border-bottom:1px solid var(--line)}tbody tr:last-child td{border-bottom:0}\n"
    "td:first-child,th:first-child{text-align:left}\n"
    "td:first-child{font:600 14px var(--display)}\n"
    "td.none{color:var(--muted)}\n"
    "tbody tr:hover td{background:var(--band)}\n"
    "footer{color:var(--muted);font-size:13px;margin-top:28px}\n"
    "@media (max-width:720px){main{padding:32px 16px}header{grid-template-columns:1fr}"
    "dl.meta dd{text-align:left}.metric+.metric{border-left:0}.sheet{padding:20px 16px}}\n"
    "</style>\n";

static void write_html(void)
{
    FILE *f = fopen(html_path, "w");
    int window = tl_ticks >= 40 ? 10 : 5;
    const char *base = strrchr(trace_path, '/');
    const char *base2 = strrchr(trace_path, '\\');

    if (!f) {
        fprintf(stderr, "Impossible de créer %s\n", html_path);
        return;
    }
    if (base2 > base) base = base2;
    base = base ? base + 1 : trace_path;

    fputs("<!DOCTYPE html>\n<html lang=\"fr\"><head><meta charset=\"utf-8\">\n"
          "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">\n<title>", f);
    html_text(f, scenario_name);
    fprintf(f, " · %s · MiniOS</title>\n", policy_name(sys.policy.id));
    fputs(HTML_STYLE, f);
    fputs("</head><body><main>\n", f);

    /* en-tête : scénario + algorithme, paramètres à droite */
    fputs("<header>\n<div class=\"brand\"><b>OS</b>MiniOS<span>Graphique d'exécution</span></div>\n<h1>", f);
    html_text(f, scenario_name);
    fprintf(f, "<span>%s</span></h1>\n<dl class=\"meta\">", policy_description(sys.policy.id));
    fprintf(f, "<dt>Algorithme</dt><dd>%s</dd>", policy_name(sys.policy.id));
    if (sys.policy.id == POL_RR)
        fprintf(f, "<dt>Quantum</dt><dd>%d u</dd>", sys.policy.quantum);
    if (sys.policy.id == POL_AGING)
        fprintf(f, "<dt>Vieillissement</dt><dd>+1 niveau / %d u d'attente</dd>", sys.policy.aging_step);
    fprintf(f, "<dt>Processus</dt><dd>%d</dd><dt>Durée totale</dt><dd>%d u</dd></dl>\n</header>\n",
            sys.nprocs, sys.time);

    html_summary(f);
    if (sys.status == SIM_DEADLOCK)
        fputs("<p class=\"alert\"><b>Simulation arrêtée.</b> Des processus restent bloqués "
              "définitivement (interblocage) : leurs lignes s'arrêtent en rose.</p>\n", f);
    if (sys.status == SIM_TIMEOUT)
        fputs("<p class=\"alert\"><b>Simulation arrêtée.</b> La durée maximale a été atteinte.</p>\n", f);

    /* Gantt */
    fputs("<section class=\"sheet\">\n<div class=\"sheet-head\"><div><h2>Périodes d'exécution et de blocage</h2>"
          "<p class=\"note\">Une ligne par processus ; la ligne CPU indique qui a le processeur. "
          "Survolez une barre pour voir ses dates.</p></div>\n<ul class=\"legend\">"
          "<li><i style=\"background:var(--run)\"></i>Exécution</li>"
          "<li><i style=\"background:var(--ready)\"></i>Attente (READY)</li>"
          "<li><i style=\"background:var(--io)\"></i>Bloqué en I/O</li>"
          "<li><i style=\"background:var(--sync)\"></i>Bloqué sur mutex / sémaphore</li>"
          "<li><i style=\"background:var(--idle)\"></i>CPU inactif</li>"
          "<li><i class=\"end\"></i>Fin du processus</li></ul></div>\n<div class=\"scroll\">", f);
    html_gantt(f);
    fputs("</div>\n</section>\n", f);

    /* utilisation du CPU */
    fprintf(f, "<section class=\"sheet\">\n<div class=\"sheet-head\"><div><h2>Utilisation du CPU</h2>"
               "<p class=\"note\">Part du temps où le processeur exécute un processus.</p></div>\n"
               "<ul class=\"legend\"><li><i class=\"line\" style=\"background:var(--run)\"></i>"
               "Sur les %d dernières unités</li><li><i class=\"dash\"></i>Cumulée depuis t = 0</li>"
               "</ul></div>\n<div class=\"scroll\">", window);
    html_cpu_chart(f, window);
    fputs("</div>\n</section>\n", f);

    /* tableau */
    fputs("<section class=\"sheet\">\n<div class=\"sheet-head\"><div><h2>Durées par processus</h2>"
          "<p class=\"note\">En unités de temps. Retour = fin − arrivée ; réponse = début − arrivée.</p>"
          "</div></div>\n", f);
    html_table(f);
    fputs("</section>\n<footer>Chronologie détaillée dans ", f);
    html_text(f, base);
    fputs("</footer>\n</main></body></html>\n", f);
    fclose(f);
}


void trace_end(void)
{
    print_table();
    write_html();
    if (trace_file) {
        fclose(trace_file);
        trace_file = NULL;
    }
    printf("\nFichiers générés :\n  %s   (trace complète)\n"
           "  %s   (graphique, à ouvrir dans un navigateur)\n", trace_path, html_path);
}
