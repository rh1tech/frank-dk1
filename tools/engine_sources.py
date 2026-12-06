"""
frank-dk1 — which KeeperFX sources the firmware builds: upstream's own list
(keeperfx/linux.mk, KFX_SOURCES) less what the board has no use for, which
src/port/ replaces or stubs.

Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
SPDX-License-Identifier: GPL-2.0-or-later
"""
import os
import re

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# Not built: their functions are in src/port/ (kfx_stubs.c and the platform
# files), or nothing calls them on the board.
EXCLUDED = {
    # networking: ENet, UPnP/NAT-PMP, the lobby, matchmaking over curl
    "src/bflib_enet.cpp", "src/net_portforward.cpp", "src/net_holepunch.c",
    "src/net_lan.c", "src/net_lobby.c", "src/net_matchmaking.c",
    "src/front_landview_multiplayer.c",
    # Lua: only mods and custom maps script with it (src/port/kfx_lua_stub.c)
    "src/lua_api.c", "src/lua_api_lens.c", "src/lua_api_map.c",
    "src/lua_api_player.c", "src/lua_api_room.c", "src/lua_api_things.c",
    "src/lua_api_slabs.c", "src/lua_base.c", "src/lua_api_camera.c",
    "src/lua_cfg_funcs.c", "src/lua_params.c", "src/lua_triggers.c",
    "src/lua_utils.c", "src/kfx/lense/LuaLensEffect.cpp",
    # movies (ffmpeg), the moon phase (astronomy), the JSON API over TCP,
    # screenshots to PNG, the OS layer, crash dumps, joysticks
    "src/bflib_fmvids.cpp", "src/moonphase.c", "src/api.c", "src/scrcapt.c",
    "src/linux.cpp", "src/bflib_crash.c", "src/bflib_input_joyst.cpp",
    # sound: OpenAL and SDL_mixer (src/port/kfx_sound.c)
    "src/bflib_sndlib.cpp",
}

# The board's replacements and the libraries KeeperFX downloads prebuilt.
EXTRA = [
    "keeperfx/deps/centitoml/toml_api.c",
    "third_party/centijson/json.c",
    "third_party/centijson/json-dom.c",
    "third_party/centijson/value.c",
    "third_party/miniz/miniz.c",
]

# C++ sources that catch exceptions (file parsing): built with -fexceptions
CXX_EXCEPTIONS = {
    "keeperfx/src/spritesheet.cpp", "keeperfx/src/gui_soundmsgs.cpp", "keeperfx/src/main.cpp",
}

# included first in every engine source
FORCE_INCLUDE = "src/compat/kfx_board.h"

INCLUDES = [
    "src/compat",
    "keeperfx/src",
    "keeperfx/deps/centitoml",
    "third_party/centijson",
    "third_party/miniz",
]

DEFINES = [
    "FRANK_DK1=1",
    "BFDEBUG_LEVEL=0",
    "SPNG_STATIC=1",
    # miniz: the zlib calls only (no files, no clock)
    "MINIZ_NO_STDIO", "MINIZ_NO_TIME", "MINIZ_NO_ARCHIVE_WRITING_APIS",
]


def upstream_sources():
    text = open(os.path.join(ROOT, "keeperfx/linux.mk")).read()
    block = re.search(r"KFX_SOURCES = \\\n(.*?)\n\n", text, re.S).group(1)
    return [l.strip(" \\") for l in block.splitlines() if l.strip(" \\")]


def engine_sources():
    """The engine's sources, relative to the repository root."""
    srcs = ["keeperfx/" + s for s in upstream_sources() if s not in EXCLUDED]
    return srcs + EXTRA


if __name__ == "__main__":
    # for CMake: the sources, then the C++ ones built with exceptions, as two
    # ;-lists on two lines
    print(";".join(engine_sources()))
    print(";".join(sorted(CXX_EXCEPTIONS)))
