/*
 * frank-dk1 — what the board leaves out of KeeperFX, as functions that say
 * "not here": network play (ENet, LAN, the lobby, matchmaking), the moon
 * phase, the JSON API, game controllers, crash dumps, screenshots and
 * movie capture, the intro movies, Steam, and the PNG and zip readers of
 * mods' custom sprites (src/compat/spng.h, src/compat/minizip/unzip.h).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "pre_inc.h"
#include "globals.h"
#include "bflib_basics.h"
#include "bflib_joyst.h"
#include "bflib_crash.h"
#include "bflib_fmvids.h"
#include "bflib_enet.h"
#include "net_lan.h"
#include "net_lobby.h"
#include "net_matchmaking.h"
#include "front_landview.h"
#include "moonphase.h"
#include "scrcapt.h"
#include "platform.h"
#include "api.h"
#include <SDL2/SDL.h>
#include <spng.h>
#include <minizip/unzip.h>
#include "post_inc.h"

/* ---- network play: single player only ---- */
long fe_net_level_selected;
struct ScreenPacket net_screen_packet[MAX_NET_USERS];
struct TbNetworkSessionNameEntry lan_sessions[LAN_SESSIONS_MAX] __attribute__((section(".psram_bss")));
int lan_session_count;
struct TbNetworkSessionNameEntry matchmaking_sessions[MATCHMAKING_SESSIONS_MAX] __attribute__((section(".psram_bss")));
int matchmaking_session_count;
char join_lobby_id[MATCHMAKING_ID_MAX];

struct NetSP *InitEnetSP(void) { return NULL; }
void enet_matchmaking_host_update(void) {}
unsigned long GetPing(int id) { (void)id; return 0; }
unsigned int GetPacketLoss(int id) { (void)id; return 0; }
unsigned int GetClientDataInTransit(void) { return 0; }
unsigned int GetClientPacketsLost(void) { return 0; }
unsigned int GetDownloadRateBytesPerSecond(void) { return 0; }
unsigned int GetUploadRateBytesPerSecond(void) { return 0; }
void lan_host_update(void) {}
void lan_refresh_sessions(void) {}
void matchmaking_connect_async(void) {}
void matchmaking_refresh_sessions(void) {}
int matchmaking_request_list(void) { return 0; }

TbError LbNetwork_Create(char *nsname_str, char *plyr_name, uint32_t *plyr_num, void *optns)
{
    (void)nsname_str; (void)plyr_name; (void)plyr_num; (void)optns;
    return Lb_FAIL;
}
TbError LbNetwork_Join(struct TbNetworkSessionNameEntry *nsname, char *playr_name, int32_t *playr_num, void *optns)
{
    (void)nsname; (void)playr_name; (void)playr_num; (void)optns;
    return Lb_FAIL;
}
TbError LbNetwork_EnumeratePlayers(struct TbNetworkSessionNameEntry *sesn, TbNetworkCallbackFunc callback, void *user_data)
{
    (void)sesn; (void)callback; (void)user_data;
    return Lb_FAIL;
}
TbError LbNetwork_EnumerateSessions(TbNetworkCallbackFunc callback, void *ptr)
{
    (void)callback; (void)ptr;
    return Lb_OK;
}
TbError LbNetwork_ExchangeFrontend(void *send_buf, void *server_buf, size_t frame_size)
{
    (void)send_buf; (void)server_buf; (void)frame_size;
    return Lb_OK;
}
void LbNetwork_InitSessionsFromCmdLine(const char *str) { (void)str; }
void LbNetwork_SetServerPort(int port) { (void)port; }
TbError LbNetwork_Stop(void) { return Lb_OK; }
TbError process_login_message(NetUserId source, char *read_pos) { (void)source; (void)read_pos; return Lb_FAIL; }
TbError process_user_update_message(NetUserId source, char *read_pos) { (void)source; (void)read_pos; return Lb_FAIL; }

/* the multiplayer land view (front_landview_multiplayer.c): never entered */
TbBool frontnetmap_load(void) { return false; }
void frontnetmap_unload(void) {}
void frontnetmap_input(void) {}
void frontnetmap_draw(void) {}
TbBool frontnetmap_update(void) { return true; }

/* ---- the moon phase: no clock worth trusting at boot, never full ---- */
short is_full_moon, is_near_full_moon, is_new_moon, is_near_new_moon;
short calculate_moon_phase(short do_calculate, short add_to_log) { (void)do_calculate; (void)add_to_log; return 0; }

/* ---- the JSON API for external tools ---- */
int api_init_server(void) { return 0; }
void api_update_server(void) {}
void api_event(const char *event_name) { (void)event_name; }

/* ---- game controllers: keyboard and mouse only, for now ---- */
TbControllerButtons controller_button_state;
void init_controller_input(void) {}
TbBool controller_connected(void) { return false; }
void controller_rumble(long ms) { (void)ms; }
float cbtn_axis_value(TbControllerButtons btn) { (void)btn; return 0.0f; }
void JEvent(const SDL_Event *ev) { (void)ev; }

/* ---- the OS: the board's own recovery handles crashes ---- */
void LbErrorParachuteInstall(void) {}
void LbErrorParachuteUpdate(void) {}
const char *get_os_version(void) { return "frank-sdk RP2350"; }
const void *get_image_base(void) { return NULL; }
const char *get_wine_version(void) { return NULL; }
const char *get_wine_host(void) { return NULL; }
int steam_api_init(void) { return 0; }
void steam_api_shutdown(void) {}

/* ---- screenshots and movie capture (the console's "shot" takes frames) ---- */
unsigned char screenshot_format;
TbBool perform_any_screen_capturing(void) { return false; }
TbBool movie_record_start(void) { return false; }
TbBool movie_record_stop(void) { return false; }

/* the intro and outro movies (Smacker): src/port/kfx_movie.cpp */

/* ---- mods' custom sprites: no PNG or zip reader yet, every pack fails ---- */
spng_ctx *spng_ctx_new(int flags) { (void)flags; return NULL; }
void spng_ctx_free(spng_ctx *ctx) { (void)ctx; }
int spng_set_png_buffer(spng_ctx *ctx, const void *buf, size_t size) { (void)ctx; (void)buf; (void)size; return -1; }
int spng_set_png_stream(spng_ctx *ctx, spng_rw_fn *fn, void *user) { (void)ctx; (void)fn; (void)user; return -1; }
int spng_set_crc_action(spng_ctx *ctx, int critical, int ancillary) { (void)ctx; (void)critical; (void)ancillary; return -1; }
int spng_set_chunk_limits(spng_ctx *ctx, size_t chunk_size, size_t cache_size)
{
    (void)ctx; (void)chunk_size; (void)cache_size;
    return -1;
}
int spng_get_ihdr(spng_ctx *ctx, struct spng_ihdr *ihdr) { (void)ctx; (void)ihdr; return -1; }
int spng_get_plte(spng_ctx *ctx, struct spng_plte *plte) { (void)ctx; (void)plte; return -1; }
int spng_get_text(spng_ctx *ctx, struct spng_text *text, uint32_t *n_text) { (void)ctx; (void)text; *n_text = 0; return -1; }
int spng_decoded_image_size(spng_ctx *ctx, int fmt, size_t *len) { (void)ctx; (void)fmt; *len = 0; return -1; }
int spng_decode_image(spng_ctx *ctx, void *out, size_t len, int fmt, int flags)
{
    (void)ctx; (void)out; (void)len; (void)fmt; (void)flags;
    return -1;
}
const char *spng_strerror(int err) { (void)err; return "no PNG decoder on this board"; }

unzFile unzOpen(const char *path) { (void)path; return NULL; }
int unzClose(unzFile f) { (void)f; return UNZ_OK; }
int unzGoToFirstFile(unzFile f) { (void)f; return UNZ_END_OF_LIST_OF_FILE; }
int unzGoToNextFile(unzFile f) { (void)f; return UNZ_END_OF_LIST_OF_FILE; }
int unzLocateFile(unzFile f, const char *name, int case_sensitivity) { (void)f; (void)name; (void)case_sensitivity; return -1; }
int unzGetCurrentFileInfo64(unzFile f, unz_file_info64 *info, char *name, unsigned long name_size,
                            void *extra, unsigned long extra_size, char *comment, unsigned long comment_size)
{
    (void)f; (void)info; (void)name; (void)name_size; (void)extra; (void)extra_size; (void)comment; (void)comment_size;
    return -1;
}
int unzGetFilePos64(unzFile f, unz64_file_pos *pos) { (void)f; (void)pos; return -1; }
int unzGoToFilePos64(unzFile f, const unz64_file_pos *pos) { (void)f; (void)pos; return -1; }
int unzOpenCurrentFile(unzFile f) { (void)f; return -1; }
int unzReadCurrentFile(unzFile f, void *buf, unsigned len) { (void)f; (void)buf; (void)len; return -1; }
int unzCloseCurrentFile(unzFile f) { (void)f; return UNZ_OK; }

/* ---- the console's "game": where the game is ---- */
#include "game_legacy.h"
#include "bflib_inputctrl.h"
#include "bflib_video.h"
#include "game_lghtshdw.h"
#include "vidmode.h"
#include "light_data.h"
#include "player_data.h"
#include "dungeon_data.h"
#include "thing_data.h"
#include "thing_list.h"
void kfx_game_report(void)
{
    extern uint32_t kfx_render_frame;
    printf("game: turn %lu, frames drawn %lu, operation flags 0x%02x (paused %d), app active %d, view mode %d\n",
           (unsigned long)game.play_gameturn, (unsigned long)kfx_render_frame, (unsigned)game.operation_flags,
           (game.operation_flags & GOF_Paused) != 0, (int)lbAppActive, (int)get_my_player()->view_type);
    long lsum = 0, lmax = 0;
    for (int i = 0; i < 256 * 256; i += 97) {
        long l = game.lish.subtile_lightness[i];
        lsum += l;
        if (l > lmax) lmax = l;
    }
    long fsum = 0;
    for (int i = 0; i < 256 * 64; i += 61)
        fsum += pixmap.fade_tables[i];
    int nlights = 0;
    for (int i = 1; i < LIGHTS_COUNT; i++)
        if (game.lish.lights[i].flags & LgtF_Allocated)
            nlights++;
    printf("light: enabled %d, ambient %ld, %d lights, subtile lightness mean %ld max %ld, fade table sum %ld, map %ldx%ld\n",
           (int)game.lish.light_enabled, (long)game.lish.global_ambient_light, nlights, lsum / (256 * 256 / 97), lmax, fsum,
           (long)game.map_subtiles_x, (long)game.map_subtiles_y);
    struct PlayerInfo *pl = get_my_player();
    struct Dungeon *dg = get_players_dungeon(pl);
    int nthings = 0;
    for (int i = 1; i < THINGS_COUNT; i++)
        if (thing_exists(thing_get(i)))
            nthings++;
    const struct Camera *cam = &pl->cameras[0];
    printf("level: player %d, %d things, heart %d, camera 0 at (%d, %d) zoom %ld\n", (int)pl->id_number, nthings,
           dg ? (int)dg->dnheart_idx : -1, (int)cam->mappos.x.stl.num, (int)cam->mappos.y.stl.num, (long)cam->zoom);
    for (int i = 1; i < THINGS_COUNT && i < 40; i++) {
        struct Thing *t = thing_get(i);
        if (thing_exists(t))
            printf("  thing %d class %d model %d owner %d at (%d.%d, %d.%d, %d)\n", i, t->class_id, t->model, t->owner,
                   t->mappos.x.stl.num, t->mappos.x.stl.pos, t->mappos.y.stl.num, t->mappos.y.stl.pos, t->mappos.z.val);
    }
    for (int i = 1; i < LIGHTS_COUNT; i++) {
        struct Light *l = &game.lish.lights[i];
        if (l->flags & LgtF_Allocated)
            printf("  light %d flags %02x at (%d, %d, %d) radius %d intensity %d\n", i, l->flags,
                   (int)l->mappos.x.stl.num, (int)l->mappos.y.stl.num, (int)l->mappos.z.val, (int)l->radius,
                   (int)l->intensity);
    }
    printf("  lightness around the heart:");
    for (int dy = -3; dy <= 3; dy += 3)
        for (int dx = -3; dx <= 3; dx += 3)
            printf(" %u", game.lish.subtile_lightness[(130 + dy) * 256 + 127 + dx]);
    printf("\n");
    for (int i = 0; i < 4; i++)
        printf("  camera %d at (%d, %d, %d) view_mode %d\n", i, (int)pl->cameras[i].mappos.x.val,
               (int)pl->cameras[i].mappos.y.val, (int)pl->cameras[i].mappos.z.val, (int)pl->cameras[i].view_mode);
}
