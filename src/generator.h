/*
 * generator.h - Génération aléatoire d'un fichier scénario
 *
 * Les programmes générés sont toujours valides : chaque LOCK est suivi de
 * son UNLOCK, chaque WAIT de son SIGNAL, un seul mutex détenu à la fois
 * (donc pas d'interblocage accidentel), chaque ALLOC suivi de son FREE.
 *
 * Le générateur pseudo-aléatoire est interne (xorshift) : une même graine
 * donne le même fichier sous Windows et sous Linux.
 */
#ifndef MINIOS_GENERATOR_H
#define MINIOS_GENERATOR_H

int generate_scenario(const char *path, int nprocs, unsigned seed);

#endif
