/*
 * frank-dk1 — the part of SDL2 that KeeperFX's kept sources use, on the
 * board (src/port/fsdl2.c). Not SDL: only the names, and only what the
 * engine calls. Key codes are USB HID usage codes (what frank_input gives),
 * so a key event needs no table to reach the engine's own map.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef FRANK_DK1_SDL_H
#define FRANK_DK1_SDL_H

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef uint8_t Uint8;
typedef int8_t Sint8;
typedef uint16_t Uint16;
typedef int16_t Sint16;
typedef uint32_t Uint32;
typedef int32_t Sint32;
typedef uint64_t Uint64;
typedef int64_t Sint64;
typedef enum { SDL_FALSE = 0, SDL_TRUE = 1 } SDL_bool;

#define SDL_arraysize(a) (sizeof(a) / sizeof((a)[0]))
#define SDL_getenv getenv

/* ---- video ---- */
typedef struct SDL_Color { Uint8 r, g, b, a; } SDL_Color;
typedef struct SDL_Rect { int x, y, w, h; } SDL_Rect;
typedef struct SDL_Palette { int ncolors; SDL_Color *colors; } SDL_Palette;
typedef struct SDL_PixelFormat {
    Uint32 format;
    SDL_Palette *palette;
    Uint8 BitsPerPixel, BytesPerPixel;
    Uint32 Rmask, Gmask, Bmask, Amask;
} SDL_PixelFormat;
typedef struct SDL_Surface {
    Uint32 flags;
    SDL_PixelFormat *format;
    int w, h, pitch;
    void *pixels;
    int locked;
} SDL_Surface;
typedef struct SDL_Window SDL_Window;
typedef struct SDL_DisplayMode { Uint32 format; int w, h, refresh_rate; void *driverdata; } SDL_DisplayMode;

#define SDL_INIT_VIDEO 0x20u
#define SDL_HWSURFACE 0x1u
#define SDL_LOGPAL 0x1
#define SDL_PHYSPAL 0x2
#define SDL_PIXELFORMAT_UNKNOWN 0u
#define SDL_WINDOW_FULLSCREEN 0x1u
#define SDL_WINDOW_BORDERLESS 0x10u
#define SDL_WINDOW_RESIZABLE 0x20u
#define SDL_WINDOW_FULLSCREEN_DESKTOP (SDL_WINDOW_FULLSCREEN | 0x1000u)
#define SDL_WINDOWPOS_CENTERED_DISPLAY(d) (0x2FFF0000u | (d))

int SDL_Init(Uint32 flags);
void SDL_Quit(void);
const char *SDL_GetError(void);
SDL_Window *SDL_CreateWindow(const char *title, int x, int y, int w, int h, Uint32 flags);
SDL_Surface *SDL_GetWindowSurface(SDL_Window *win);
int SDL_UpdateWindowSurface(SDL_Window *win);
Uint32 SDL_GetWindowFlags(SDL_Window *win);
int SDL_GetWindowDisplayIndex(SDL_Window *win);
int SDL_SetWindowDisplayMode(SDL_Window *win, const SDL_DisplayMode *mode);
int SDL_SetWindowFullscreen(SDL_Window *win, Uint32 flags);
void SDL_SetWindowSize(SDL_Window *win, int w, int h);
void SDL_SetWindowPosition(SDL_Window *win, int x, int y);
void SDL_SetWindowBordered(SDL_Window *win, SDL_bool bordered);
int SDL_GetNumVideoDisplays(void);
int SDL_GetDisplayBounds(int display, SDL_Rect *rect);
int SDL_GetDesktopDisplayMode(int display, SDL_DisplayMode *mode);
int SDL_GetCurrentDisplayMode(int display, SDL_DisplayMode *mode);
SDL_DisplayMode *SDL_GetClosestDisplayMode(int display, const SDL_DisplayMode *mode, SDL_DisplayMode *closest);
SDL_Surface *SDL_CreateRGBSurface(Uint32 flags, int w, int h, int depth, Uint32 rm, Uint32 gm, Uint32 bm, Uint32 am);
void SDL_FreeSurface(SDL_Surface *s);
int SDL_LockSurface(SDL_Surface *s);
void SDL_UnlockSurface(SDL_Surface *s);
int SDL_BlitSurface(SDL_Surface *src, const SDL_Rect *srcrect, SDL_Surface *dst, SDL_Rect *dstrect);
int SDL_FillRect(SDL_Surface *dst, const SDL_Rect *rect, Uint32 color);
int SDL_SetColorKey(SDL_Surface *s, int flag, Uint32 key);
int SDL_SetPaletteColors(SDL_Palette *pal, const SDL_Color *colors, int first, int n);

/* ---- time ---- */
Uint32 SDL_GetTicks(void);
void SDL_Delay(Uint32 ms);

/* ---- message boxes: printed on the console ---- */
#define SDL_MESSAGEBOX_ERROR 0x10u
#define SDL_MESSAGEBOX_WARNING 0x20u
#define SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT 0x1u
#define SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT 0x2u
typedef struct SDL_MessageBoxButtonData { Uint32 flags; int buttonid; const char *text; } SDL_MessageBoxButtonData;
typedef struct SDL_MessageBoxData {
    Uint32 flags;
    SDL_Window *window;
    const char *title, *message;
    int numbuttons;
    const SDL_MessageBoxButtonData *buttons;
    const void *colorScheme;
} SDL_MessageBoxData;
int SDL_ShowSimpleMessageBox(Uint32 flags, const char *title, const char *message, SDL_Window *win);
int SDL_ShowMessageBox(const SDL_MessageBoxData *data, int *buttonid);

/* ---- mouse ---- */
#define SDL_BUTTON_LEFT 1
#define SDL_BUTTON_MIDDLE 2
#define SDL_BUTTON_RIGHT 3
#define SDL_DISABLE 0
#define SDL_ENABLE 1
Uint32 SDL_GetMouseState(int *x, int *y);
void SDL_WarpMouseInWindow(SDL_Window *win, int x, int y);
SDL_Window *SDL_GetMouseFocus(void);
SDL_Window *SDL_GetKeyboardFocus(void);
int SDL_SetRelativeMouseMode(SDL_bool on);
int SDL_ShowCursor(int toggle);

/* ---- keys: USB HID usage codes; the modifiers' bits are HID's ---- */
typedef Sint32 SDL_Keycode;
enum {
    SDLK_a = 0x04, SDLK_b, SDLK_c, SDLK_d, SDLK_e, SDLK_f, SDLK_g, SDLK_h, SDLK_i, SDLK_j,
    SDLK_k, SDLK_l, SDLK_m, SDLK_n, SDLK_o, SDLK_p, SDLK_q, SDLK_r, SDLK_s, SDLK_t,
    SDLK_u, SDLK_v, SDLK_w, SDLK_x, SDLK_y, SDLK_z,
    SDLK_1 = 0x1E, SDLK_2, SDLK_3, SDLK_4, SDLK_5, SDLK_6, SDLK_7, SDLK_8, SDLK_9, SDLK_0,
    SDLK_RETURN = 0x28, SDLK_ESCAPE, SDLK_BACKSPACE, SDLK_TAB, SDLK_SPACE,
    SDLK_MINUS = 0x2D, SDLK_EQUALS, SDLK_LEFTBRACKET, SDLK_RIGHTBRACKET, SDLK_BACKSLASH,
    SDLK_HASH = 0x32, SDLK_SEMICOLON, SDLK_QUOTE, SDLK_BACKQUOTE, SDLK_COMMA, SDLK_PERIOD,
    SDLK_SLASH, SDLK_CAPSLOCK,
    SDLK_F1 = 0x3A, SDLK_F2, SDLK_F3, SDLK_F4, SDLK_F5, SDLK_F6, SDLK_F7, SDLK_F8, SDLK_F9,
    SDLK_F10, SDLK_F11, SDLK_F12,
    SDLK_PRINTSCREEN = 0x46, SDLK_SCROLLLOCK, SDLK_PAUSE, SDLK_INSERT, SDLK_HOME, SDLK_PAGEUP,
    SDLK_DELETE, SDLK_END, SDLK_PAGEDOWN, SDLK_RIGHT, SDLK_LEFT, SDLK_DOWN, SDLK_UP,
    SDLK_NUMLOCKCLEAR = 0x53, SDLK_KP_DIVIDE, SDLK_KP_MULTIPLY, SDLK_KP_MINUS, SDLK_KP_PLUS,
    SDLK_KP_ENTER, SDLK_KP_1, SDLK_KP_2, SDLK_KP_3, SDLK_KP_4, SDLK_KP_5, SDLK_KP_6,
    SDLK_KP_7, SDLK_KP_8, SDLK_KP_9, SDLK_KP_0, SDLK_KP_PERIOD,
    SDLK_MENU = 0x65, SDLK_POWER = 0x66, SDLK_KP_EQUALS = 0x67,
    SDLK_F13 = 0x68, SDLK_F14, SDLK_F15,
    SDLK_HELP = 0x75, SDLK_UNDO = 0x7A, SDLK_SYSREQ = 0x9A, SDLK_CLEAR = 0x9C,
    SDLK_LCTRL = 0xE0, SDLK_LSHIFT, SDLK_LALT, SDLK_LGUI, SDLK_RCTRL, SDLK_RSHIFT, SDLK_RALT,
    SDLK_RGUI,
    /* shifted characters and keys a PC keyboard has not: never sent */
    SDLK_EXCLAIM = 0x200, SDLK_QUOTEDBL, SDLK_DOLLAR, SDLK_AMPERSAND, SDLK_LEFTPAREN,
    SDLK_RIGHTPAREN, SDLK_ASTERISK, SDLK_PLUS, SDLK_COLON, SDLK_LESS, SDLK_GREATER,
    SDLK_QUESTION, SDLK_AT, SDLK_CARET, SDLK_UNDERSCORE, SDLK_MODE,
};
#define KMOD_NONE 0x00
#define KMOD_LCTRL 0x01
#define KMOD_LSHIFT 0x02
#define KMOD_LALT 0x04
#define KMOD_RCTRL 0x10
#define KMOD_RSHIFT 0x20
#define KMOD_RALT 0x40
#define KMOD_CTRL (KMOD_LCTRL | KMOD_RCTRL)
#define KMOD_SHIFT (KMOD_LSHIFT | KMOD_RSHIFT)
#define KMOD_ALT (KMOD_LALT | KMOD_RALT)

/* ---- events ---- */
enum {
    SDL_QUIT = 0x100,
    SDL_WINDOWEVENT = 0x200, SDL_SYSWMEVENT,
    SDL_KEYDOWN = 0x300, SDL_KEYUP,
    SDL_MOUSEMOTION = 0x400, SDL_MOUSEBUTTONDOWN, SDL_MOUSEBUTTONUP, SDL_MOUSEWHEEL,
    SDL_JOYAXISMOTION = 0x600, SDL_JOYBALLMOTION, SDL_JOYHATMOTION, SDL_JOYBUTTONDOWN,
    SDL_JOYBUTTONUP, SDL_JOYDEVICEADDED, SDL_JOYDEVICEREMOVED,
    SDL_CONTROLLERAXISMOTION = 0x650, SDL_CONTROLLERBUTTONDOWN, SDL_CONTROLLERBUTTONUP,
};
enum {
    SDL_WINDOWEVENT_NONE, SDL_WINDOWEVENT_SHOWN, SDL_WINDOWEVENT_HIDDEN, SDL_WINDOWEVENT_EXPOSED,
    SDL_WINDOWEVENT_MOVED, SDL_WINDOWEVENT_RESIZED, SDL_WINDOWEVENT_SIZE_CHANGED,
    SDL_WINDOWEVENT_MINIMIZED, SDL_WINDOWEVENT_MAXIMIZED, SDL_WINDOWEVENT_RESTORED,
    SDL_WINDOWEVENT_ENTER, SDL_WINDOWEVENT_LEAVE, SDL_WINDOWEVENT_FOCUS_GAINED,
    SDL_WINDOWEVENT_FOCUS_LOST,
};
typedef struct SDL_Keysym { int scancode; SDL_Keycode sym; Uint16 mod; } SDL_Keysym;
typedef struct SDL_KeyboardEvent { Uint32 type; Uint8 state, repeat; SDL_Keysym keysym; } SDL_KeyboardEvent;
typedef struct SDL_MouseMotionEvent { Uint32 type; Uint32 state; Sint32 x, y, xrel, yrel; } SDL_MouseMotionEvent;
typedef struct SDL_MouseButtonEvent { Uint32 type; Uint8 button, state, clicks; Sint32 x, y; } SDL_MouseButtonEvent;
typedef struct SDL_MouseWheelEvent { Uint32 type; Sint32 x, y; } SDL_MouseWheelEvent;
typedef struct SDL_WindowEvent { Uint32 type; Uint8 event; Sint32 data1, data2; } SDL_WindowEvent;
typedef union SDL_Event {
    Uint32 type;
    SDL_KeyboardEvent key;
    SDL_MouseMotionEvent motion;
    SDL_MouseButtonEvent button;
    SDL_MouseWheelEvent wheel;
    SDL_WindowEvent window;
    Uint8 padding[32];
} SDL_Event;
int SDL_PollEvent(SDL_Event *ev);

#ifdef __cplusplus
}
#endif
#endif
