# MiniOS : simulation d'un système d'exploitation en espace utilisateur

Projet OS ECE 2025, écrit en C11. MiniOS fait suite aux 4 TPs : il reprend le
simulateur d'ordonnancement du TP4 et lui ajoute les I/O bloquantes, un heap
simulé, des mutex et des sémaphores.

Chaque mini-processus est un vrai thread utilisateur : il a sa propre pile et
son propre contexte d'exécution, et l'ordonnanceur passe de l'un à l'autre par
commutation de contexte avec `ucontext` (`makecontext`, `swapcontext`) sous
Linux et macOS. Windows ne fournit pas `ucontext` : sous Windows, MiniOS utilise
automatiquement son équivalent, les *fibers* (`CreateFiber`, `SwitchToFiber`).
Le reste du code est identique et les résultats aussi.

## Compiler et lancer

Dans un terminal ouvert dans le dossier `MiniOS` :

```
gcc -std=c11 -Wall -O2 (Get-ChildItem src\*.c) -o minios.exe     # Windows (PowerShell) : fibers
make                                                             # Linux / WSL : ucontext
```

```
minios                                  menu : algorithme, puis scénario, puis paramètre
minios RR    scenarios/demo.txt 2       Round Robin, quantum 2
minios PRIO  scenarios/demo.txt         priorité préemptive
minios AGING scenarios/famine.txt 3     priorité + vieillissement (1 niveau / 3 unités d'attente)
minios gen   scenarios/aleatoire.txt 10 42   génère 10 processus aléatoires (graine 42)
```

Le menu propose les scénarios fournis (ou un scénario aléatoire, ou un autre fichier)
et, après chaque simulation, de relancer le même scénario avec un autre algorithme.
Lancez MiniOS depuis le dossier `MiniOS` pour qu'il trouve le dossier `scenarios`.

La console affiche la chronologie des événements, le tableau des durées et les
statistiques ; le même texte est enregistré dans `<scenario>_<POLITIQUE>_trace.txt`.
La page `<scenario>_<POLITIQUE>_graphique.html`, à ouvrir dans un navigateur,
reprend les statistiques et ajoute le graphique : périodes d'exécution et de
blocage (Gantt) et évolution de l'utilisation du CPU.

## Format d'un scénario

```
MUTEX M0                 # déclare un mutex
SEM   S0 1               # déclare un sémaphore à 1 jeton
# NOM  ARRIVEE PRIORITE | programme      (priorité 0 = la plus haute)
P1     0       2        | ALLOC 128 CPU 3 LOCK M0 CPU 2 UNLOCK M0 IO 4 CPU 1 FREE 0
P2     1       1        | CPU 2 YIELD WAIT S0 CPU 3 SIGNAL S0
```

| Instruction | Effet |
|---|---|
| `CPU n` | calcule pendant n unités de temps |
| `IO n` | lance une I/O : le processus est bloqué pendant n unités |
| `ALLOC n` / `FREE k` | alloue n octets dans le heap / libère le k-ième bloc alloué (0, 1, ...) |
| `LOCK M` / `UNLOCK M` | verrouille / déverrouille un mutex |
| `WAIT S` / `SIGNAL S` | prend / rend un jeton d'un sémaphore |
| `YIELD` | cède volontairement le CPU (retour en READY) |

## Scénarios fournis

| Fichier | Ce qu'il montre |
|---|---|
| `demo.txt` | le fonctionnement : I/O, mutex, sémaphore, mémoire (fuite récupérée), YIELD |
| `famine.txt` | les résultats des algorithmes : famine de P1 en PRIO, corrigée par AGING |
| `tp4.txt` | la validation : jeu d'essai du TP4 |
| `charge.txt` | la robustesse : 20 processus aléatoires, tous menés à terminaison |

## Organisation du code

| Fichier | Rôle |
|---|---|
| `pcb.h/.c` | PCB : PID, état, priorité, temps, programme, pile, contexte, ressources |
| `context.h/.c` | création et commutation des contextes : ucontext (Linux) ou fibers (Windows) |
| `queue.h/.c` | file FIFO (READY, attentes des mutex et sémaphores) |
| `loader.h/.c` | lecture et vérification du scénario |
| `scheduler.h/.c` | les 3 politiques d'ordonnancement |
| `kernel.h/.c` | boucle principale, code exécuté par chaque processus, appels système |
| `memory.h/.c` | heap statique, free list first-fit |
| `sync.h/.c` | mutex et sémaphores |
| `io.h/.c` | file des processus en I/O, triée par heure de réveil |
| `trace.h/.c` | chronologie et statistiques (console + fichier texte), graphique HTML |
| `generator.h/.c` | génération de scénarios aléatoires |
| `main.c` | menu et ligne de commande |
