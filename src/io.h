/*
 * io.h - File des processus bloqués en entrée/sortie
 *
 * Chaque processus en attente d'I/O y est rangé avec sa date de réveil.
 * La file est triée par date de réveil croissante : à chaque tick, le noyau
 * n'a qu'à regarder la tête pour savoir qui doit retourner en READY.
 * Les I/O de processus différents se déroulent en parallèle (périphériques
 * indépendants), le CPU restant disponible pour les autres processus.
 */
#ifndef MINIOS_IO_H
#define MINIOS_IO_H

void io_reset(void);
void io_start(int p, int wake_time);   /* ajoute p dans la file I/O       */
int  io_pop_ready(int now);            /* processus à réveiller ou -1     */
int  io_pending(void);                 /* nombre de processus en I/O      */

#endif
