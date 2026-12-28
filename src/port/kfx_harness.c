/*
 * frank-dk1 — the test harness's commands on the console (tools/play.py
 * plays scripts of them):
 *   key NAME [MS]      a key pressed for MS ms (100); keydown/keyup NAME
 *   mouse X Y          the game's pointer to (X, Y), in screen pixels
 *   click [l|r|m] [X Y] a click there (the pointer moved first)
 *   wheel N            the wheel N notches (+ up)
 *   perf               frames and game turns per second since the last perf
 *   where              where the game is (WHERE ...: menus or level, turn)
 * Key names: a-z 0-9 f1-f12 up down left right space return esc tab bksp
 * del ins home end pgup pgdn ctrl shift alt rctrl rshift ralt.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "pre_inc.h"
#include "globals.h"
#include "bflib_basics.h"
#include "bflib_mouse.h"
#include "kfx_video.h"
#include "bflib_video.h"
#include "frontend.h"
#include "game_legacy.h"
#include "game_merge.h"
#include "player_data.h"
#include "kjm_input.h"
#include "config_campaigns.h"
#include "console_cmd.h"
#include "player_instances.h"
#include "dungeon_data.h"
#include "thing_data.h"
#include "thing_list.h"
#include <SDL2/SDL.h>
#include "frank/platform.h"
#include "pico/stdlib.h"
#include "post_inc.h"

void kfx_inject_key(int sym, bool down);
void kfx_inject_key_for(int sym, uint32_t ms);
void kfx_inject_button(int button, bool down);
void kfx_inject_wheel(int y);
void kfx_inject_mouse_on(void);
extern uint32_t kfx_render_frame;

static const struct {
    const char *name;
    int sym;
} keys[] = {
    {"up", SDLK_UP}, {"down", SDLK_DOWN}, {"left", SDLK_LEFT}, {"right", SDLK_RIGHT},
    {"space", SDLK_SPACE}, {"return", SDLK_RETURN}, {"enter", SDLK_RETURN}, {"esc", SDLK_ESCAPE},
    {"tab", SDLK_TAB}, {"bksp", SDLK_BACKSPACE}, {"del", SDLK_DELETE}, {"ins", SDLK_INSERT},
    {"home", SDLK_HOME}, {"end", SDLK_END}, {"pgup", SDLK_PAGEUP}, {"pgdn", SDLK_PAGEDOWN},
    {"ctrl", SDLK_LCTRL}, {"shift", SDLK_LSHIFT}, {"alt", SDLK_LALT}, {"rctrl", SDLK_RCTRL},
    {"rshift", SDLK_RSHIFT}, {"ralt", SDLK_RALT}, {"minus", SDLK_MINUS}, {"equals", SDLK_EQUALS},
};

static int key_of(const char *name)
{
    if (!name[1] && name[0] >= 'a' && name[0] <= 'z')
        return SDLK_a + (name[0] - 'a');
    if (!name[1] && name[0] >= '1' && name[0] <= '9')
        return SDLK_1 + (name[0] - '1');
    if (!strcmp(name, "0"))
        return SDLK_0;
    if (name[0] == 'f' && name[1] >= '1' && name[1] <= '9') {
        int n = atoi(name + 1);
        if (n >= 1 && n <= 12)
            return SDLK_F1 + n - 1;
    }
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++)
        if (!strcmp(keys[i].name, name))
            return keys[i].sym;
    return -1;
}

static int words(const char *args, char out[][16], int max)
{
    int n = 0;
    while (args && *args && n < max) {
        while (*args == ' ')
            args++;
        if (!*args)
            break;
        int k = 0;
        while (*args && *args != ' ' && k < 15)
            out[n][k++] = *args++;
        out[n][k] = 0;
        while (*args && *args != ' ')
            args++;
        n++;
    }
    return n;
}

static void cmd_key(const char *args)
{
    char w[2][16];
    int n = words(args, w, 2);
    int sym = n ? key_of(w[0]) : -1;
    if (sym < 0) {
        printf("key: which? (%s)\n", n ? w[0] : "");
        return;
    }
    kfx_inject_key_for(sym, n > 1 ? (uint32_t)atoi(w[1]) : 100);
    printf("key %s\n", w[0]);
}

static void cmd_keydown(const char *args)
{
    char w[1][16];
    int sym = words(args, w, 1) ? key_of(w[0]) : -1;
    if (sym >= 0)
        kfx_inject_key(sym, true);
}

static void cmd_keyup(const char *args)
{
    char w[1][16];
    int sym = words(args, w, 1) ? key_of(w[0]) : -1;
    if (sym >= 0)
        kfx_inject_key(sym, false);
}

/* The pointer's places are counted from the command to the next one (0: just
 * the count) */
void kfx_inject_glide(uint32_t ms);
uint32_t kv_cursor_moves(void);
static void cmd_glide(const char *args)
{
    static uint32_t moves, frames;
    printf("GLIDE pointer at %lu new places in %lu frames shown\n", (unsigned long)(kv_cursor_moves() - moves), (unsigned long)(kv_frame_count() - frames));
    moves = kv_cursor_moves();
    frames = kv_frame_count();
    kfx_inject_mouse_on();
    kfx_inject_glide((uint32_t)atoi(args));
}

static void cmd_mouse(const char *args)
{
    char w[2][16];
    if (words(args, w, 2) != 2)
        return;
    kfx_inject_mouse_on();
    LbMouseSetPosition(atoi(w[0]), atoi(w[1]));
    printf("mouse %d %d\n", atoi(w[0]), atoi(w[1]));
}

static int button_of(const char *w)
{
    return w[0] == 'r' ? SDL_BUTTON_RIGHT : w[0] == 'm' ? SDL_BUTTON_MIDDLE : SDL_BUTTON_LEFT;
}

static void cmd_click(const char *args)
{
    char w[3][16];
    int n = words(args, w, 3);
    int b = n && (w[0][0] == 'l' || w[0][0] == 'r' || w[0][0] == 'm') && !w[0][1] ? button_of(w[0]) : SDL_BUTTON_LEFT;
    int first = (n && !w[0][1] && (w[0][0] == 'l' || w[0][0] == 'r' || w[0][0] == 'm')) ? 1 : 0;
    kfx_inject_mouse_on();
    if (n - first >= 2)
        LbMouseSetPosition(atoi(w[first]), atoi(w[first + 1]));
    kfx_inject_button(b, true);
    kfx_inject_button(b, false);
    printf("click\n");
}

static void cmd_wheel(const char *args)
{
    kfx_inject_wheel(atoi(args));
}

static void cmd_perf(const char *args)
{
    (void)args;
    extern uint32_t kfx_dom_live;
    if (kfx_dom_live)
        printf("PERF the config reader still holds %lu blocks in poly_pool\n", (unsigned long)kfx_dom_live);
    static uint32_t last_us, last_frames, last_turn;
    uint32_t now = time_us_32(), frames = kfx_render_frame, turn = (uint32_t)game.play_gameturn;
    if (last_us) {
        float s = (now - last_us) / 1e6f;
        printf("PERF fps %.1f tps %.1f over %.1f s (turn %lu)\n", (frames - last_frames) / s,
               (turn - last_turn) / s, s, (unsigned long)turn);
        extern uint32_t kgp_hits, kgp_misses, kgp_direct, kgp_flushes, kgp_tris;
        float n = (float)(frames - last_frames) + 0.001f;
        printf("PERF a frame: %.0f triangles, %.0f flushes, tiles %.0f kept %.0f copied %.0f from flash\n",
               kgp_tris / n, kgp_flushes / n, kgp_hits / n, kgp_misses / n, kgp_direct / n);
        kgp_hits = kgp_misses = kgp_direct = kgp_flushes = kgp_tris = 0;
    } else {
        printf("PERF started\n");
    }
    last_us = now;
    last_frames = frames;
    last_turn = turn;
}

static void cmd_where(const char *args)
{
    (void)args;
    struct PlayerInfo *pl = get_my_player();
    TbBool in_level = (game.operation_flags & GOF_SingleLevel) || game.play_gameturn > 0;
    printf("WHERE %s level %d turn %lu view %d frontend %d mouse %ld %ld screen %dx%d\n",
           in_level ? "game" : "menus", (int)get_loaded_level_number(), (unsigned long)game.play_gameturn,
           (int)pl->view_type, frontend_menu_state, (long)GetMouseX(), (long)GetMouseY(),
           (int)lbDisplay.PhysicalScreenWidth, (int)lbDisplay.PhysicalScreenHeight);
}

/* "credits": the campaign's credits as loaded, and where they scroll */
static void cmd_credits(const char *args)
{
    (void)args;
    extern long credits_offset;
    extern int credits_end;
    int n = 0;
    while (n < CAMPAIGN_CREDITS_COUNT && campaign.credits[n].kind != CIK_None)
        n++;
    printf("CREDITS %d items, offset %ld, end %d, file %s, data %p\n", n, credits_offset, credits_end,
           campaign.credits_fname, (void *)campaign.credits_data);
    for (int i = 0; i < n && i < 3; i++)
        printf("  %d: kind %d font %d num %ld str %s\n", i, (int)campaign.credits[i].kind,
               (int)campaign.credits[i].font, (long)campaign.credits[i].num,
               campaign.credits[i].kind == CIK_DirectText ? campaign.credits[i].str : "");
}

/* "cheat LINE": one of the engine's own console commands ("power.give all",
 * "creature.create DRAGON 5 3"), its cheat mode on */
static void cmd_cheat(const char *args)
{
    char line[96];
    snprintf(line, sizeof(line), "%s", args ? args : "");
    game.easter_eggs_enabled = true;
    printf("cheat: %s\n", cmd_exec(my_player_number, line) ? "done" : "refused");
}

/* "possess": into the first imp of the player's, as with the spell; again: out */
static void cmd_possess(const char *args)
{
    (void)args;
    struct PlayerInfo *player = get_my_player();
    struct Thing *imp = thing_get(get_players_num_dungeon(my_player_number)->digger_list_start);
    if (player->view_type == PVT_CreatureContrl) {
        set_player_instance(player, PI_DirctCtLeave, 0);
        return;
    }
    if (thing_is_invalid(imp)) {
        printf("possess: no imp\n");
        return;
    }
    player->influenced_thing_idx = imp->index;
    player->influenced_thing_creation = imp->creation_turn;
    set_player_instance(player, PI_DirctCtrl, 0);
}

void kfx_harness_init(void)
{
    frank_console_add("possess", cmd_possess, "into the first imp, as with the spell; again: out of it");
    frank_console_add("cheat", cmd_cheat, "LINE: a command of the engine's own console, its cheats on");
    frank_console_add("credits", cmd_credits, "the campaign's credits as loaded");
    frank_console_add("key", cmd_key, "NAME [MS]: a key pressed (harness)");
    frank_console_add("keydown", cmd_keydown, "NAME: a key held (harness)");
    frank_console_add("keyup", cmd_keyup, "NAME: a key let go (harness)");
    frank_console_add("glide", cmd_glide, "MS: a mouse moved to the right, a count each ms; the places the pointer was shown at (harness)");
    frank_console_add("mouse", cmd_mouse, "X Y: the game's pointer there (harness)");
    frank_console_add("click", cmd_click, "[l|r|m] [X Y]: a click (harness)");
    frank_console_add("wheel", cmd_wheel, "N: wheel notches (harness)");
    frank_console_add("perf", cmd_perf, "fps and turns per second since the last perf");
    frank_console_add("where", cmd_where, "where the game is (WHERE ...)");
}
