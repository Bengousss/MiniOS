/*
 * memory.c - Allocateur du heap simulé (free list first-fit + fusion)
 *
 * Organisation d'un bloc dans le heap :
 *
 *     +-----------------------+--------------------------+
 *     | en-tête (16 octets)   | données (size octets)    |
 *     +-----------------------+--------------------------+
 *     ^ offset du bloc        ^ adresse renvoyée au processus
 *
 * Les blocs libres sont chaînés entre eux (champ next_free) dans l'ordre
 * croissant des adresses, ce qui permet de fusionner facilement deux
 * blocs libres adjacents lors d'une libération.
 */
#include <stdio.h>
#include <string.h>
#include "config.h"
#include "memory.h"

#define ALIGN       8
#define MAGIC_USED  0x55534544u   /* "USED" */
#define MAGIC_FREE  0x46524545u   /* "FREE" */

typedef struct {
    int      size;       /* taille des données (sans l'en-tête)         */
    int      owner;      /* pid propriétaire, -1 si libre               */
    int      next_free;  /* offset du bloc libre suivant, -1 = fin      */
    unsigned magic;      /* MAGIC_USED ou MAGIC_FREE                    */
} BlockHeader;

#define HDR ((int)sizeof(BlockHeader))

static unsigned char heap[HEAP_SIZE];   /* le heap, alloué statiquement */
static int free_head = -1;              /* premier bloc libre           */

/* Lecture / écriture d'un en-tête (memcpy : pas de souci d'alignement) */
static BlockHeader rd(int off)
{
    BlockHeader h;
    memcpy(&h, heap + off, sizeof h);
    return h;
}

static void wr(int off, const BlockHeader *h)
{
    memcpy(heap + off, h, sizeof *h);
}

static int round_up(int n)
{
    return (n + ALIGN - 1) / ALIGN * ALIGN;
}

void mem_init(void)
{
    BlockHeader h;
    memset(heap, 0, sizeof heap);
    /* au départ : un seul grand bloc libre */
    h.size = HEAP_SIZE - HDR;
    h.owner = -1;
    h.next_free = -1;
    h.magic = MAGIC_FREE;
    wr(0, &h);
    free_head = 0;
}

int mem_alloc(int size, int owner)
{
    int need, prev = -1, cur = free_head;

    if (size <= 0)
        return -1;
    need = round_up(size);

    /* first-fit : premier bloc libre assez grand */
    while (cur != -1) {
        BlockHeader h = rd(cur);
        if (h.size >= need) {
            int next = h.next_free;

            /* découpage si le reste peut former un bloc utile */
            if (h.size - need >= HDR + ALIGN) {
                BlockHeader rest;
                int rest_off = cur + HDR + need;
                rest.size = h.size - need - HDR;
                rest.owner = -1;
                rest.next_free = h.next_free;
                rest.magic = MAGIC_FREE;
                wr(rest_off, &rest);
                next = rest_off;
                h.size = need;
            }
            /* retire le bloc de la free list */
            if (prev == -1) {
                free_head = next;
            } else {
                BlockHeader p = rd(prev);
                p.next_free = next;
                wr(prev, &p);
            }
            h.owner = owner;
            h.next_free = -1;
            h.magic = MAGIC_USED;
            wr(cur, &h);
            memset(heap + cur + HDR, 0, (size_t)h.size);
            return cur + HDR;
        }
        prev = cur;
        cur = h.next_free;
    }
    return -1;   /* plus de bloc assez grand (mémoire pleine ou fragmentée) */
}

int mem_free(int addr, int owner)
{
    int off = addr - HDR;
    int prev = -1, cur = free_head;
    BlockHeader h;

    if (off < 0 || off + HDR > HEAP_SIZE || off % ALIGN != 0)
        return MEM_ERR_INVALID;
    h = rd(off);
    if (h.magic == MAGIC_FREE)
        return MEM_ERR_DOUBLE;
    if (h.magic != MAGIC_USED)
        return MEM_ERR_INVALID;
    if (h.owner != owner)
        return MEM_ERR_OWNER;

    /* recherche de la position (tri par adresse) dans la free list */
    while (cur != -1 && cur < off) {
        prev = cur;
        cur = rd(cur).next_free;
    }
    h.owner = -1;
    h.magic = MAGIC_FREE;
    h.next_free = cur;

    /* fusion avec le bloc libre suivant s'il est adjacent */
    if (cur != -1 && off + HDR + h.size == cur) {
        BlockHeader n = rd(cur);
        h.size += HDR + n.size;
        h.next_free = n.next_free;
        n.magic = 0;            /* l'ancien en-tête disparaît */
        wr(cur, &n);
    }
    wr(off, &h);

    /* fusion avec le bloc libre précédent s'il est adjacent */
    if (prev == -1) {
        free_head = off;
    } else {
        BlockHeader p = rd(prev);
        if (prev + HDR + p.size == off) {
            p.size += HDR + h.size;
            p.next_free = h.next_free;
            h.magic = 0;
            wr(off, &h);
        } else {
            p.next_free = off;
        }
        wr(prev, &p);
    }
    return MEM_OK;
}

int mem_used(void)
{
    /* parcours de tous les blocs du heap, de proche en proche */
    int off = 0, used = 0;
    while (off + HDR <= HEAP_SIZE) {
        BlockHeader h = rd(off);
        if (h.magic == MAGIC_USED)
            used += HDR + h.size;
        off += HDR + h.size;
    }
    return used;
}
