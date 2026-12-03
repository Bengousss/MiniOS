# MiniOS

MiniOS est un petit système d'exploitation simulé, écrit en C11. Il tourne en
espace utilisateur et fait vivre des processus fictifs décrits dans un fichier
texte : il les ordonnance, gère leur mémoire, leurs entrées/sorties et leur
synchronisation, puis produit une trace détaillée et un graphique de l'exécution.

## Fonctionnalités

- **Processus** : chaque processus a son PCB, sa propre pile et son propre
  contexte d'exécution. Il passe par les états NEW, READY, RUNNING, BLOCKED et
  TERMINATED.
- **Changement de contexte** réel avec `ucontext` sous Linux et macOS, et avec
  les *fibers* sous Windows. Le reste du code est identique sur les deux systèmes.
- **Trois algorithmes d'ordonnancement**, au choix au lancement :
  - Round Robin (quantum réglable) ;
  - priorité préemptive ;
  - priorité avec vieillissement (un processus qui attend gagne en priorité).
- **Mémoire** : un tas statique de 8 Ko, géré par une liste de blocs libres
  (first-fit, découpage et fusion). Les doubles libérations sont détectées et les
  fuites récupérées à la fin de chaque processus.
- **Entrées/sorties bloquantes**, avec une file de réveil.
- **Synchronisation** : mutex et sémaphores, avec détection d'interblocage.
- **Traces** : chronologie des événements, temps par processus et statistiques
  (temps de réponse, de retour, utilisation du CPU, changements de contexte), dans
  la console et dans un fichier texte.
- **Graphique HTML** généré automatiquement : diagramme de Gantt et utilisation
  du CPU au cours du temps.

## Compiler

Avec gcc, depuis le dossier du projet :

```
gcc -std=c11 -Wall -O2 (Get-ChildItem src\*.c) -o minios.exe     # Windows (PowerShell)
make                                                             # Linux / macOS
```

Aucune bibliothèque externe n'est nécessaire.

## Utiliser

Sans argument, MiniOS ouvre un menu : choix de l'algorithme, du scénario, puis du
paramètre. Après chaque simulation, il propose de relancer le même scénario avec
un autre algorithme.

```
minios
```

On peut aussi tout passer en ligne de commande :

```
minios RR    scenarios/demo.txt 2          Round Robin, quantum 2
minios PRIO  scenarios/demo.txt            priorité préemptive
minios AGING scenarios/famine.txt 3        vieillissement : +1 niveau toutes les 3 unités d'attente
minios gen   scenarios/aleatoire.txt 10 42 génère 10 processus aléatoires (graine 42)
```

Lancez MiniOS depuis le dossier du projet pour qu'il trouve le dossier `scenarios`.

Chaque simulation crée deux fichiers :

- `<scenario>_<ALGO>_trace.txt` : la trace complète ;
- `<scenario>_<ALGO>_graphique.html` : le graphique, à ouvrir dans un navigateur.

## Écrire un scénario

```
MUTEX M0                 # déclare un mutex
SEM   S0 1               # déclare un sémaphore à 1 jeton
# NOM  ARRIVÉE PRIORITÉ | programme      (priorité 0 = la plus haute)
P1     0       2        | ALLOC 128 CPU 3 LOCK M0 CPU 2 UNLOCK M0 IO 4 CPU 1 FREE 0
P2     1       1        | CPU 2 YIELD WAIT S0 CPU 3 SIGNAL S0
```

| Instruction | Effet |
|---|---|
| `CPU n` | calcule pendant n unités de temps |
| `IO n` | lance une entrée/sortie : le processus est bloqué pendant n unités |
| `ALLOC n` | alloue n octets dans le tas |
| `FREE k` | libère le k-ième bloc alloué par le processus (0, 1, ...) |
| `LOCK M` / `UNLOCK M` | verrouille / déverrouille un mutex |
| `WAIT S` / `SIGNAL S` | prend / rend un jeton d'un sémaphore |
| `YIELD` | cède volontairement le CPU |

## Scénarios fournis

| Fichier | Contenu |
|---|---|
| `demo.txt` | tour d'horizon : I/O, mutex, sémaphore, mémoire, YIELD |
| `famine.txt` | un processus peu prioritaire face à des processus prioritaires : famine en priorité stricte, corrigée par le vieillissement |
| `validation.txt` | calcul pur, sans I/O ni synchronisation : résultats faciles à vérifier à la main |
| `charge.txt` | 20 processus, pour tester la robustesse |

## Organisation du code

| Fichier | Rôle |
|---|---|
| `main.c` | menu et ligne de commande |
| `kernel.h/.c` | boucle principale, code des processus, appels système |
| `scheduler.h/.c` | algorithmes d'ordonnancement |
| `context.h/.c` | création et changement de contexte (ucontext ou fibers) |
| `pcb.h/.c` | structure d'un processus |
| `queue.h/.c` | files d'attente |
| `memory.h/.c` | tas et allocateur |
| `sync.h/.c` | mutex et sémaphores |
| `io.h/.c` | file des entrées/sorties |
| `loader.h/.c` | lecture et vérification des scénarios |
| `trace.h/.c` | traces, statistiques et graphique HTML |
| `generator.h/.c` | génération de scénarios aléatoires |
| `config.h` | constantes (taille du tas, des piles, nombre de processus...) |