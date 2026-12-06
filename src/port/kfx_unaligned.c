/*
 * frank-dk1 — unaligned LDRD/STRD/LDM/STM emulated in the UsageFault.
 *
 * KeeperFX lays out much of its state with #pragma pack(1) (it was written
 * for x86, where alignment never faults), and naturally aligned structs sit
 * at odd offsets inside the packed ones. GCC trusts the inner type's
 * alignment and merges neighbouring words into LDRD/STRD/LDM/STM, which the
 * Cortex-M33 always faults on when the address is unaligned (single LDR/STR
 * do not). Here such an instruction is done with byte accesses and the
 * program goes on after it; every faulting PC is counted ("~C unal~"), so the
 * hot ones can be fixed in the source instead. Anything else goes on to the
 * HardFault (frank-sdk's recovery).
 *
 * Core 0 only (the engine's core); core 1 runs the port's own code.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "hardware/structs/scb.h"

#define CFSR_UNALIGNED (1u << 24)
#define SHCSR_USGFAULTENA (1u << 18)
#define NPC 16

static struct {
    uint32_t pc, count;
} sites[NPC];
static uint32_t total, unknown;

extern void isr_hardfault(void);

static void note(uint32_t pc)
{
    total++;
    for (int i = 0; i < NPC; i++) {
        if (sites[i].pc == pc) {
            sites[i].count++;
            return;
        }
        if (!sites[i].pc) {
            sites[i].pc = pc;
            sites[i].count = 1;
            return;
        }
    }
    unknown++;
}

static inline uint32_t rd32(uint32_t a)
{
    const volatile uint8_t *p = (const volatile uint8_t *)a;
    return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;
}

static inline void wr32(uint32_t a, uint32_t v)
{
    volatile uint8_t *p = (volatile uint8_t *)a;
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

/* the registers at the fault: r0-r3, r12, lr in the hardware frame, r4-r11
 * pushed by the handler; sp and pc are not taken as operands here */
typedef struct {
    uint32_t *frame; /* r0 r1 r2 r3 r12 lr pc xpsr */
    uint32_t *saved; /* r4 .. r11 */
} regs_t;

static bool reg_get(const regs_t *r, unsigned n, uint32_t *v)
{
    if (n < 4) *v = r->frame[n];
    else if (n < 12) *v = r->saved[n - 4];
    else if (n == 12) *v = r->frame[4];
    else if (n == 14) *v = r->frame[5];
    else return false;
    return true;
}

static bool reg_set(const regs_t *r, unsigned n, uint32_t v)
{
    if (n < 4) r->frame[n] = v;
    else if (n < 12) r->saved[n - 4] = v;
    else if (n == 12) r->frame[4] = v;
    else if (n == 14) r->frame[5] = v;
    else return false;
    return true;
}

/* LDM/STM of the registers in list from addr up; writeback: the new base */
static bool multiple(const regs_t *r, bool load, unsigned rn, uint32_t list, bool db, bool wb)
{
    uint32_t base;
    if (!reg_get(r, rn, &base) || (list & 0xA000u)) /* no sp, no pc */
        return false;
    unsigned n = (unsigned)__builtin_popcount(list);
    uint32_t a = db ? base - 4 * n : base;
    for (unsigned i = 0; i < 15; i++) {
        if (!(list & (1u << i)))
            continue;
        if (load) {
            if (!reg_set(r, i, rd32(a)))
                return false;
        } else {
            uint32_t v;
            if (!reg_get(r, i, &v))
                return false;
            wr32(a, v);
        }
        a += 4;
    }
    if (wb && !(load && (list & (1u << rn))))
        reg_set(r, rn, db ? base - 4 * n : base + 4 * n);
    return true;
}

/* 0: done (pc moved on), else not an instruction handled here */
int __attribute__((used)) kfx_unaligned_fixup(uint32_t *frame, uint32_t *saved)
{
    if (!(scb_hw->cfsr & CFSR_UNALIGNED))
        return 1;
    regs_t r = {frame, saved};
    uint32_t pc = frame[6];
    uint16_t hw1 = *(const uint16_t *)pc;
    bool ok = false;
    unsigned size = 2;
    if ((hw1 & 0xF000u) == 0xC000u) {
        /* LDM/STM T1 (16-bit): base r0-r7, increment after */
        bool load = hw1 & 0x0800u;
        unsigned rn = (hw1 >> 8) & 7;
        ok = multiple(&r, load, rn, hw1 & 0xFFu, false, true);
    } else if ((hw1 & 0xE000u) == 0xE000u && (hw1 & 0x1800u)) {
        size = 4;
        uint16_t hw2 = *(const uint16_t *)(pc + 2);
        unsigned rn = hw1 & 0xFu;
        bool load = hw1 & 0x10u, wb = hw1 & 0x20u;
        if ((hw1 & 0xFFC0u) == 0xE880u || (hw1 & 0xFFC0u) == 0xE900u) {
            /* LDM/STM T2: IA (E880) or DB (E900) */
            ok = multiple(&r, load, rn, hw2, (hw1 & 0xFFC0u) == 0xE900u, wb);
        } else if ((hw1 & 0xFE40u) == 0xE840u && (hw1 & 0x0120u)) {
            /* LDRD/STRD (immediate) T1: P U 1 W L */
            bool p = hw1 & 0x100u, u = hw1 & 0x80u;
            unsigned rt = hw2 >> 12, rt2 = (hw2 >> 8) & 0xFu;
            uint32_t off = (hw2 & 0xFFu) << 2, base;
            if (reg_get(&r, rn, &base)) {
                uint32_t target = u ? base + off : base - off;
                uint32_t a = p ? target : base;
                if (load) {
                    uint32_t v0 = rd32(a), v1 = rd32(a + 4);
                    ok = reg_set(&r, rt, v0) && reg_set(&r, rt2, v1);
                } else {
                    uint32_t v0, v1;
                    ok = reg_get(&r, rt, &v0) && reg_get(&r, rt2, &v1);
                    if (ok) {
                        wr32(a, v0);
                        wr32(a + 4, v1);
                    }
                }
                if (ok && wb)
                    reg_set(&r, rn, target);
            }
        }
    }
    if (!ok)
        return 1;
    note(pc);
    frame[6] = pc + size;
    scb_hw->cfsr = CFSR_UNALIGNED; /* write one to clear */
    return 0;
}

/* r0: the frame (msp or psp, as EXC_RETURN says); r4-r11 pushed for the
 * fixup to read and change; not handled: on to the HardFault. The stack
 * limit (MSPLIM, kfx_main.c) is lifted while here, so a stack overflow
 * (UsageFault STKOF) reaches the HardFault's crash report with room to
 * run; it is set again only after an unaligned access was emulated. */
void __attribute__((naked, used)) isr_usagefault(void)
{
    __asm volatile(
        "mrs r3, msplim\n"
        "movs r2, #0\n"
        "msr msplim, r2\n"
        "tst lr, #4\n"
        "ite eq\n"
        "mrseq r0, msp\n"
        "mrsne r0, psp\n"
        "push {r3-r11, lr}\n"
        "add r1, sp, #4\n"
        "bl kfx_unaligned_fixup\n"
        "mov r2, r0\n"
        "pop {r3-r11, lr}\n"
        "cbnz r2, 1f\n"
        "msr msplim, r3\n"
        "bx lr\n"
        "1: b isr_hardfault\n");
}

void kfx_unaligned_init(void)
{
    scb_hw->shcsr |= SHCSR_USGFAULTENA;
}

void kfx_unaligned_report(void)
{
    printf("unaligned: %lu emulated (%lu at other sites)\n", (unsigned long)total, (unsigned long)unknown);
    for (int i = 0; i < NPC && sites[i].pc; i++)
        printf("  pc 0x%08lx  %lu\n", (unsigned long)sites[i].pc, (unsigned long)sites[i].count);
}
