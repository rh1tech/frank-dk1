/*
 * frank-dk1 — a hardware watchpoint (DWT comparator 0, debug monitor) for
 * finding what writes a word it should not: "~C watch ADDR~" or
 * kfx_watch(addr); each write's PC and LR is recorded in the handler and
 * printed from the main loop (kfx_watch_poll), never from the exception.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <stdint.h>
#include <stdio.h>

#define DEMCR (*(volatile uint32_t *)0xE000EDFCu)
#define DEMCR_TRCENA (1u << 24)
#define DEMCR_MON_EN (1u << 16)
#define DWT_COMP0 (*(volatile uint32_t *)0xE0001020u)
#define DWT_FUNCTION0 (*(volatile uint32_t *)0xE0001028u)
/* ARMv8-M: DATAVSIZE word, ACTION debug event, MATCH data address written */
#define FUNCTION_WORD_WRITE ((2u << 10) | (1u << 4) | 5u)

#define HITS 8
static volatile uint32_t hit_pc[HITS], hit_lr[HITS], hit_val[HITS];
static volatile uint32_t nhits, printed;
static volatile uint32_t watched;

void __attribute__((used)) kfx_watch_hit(uint32_t *frame)
{
    uint32_t n = nhits;
    if (n < HITS) {
        hit_pc[n] = frame[6];
        hit_lr[n] = frame[5];
        hit_val[n] = watched ? *(volatile uint32_t *)watched : 0;
    }
    nhits = n + 1;
    (void)DWT_FUNCTION0; /* reading clears MATCHED */
}

void __attribute__((naked, used)) isr_debugmonitor(void)
{
    __asm volatile(
        "tst lr, #4\n"
        "ite eq\n"
        "mrseq r0, msp\n"
        "mrsne r0, psp\n"
        "push {r4, lr}\n"
        "bl kfx_watch_hit\n"
        "pop {r4, pc}\n");
}

void kfx_watch(uint32_t addr)
{
    DEMCR |= DEMCR_TRCENA | DEMCR_MON_EN;
    watched = addr & ~3u;
    DWT_COMP0 = watched;
    DWT_FUNCTION0 = FUNCTION_WORD_WRITE;
    printf("watch: writes to 0x%08lx (DEMCR %08lx, FUNCTION %08lx)\n", (unsigned long)watched,
           (unsigned long)DEMCR, (unsigned long)DWT_FUNCTION0);
}

/* the main loop: the writes seen since the last call */
void kfx_watch_poll(void)
{
    while (printed < nhits && printed < HITS) {
        uint32_t i = printed++;
        printf("watch: 0x%08lx written (now %08lx) by pc 0x%08lx lr 0x%08lx\n", (unsigned long)watched,
               (unsigned long)hit_val[i], (unsigned long)hit_pc[i], (unsigned long)hit_lr[i]);
    }
}
