/*
 * frank-dk1 — no Lua on the board. KeeperFX runs Lua only for mods, custom
 * maps and one cosmetic effect of the original data (the sentry's smoke,
 * magic.cfg's SmokeWhenFired); the original campaign scripts in DK's own
 * language. Here the level script is never opened, a config's Lua function
 * name resolves to none, and every trigger does nothing.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "pre_inc.h"
#include "globals.h"
#include "config.h"
#include "lua_base.h"
#include "lua_triggers.h"
#include "lua_cfg_funcs.h"
#include "post_inc.h"

struct lua_State *Lvl_script = NULL;

/* config.c: a C function by name, or none (a Lua name has no function here) */
FuncIdx get_function_idx(const char *func_name, const struct NamedCommand *Cfuncs)
{
    if (strcasecmp(func_name, "none") == 0 || strcasecmp(func_name, "0") == 0)
        return 0;
    FuncIdx id = get_id(Cfuncs, func_name);
    if (id >= 0)
        return id;
    WARNLOG("Lua function '%s' ignored: no Lua on this board", func_name);
    return 0;
}

TbBool open_lua_script(LevelNumber lvnum) { (void)lvnum; return false; }
void close_lua_script(void) {}
void cleanup_serialized_data(void) {}
TbBool execute_lua_code_from_console(const char *code) { (void)code; return false; }
TbBool execute_lua_code_from_script(const char *code) { (void)code; return false; }
void generate_lua_types_file(void) {}
void lua_set_random_seed(unsigned int seed) { (void)seed; }

const char *lua_get_serialised_data(size_t *len)
{
    *len = 0;
    return "";
}

void lua_set_serialised_data(const char *data, size_t len) { (void)data; (void)len; }

/* the functions a config names: only Lua's (negative) indexes come here */
short luafunc_crstate_func(FuncIdx func_idx, struct Thing *thing) { (void)func_idx; (void)thing; return 0; }
short luafunc_thing_update_func(FuncIdx func_idx, struct Thing *thing) { (void)func_idx; (void)thing; return 0; }
short luafunc_trap_activation_func(FuncIdx func_idx, struct Thing *trap, struct Thing *creature)
{
    (void)func_idx; (void)trap; (void)creature;
    return 0;
}
short luafunc_shot_hit_thing_func(FuncIdx func_idx, struct Thing *shot, struct Thing *shooter,
                                  struct Thing *target, MapSubtlCoord next_stl_x, MapSubtlCoord next_stl_y)
{
    (void)func_idx; (void)shot; (void)shooter; (void)target; (void)next_stl_x; (void)next_stl_y;
    return 0;
}
TbResult luafunc_magic_use_power(FuncIdx func_idx, PlayerNumber plyr_idx, PowerKind pwkind,
                                 unsigned short splevel, MapSubtlCoord stl_x, MapSubtlCoord stl_y,
                                 struct Thing *thing, unsigned long allow_flags)
{
    (void)func_idx; (void)plyr_idx; (void)pwkind; (void)splevel; (void)stl_x; (void)stl_y;
    (void)thing; (void)allow_flags;
    return Lb_FAIL;
}

/* the triggers */
void lua_on_chatmsg(PlayerNumber plyr_idx, char *msg) { (void)plyr_idx; (void)msg; }
void lua_on_game_start(void) {}
void lua_on_game_tick(void) {}
void lua_on_power_cast(PlayerNumber plyr_idx, PowerKind pwkind, unsigned short splevel,
                       MapSubtlCoord stl_x, MapSubtlCoord stl_y, struct Thing *thing)
{
    (void)plyr_idx; (void)pwkind; (void)splevel; (void)stl_x; (void)stl_y; (void)thing;
}
void lua_on_special_box_activate(PlayerNumber plyr_idx, struct Thing *cratetng) { (void)plyr_idx; (void)cratetng; }
void lua_on_dungeon_destroyed(PlayerNumber plyr_idx) { (void)plyr_idx; }
void lua_on_creature_death(struct Thing *crtng) { (void)crtng; }
void lua_on_creature_rebirth(struct Thing *crtng) { (void)crtng; }
void lua_on_trap_placed(struct Thing *traptng) { (void)traptng; }
void lua_on_object_destroyed(struct Thing *objtng) { (void)objtng; }
void lua_on_apply_damage_to_thing(struct Thing *thing, HitPoints dmg, PlayerNumber dealing_plyr_idx)
{
    (void)thing; (void)dmg; (void)dealing_plyr_idx;
}
void lua_on_level_up(struct Thing *thing) { (void)thing; }
void lua_on_slab_kind_change(MapSlabCoord slb_x, MapSlabCoord slb_y, SlabKind old_slab)
{
    (void)slb_x; (void)slb_y; (void)old_slab;
}
void lua_on_slab_owner_change(MapSlabCoord slb_x, MapSlabCoord slb_y, PlayerNumber old_owner)
{
    (void)slb_x; (void)slb_y; (void)old_owner;
}
void lua_on_room_owner_change(struct Room *room, PlayerNumber old_owner) { (void)room; (void)old_owner; }
void lua_on_shot_hit(struct Thing *shot, struct Thing *shooter, struct Thing *target,
                     MapSubtlCoord next_stl_x, MapSubtlCoord next_stl_y, bool rebound_hit)
{
    (void)shot; (void)shooter; (void)target; (void)next_stl_x; (void)next_stl_y; (void)rebound_hit;
}
