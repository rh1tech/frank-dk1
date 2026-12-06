/*
 * frank-dk1 — KeeperFX's sound library (bflib_sndlib.h) on the board.
 *
 * The sample banks (sound.dat, the speech bank) are converted on a computer
 * (tools/convert_sound.py: 4-bit IMA ADPCM at 11025 Hz, 8 MB for both),
 * copied once into the flash and played from there in place, each voice decoding as it goes and
 * interpolating to the output's rate. Core 1 mixes the voices into
 * frank_audio's ring at 44.1 kHz stereo (HDMI, or the board's DAC) between
 * its scan-out interrupts (kfx_audio_poll); core 0 starts, changes and
 * stops them. A voice is set up while it is off and switched on last, so
 * core 1 never sees half of one.
 *
 * While the flash is written (kfx_audio_hold), the mixer touches neither
 * the flash nor the PSRAM (nor frank_audio's code, in flash): it waits, and
 * the ring runs dry to silence.
 *
 * The music: the CD's tracks converted on a computer
 * (tools/extract_music.py: music/keeperNN.fdm, 22050 Hz stereo 4-bit ADPCM,
 * a byte a frame), read from the card by core 0 a frame at a time into a
 * ring in PSRAM (kfx_music_poll), three seconds ahead, and decoded by core 1
 * with the voices; a track loops, as upstream's.
 *
 * Not yet: the streamed speech files of mods (play_streamed_sample).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "pre_inc.h"
#include "globals.h"
#include "bflib_basics.h"
#include "bflib_fileio.h"
#include "bflib_sound.h"
#include "bflib_sndlib.h"
#include "config.h"
#include "config_strings.h"
#include "config_keeperfx.h"
#include "game_legacy.h"
#include "sounds.h"
#include "config_settings.h"
#include <SDL2/SDL_mixer.h>
#include "kfx_flash.h"
#include "kfx_sound.h"
#include "kfx_sndconv.h"
#include "frank/audio.h"
#include "frank/platform.h"
#include "hardware/sync.h"
#include "pico/stdlib.h"
#include <fcntl.h>
#include <unistd.h>
#include "post_inc.h"

#define OUT_RATE 44100
#define VOICES 32
#define MIX_CHUNK 128

/* ---- the banks (kfx_sndconv.c's format) ---- */
typedef struct {
    const uint8_t *adpcm;
    uint32_t frames;
    uint8_t sfxid;
} sample_t;

typedef struct {
    sample_t *s;
    int count;
} bank_t;

static bank_t banks[2];

static inline uint32_t rd32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

static bool load_bank(bank_t *b, const char *fname)
{
    uint32_t size;
    const uint8_t *f = kfx_sndconv_bank(fname, &size);
    if (!f || size < 8 || memcmp(f, "FDKS", 4) != 0)
        return false;
    int count = f[4] | f[5] << 8;
    if (count <= 0 || 8u + 12u * (uint32_t)count > size)
        return false;
    sample_t *s = calloc((size_t)count, sizeof(sample_t));
    if (!s)
        return false;
    int ok = 0;
    for (int i = 0; i < count; i++) {
        const uint8_t *e = f + 8 + 12 * i;
        uint32_t off = rd32(e), frames = rd32(e + 4);
        s[i].sfxid = e[8];
        if (e[9] && frames && off + (frames + 1) / 2 <= size) {
            s[i].adpcm = f + off;
            s[i].frames = frames;
            ok++;
        }
    }
    b->s = s;
    b->count = count;
    JUSTLOG("Sound bank %s: %d of %d samples", fname, ok, count);
    return true;
}

/* ---- the voices (SRAM: core 1 mixes them) ---- */
typedef struct {
    volatile uint8_t on;
    uint8_t repeat;
    uint8_t bank;
    uint8_t index;      /* ADPCM step index */
    const uint8_t *adpcm;
    uint32_t frames;
    uint32_t pos;       /* frames decoded */
    uint32_t frac;      /* 16-bit fraction between the last two */
    int32_t pred;       /* ADPCM predictor: the last frame decoded */
    int32_t prev;       /* the frame before it */
    uint32_t step;      /* 16.16 frames per output frame */
    uint32_t rate_pitch; /* the sample's rate, for SetSamplePitch */
    int32_t gl, gr;     /* 0..256 each */
    SoundEmitterID emit_id;
    SoundSmplTblID smptbl_id;
    SoundMilesID mss_id;
    SoundVolume volume;
    SoundPan pan;
} voice_t;

static voice_t voices[VOICES];
static SoundMilesID next_mss_id = 1;
static uint32_t plays, refused, mixes;
static SoundVolume master_volume = FULL_LOUDNESS;
static SoundVolume music_volume;
static bool installed;
static volatile bool hold, hold_ack;

static void set_gain(voice_t *v)
{
    int32_t vol = (int32_t)(v->volume * master_volume / FULL_LOUDNESS);
    if (vol > FULL_LOUDNESS)
        vol = FULL_LOUDNESS;
    int32_t pan = (int32_t)v->pan; /* 0 left .. 64 centre .. 127 right */
    if (pan < 0) pan = 0;
    if (pan > 128) pan = 128;
    v->gl = vol * (pan <= 64 ? 64 : 128 - pan) / 64;
    v->gr = vol * (pan >= 64 ? 64 : pan) / 64;
}

static void set_step(voice_t *v, SoundPitch pitch)
{
    if (pitch <= 0)
        pitch = NORMAL_PITCH;
    v->step = (uint32_t)(((uint64_t)v->rate_pitch * (uint64_t)pitch << 16) / ((uint64_t)NORMAL_PITCH * OUT_RATE));
}

/* core 1's mix of a chunk, and the chunk for frank_audio */
static int32_t mixbuf[MIX_CHUNK * 2];
static uint32_t outbuf[MIX_CHUNK];

/* ---- the music: core 0 fills the ring from the card, core 1 decodes it ---- */
#define MRING 65536u /* bytes = frames at 22050 Hz: 3 s */
#define MRING_MASK (MRING - 1)
#define FDM_HEAD 16

static uint8_t *mring;
static volatile uint32_t mw, mr;               /* bytes written (core 0), read (core 1) */
static volatile uint32_t mreset_at = UINT32_MAX; /* where the file starts again: a fresh ADPCM state */
static volatile bool mon, mon_seen, mpaused;
static int32_t mpred[2], mprev[2], midx[2];
static uint32_t mfrac;
static int32_t mgain;
static int mfd = -1;
static uint32_t mframes, mleft, munderruns;

static void music_gain(void)
{
    int32_t v = (int32_t)music_volume;
    if (v > FULL_LOUDNESS) v = FULL_LOUDNESS;
    if (v < 0) v = 0;
    mgain = v;
}

/* core 1: the music into the mix, a chunk (44.1 kHz) from half as many frames */
static void __not_in_flash_func(mix_music)(void)
{
    const bool on = mon;
    mon_seen = on;
    if (!on || mpaused)
        return;
    uint32_t r = mr, w = mw, frac = mfrac;
    int32_t pl = mpred[0], pr = mpred[1], ql = mprev[0], qr = mprev[1], il = midx[0], ir = midx[1];
    const int32_t g = mgain;
    for (int k = 0; k < MIX_CHUNK; k++) {
        int32_t f = (int32_t)(frac >> 1);
        mixbuf[2 * k] += (ql + (((pl - ql) * f) >> 15)) * g;
        mixbuf[2 * k + 1] += (qr + (((pr - qr) * f) >> 15)) * g;
        frac += 0x8000; /* 22050 / 44100 */
        if (frac < 0x10000)
            continue;
        frac -= 0x10000;
        if (r == w) { /* the card is late: hold the last frame */
            munderruns++;
            continue;
        }
        if (r == mreset_at)
            pl = pr = il = ir = 0;
        unsigned byte = mring[r & MRING_MASK];
        r++;
        for (int ch = 0; ch < 2; ch++) {
            unsigned code = ch ? byte >> 4 : byte & 0xF;
            int32_t *pred = ch ? &pr : &pl, *idx = ch ? &ir : &il, *prev = ch ? &qr : &ql;
            int32_t st = kfx_adpcm_steps[*idx];
            int32_t delta = st >> 3;
            if (code & 4) delta += st;
            if (code & 2) delta += st >> 1;
            if (code & 1) delta += st >> 2;
            *prev = *pred;
            int32_t p = *pred + ((code & 8) ? -delta : delta);
            *pred = p > 32767 ? 32767 : p < -32768 ? -32768 : p;
            int32_t i = *idx + kfx_adpcm_index[code];
            *idx = i < 0 ? 0 : i > 88 ? 88 : i;
        }
    }
    mpred[0] = pl; mpred[1] = pr; mprev[0] = ql; mprev[1] = qr; midx[0] = il; midx[1] = ir;
    mfrac = frac;
    mr = r;
}

/* core 0: the music off; waits until core 1 has let go of it */
static void music_off(void)
{
    mon = false;
    __dmb();
    uint32_t t0 = time_us_32();
    while (mon_seen && installed && !hold && time_us_32() - t0 < 5000)
        tight_loop_contents();
    if (mfd >= 0) {
        close(mfd);
        mfd = -1;
    }
}

/* core 0: up to BLOCKS 2 KB reads from the card into the ring */
static void music_fill(int blocks)
{
    if (mfd < 0 || !mring)
        return;
    for (int n = 0; n < blocks; n++) {
        uint32_t used = mw - mr;
        uint32_t room = MRING - used;
        if (room < 2048)
            return;
        if (mleft == 0) { /* the end: again from the start */
            if (lseek(mfd, FDM_HEAD, SEEK_SET) != FDM_HEAD)
                return;
            mleft = mframes;
            mreset_at = mw;
        }
        uint32_t at = mw & MRING_MASK, len = 2048 - (at & 2047);
        if (len > mleft)
            len = mleft;
        int got = read(mfd, mring + at, len);
        if (got <= 0) {
            WARNLOG("Music: read failed");
            music_off();
            return;
        }
        mleft -= (uint32_t)got;
        __dmb();
        mw = mw + (uint32_t)got;
    }
}

/* core 0, every frame (and every game turn): the ring topped up from the
 * card, 8 KB at most a call (0.4 s of music) */
void kfx_music_poll(void)
{
    music_fill(4);
}

static TbBool music_start(const char *fname)
{
    music_off();
    if (!installed)
        return false;
    if (!mring && !(mring = frank_psram_malloc(MRING))) {
        WARNLOG("Music: no memory for its buffer");
        return false;
    }
    int fd = open(fname, O_RDONLY);
    if (fd < 0) {
        WARNLOG("No music: no %s (tools/extract_music.py)", fname);
        return false;
    }
    uint8_t h[FDM_HEAD];
    if (read(fd, h, FDM_HEAD) != FDM_HEAD || memcmp(h, "FDKM", 4) || rd32(h + 4) != 22050 || h[12] != 2) {
        WARNLOG("Music: %s is not a music file of tools/extract_music.py", fname);
        close(fd);
        return false;
    }
    mfd = fd;
    mframes = mleft = rd32(h + 8);
    mw = mr = 0;
    mreset_at = UINT32_MAX;
    mpred[0] = mpred[1] = mprev[0] = mprev[1] = midx[0] = midx[1] = 0;
    mfrac = 0;
    music_gain();
    music_fill(MRING / 2048); /* all of it: the game starts a level's track while it still loads */
    __dmb();
    mon = true;
    JUSTLOG("Playing %s", fname);
    return true;
}

/* ---- a film's sound (kfx_movie.cpp): 16-bit PCM, core 0 writes, core 1 mixes ---- */
#define PRING 16384u /* stereo frames: 0.7 s at 22050 Hz */
static uint32_t *pring;                /* L | R << 16 */
static volatile uint32_t pw, pr;       /* frames written (core 0), read (core 1) */
static volatile bool pon;
static uint32_t pstep, pfrac;          /* the rate against 44.1 kHz, 16.16 */
static int32_t pprev_l, pprev_r, pcur_l, pcur_r;

void kfx_pcm_start(uint32_t rate)
{
    pon = false;
    __dmb();
    if (!pring && !(pring = frank_psram_malloc(PRING * 4)))
        return;
    pw = pr = 0;
    pfrac = 0;
    pprev_l = pprev_r = pcur_l = pcur_r = 0;
    pstep = (uint32_t)(((uint64_t)rate << 16) / OUT_RATE);
    __dmb();
    pon = installed;
}

uint32_t kfx_pcm_room(void) { return pring ? PRING - (pw - pr) : 0; }
uint32_t kfx_pcm_buffered(void) { return pw - pr; }

/* FRAMES of CHANNELS (1 or 2) samples; what does not fit is dropped */
void kfx_pcm_write(const int16_t *pcm, uint32_t frames, int channels)
{
    if (!pon)
        return;
    uint32_t room = kfx_pcm_room();
    if (frames > room)
        frames = room;
    uint32_t w = pw;
    for (uint32_t i = 0; i < frames; i++, w++) {
        int16_t l = pcm[i * channels], r = channels > 1 ? pcm[i * channels + 1] : l;
        pring[w & (PRING - 1)] = (uint16_t)l | (uint32_t)(uint16_t)r << 16;
    }
    __dmb();
    pw = w;
}

void kfx_pcm_stop(void)
{
    pon = false;
    __dmb();
    uint32_t t0 = time_us_32(); /* core 1 out of the ring before it is used again */
    while (installed && !hold && time_us_32() - t0 < 5000 && frank_audio_free() < 2048 - MIX_CHUNK)
        tight_loop_contents();
}

static void __not_in_flash_func(mix_pcm)(void)
{
    if (!pon)
        return;
    uint32_t r = pr, w = pw, frac = pfrac, step = pstep;
    int32_t pl = pprev_l, prr = pprev_r, cl = pcur_l, cr = pcur_r;
    const int32_t g = (int32_t)master_volume / 2;
    for (int k = 0; k < MIX_CHUNK; k++) {
        int32_t f = (int32_t)(frac >> 1);
        mixbuf[2 * k] += (pl + (((cl - pl) * f) >> 15)) * g;
        mixbuf[2 * k + 1] += (prr + (((cr - prr) * f) >> 15)) * g;
        frac += step;
        while (frac >= 0x10000) {
            frac -= 0x10000;
            if (r == w)
                break; /* nothing yet: the last frame held */
            uint32_t v = pring[r & (PRING - 1)];
            r++;
            pl = cl;
            prr = cr;
            cl = (int16_t)(v & 0xFFFF);
            cr = (int16_t)(v >> 16);
        }
    }
    pprev_l = pl; pprev_r = prr; pcur_l = cl; pcur_r = cr;
    pfrac = frac;
    pr = r;
}

/* core 1: one chunk mixed into frank_audio's ring when it has room */

void __not_in_flash_func(kfx_audio_poll)(void)
{
    const bool held = hold;
    hold_ack = held;
    if (!installed || held) /* held: no flash, no PSRAM; the ring runs dry to silence */
        return;
    while (frank_audio_free() >= MIX_CHUNK) {
        mixes++;
        for (int k = 0; k < MIX_CHUNK * 2; k++)
            mixbuf[k] = 0;
        {
            for (int i = 0; i < VOICES; i++) {
                voice_t *v = &voices[i];
                if (!v->on)
                    continue;
                const uint8_t *adpcm = v->adpcm;
                uint32_t pos = v->pos, frac = v->frac, step = v->step, frames = v->frames;
                int32_t pred = v->pred, prev = v->prev, index = v->index;
                int32_t gl = v->gl, gr = v->gr;
                for (int k = 0; k < MIX_CHUNK; k++) {
                    /* the output between the last two frames decoded */
                    int32_t s = prev + (((pred - prev) * (int32_t)(frac >> 1)) >> 15);
                    mixbuf[2 * k] += s * gl;
                    mixbuf[2 * k + 1] += s * gr;
                    frac += step;
                    while (frac >= 0x10000) { /* the next frame */
                        frac -= 0x10000;
                        if (pos >= frames) {
                            if (!v->repeat) {
                                v->on = 0;
                                break;
                            }
                            pos = 0;
                            pred = 0;
                            index = 0;
                        }
                        unsigned code = (adpcm[pos >> 1] >> ((pos & 1) * 4)) & 0xF;
                        int32_t st = kfx_adpcm_steps[index];
                        int32_t delta = st >> 3;
                        if (code & 4) delta += st;
                        if (code & 2) delta += st >> 1;
                        if (code & 1) delta += st >> 2;
                        prev = pred;
                        pred += (code & 8) ? -delta : delta;
                        if (pred > 32767) pred = 32767;
                        if (pred < -32768) pred = -32768;
                        index += kfx_adpcm_index[code];
                        if (index < 0) index = 0;
                        if (index > 88) index = 88;
                        pos++;
                    }
                    if (!v->on)
                        break;
                }
                v->pos = pos;
                v->frac = frac;
                v->pred = pred;
                v->prev = prev;
                v->index = (uint8_t)index;
            }
        }
        mix_music();
        mix_pcm();
        for (int k = 0; k < MIX_CHUNK; k++) {
            int32_t l = mixbuf[2 * k] >> 8, r = mixbuf[2 * k + 1] >> 8;
            if (l > 32767) l = 32767;
            if (l < -32768) l = -32768;
            if (r > 32767) r = 32767;
            if (r < -32768) r = -32768;
            outbuf[k] = (uint16_t)l | (uint32_t)(uint16_t)r << 16;
        }
        frank_audio_write(outbuf, MIX_CHUNK);
    }
}

void kfx_audio_hold(bool on)
{
    hold = on;
    if (!on || !installed)
        return;
    uint32_t t0 = time_us_32();
    while (!hold_ack && time_us_32() - t0 < 2000)
        tight_loop_contents();
}

/* ---- the output: HDMI or the board's I2S DAC (kfx_settings.c) ---- */
static bool out_i2s;

bool kfx_audio_has_i2s(void) { return frank_audio_available(FRANK_AUDIO_I2S); }
bool kfx_audio_output_i2s(void) { return out_i2s; }

/* before the sound starts: the output it starts on; after: switched now */
void kfx_audio_set_output(bool i2s)
{
    if (i2s && !kfx_audio_has_i2s())
        i2s = false;
    if (i2s == out_i2s)
        return;
    out_i2s = i2s;
    if (!installed)
        return;
    kfx_audio_hold(true); /* the mixer off frank_audio's ring meanwhile */
    if (frank_audio_switch(i2s ? FRANK_AUDIO_I2S : FRANK_AUDIO_HDMI, OUT_RATE) < 0)
        frank_audio_switch(FRANK_AUDIO_HDMI, OUT_RATE);
    kfx_audio_hold(false);
    printf("sound: on %s\n", frank_audio_name());
}

/* ---- bflib_sndlib.h ---- */
TbBool InitAudio(const struct SoundSettings *settings)
{
    (void)settings;
    if (SoundDisabled)
        return false;
    if (installed)
        return true;
    if (frank_audio_init(out_i2s ? FRANK_AUDIO_I2S : FRANK_AUDIO_HDMI, OUT_RATE) < 0 &&
        frank_audio_init(FRANK_AUDIO_HDMI, OUT_RATE) < 0) {
        WARNLOG("No sound output on this board");
        SoundDisabled = true;
        return false;
    }
    char fname[256];
    snprintf(fname, sizeof(fname), "%s", prepare_file_path(FGrp_LrgSound, "sound.dat"));
    if (!load_bank(&banks[0], fname)) {
        WARNLOG("No sound: no converted bank for %s (tools/convert_sound.py)", fname);
        SoundDisabled = true;
        return false;
    }
    const char *spc = prepare_file_fmtpath(FGrp_LrgSound, "speech_%s.dat", get_language_lwrstr(install_info.lang_id));
    if (!LbFileExists(spc))
        spc = prepare_file_path(FGrp_LrgSound, "speech.dat");
    if (!LbFileExists(spc))
        spc = prepare_file_fmtpath(FGrp_LrgSound, "speech_%s.dat", get_language_lwrstr(1));
    snprintf(fname, sizeof(fname), "%s", spc);
    if (!load_bank(&banks[1], fname))
        WARNLOG("No speech: cannot load %s", fname);
    __dmb();
    installed = true;
    return true;
}

/* "snd test N": sample N of the effects looped on its own emitter (0: stop) */
void kfx_sound_test(int n)
{
    static SoundMilesID id;
    stop_sample(9999, 0, 0);
    for (int i = 0; i < VOICES; i++)
        if (voices[i].emit_id == 9999) {
            voices[i].on = 0;
            voices[i].emit_id = 0;
        }
    if (n > 0) {
        id = play_sample(9999, (SoundSmplTblID)n, FULL_LOUDNESS, 64, NORMAL_PITCH, -1, 3, 0);
        printf("sound test: sample %d -> %ld (%lu frames)\n", n, (long)id,
               n < banks[0].count ? (unsigned long)banks[0].s[n].frames : 0UL);
    }
}

/* "snd music N": track N (2..7) as the game plays it; 0 stops it */
void kfx_music_test(int track)
{
    play_music_track(track);
}

void kfx_sound_report(void)
{
    int on = 0;
    for (int i = 0; i < VOICES; i++)
        on += voices[i].on;
    printf("sound: installed %d, disabled %d, master %ld, %lu played, %lu refused, %d voices on, %lu chunks mixed, "
           "ring free %u, consumed %lu\n", (int)installed, (int)SoundDisabled, (long)master_volume,
           (unsigned long)plays, (unsigned long)refused, on, (unsigned long)mixes, frank_audio_free(),
           (unsigned long)frank_audio_consumed());
    printf("sound: settings sound %d mentor %d music %d, max distance %ld\n", (int)settings.sound_volume,
           (int)settings.mentor_volume, (int)settings.music_volume, (long)MaxSoundDistance);
    printf("music: track %d, on %d, paused %d, volume %ld, buffered %lu of %u, played %lu, %lu late frames\n",
           (int)game.music_track, (int)mon, (int)mpaused, (long)music_volume, (unsigned long)(mw - mr), MRING,
           (unsigned long)mr, (unsigned long)munderruns);
}

void FreeAudio(void)
{
    StopAllSamples();
}

TbBool GetSoundInstalled(void) { return installed; }

void *GetSoundDriver(void)
{
    static int dummy;
    return &dummy;
}

int InitialiseSDLAudio(void) { return 0; }
void ShutDownSDLAudio(void) {}

/* per tick: the same sample once at most (as upstream) */
#define TICK_KEYS 32
static uint32_t tick_keys[TICK_KEYS];
static int tick_nkeys;

void MonitorStreamedSoundTrack(void)
{
    kfx_music_poll();
    for (int i = 0; i < VOICES; i++)
        if (!voices[i].on)
            voices[i].emit_id = 0;
    tick_nkeys = 0;
}

void SetSoundMasterVolume(SoundVolume volume)
{
    master_volume = volume;
    for (int i = 0; i < VOICES; i++)
        set_gain(&voices[i]);
}

SoundVolume GetCurrentSoundMasterVolume(void) { return master_volume; }

void StopAllSamples(void)
{
    for (int i = 0; i < VOICES; i++) {
        voices[i].on = 0;
        voices[i].emit_id = 0;
    }
}

TbBool IsSamplePlaying(SoundMilesID mss_id)
{
    for (int i = 0; i < VOICES; i++)
        if (voices[i].mss_id == mss_id)
            return voices[i].on;
    return false;
}

int Mix_Playing(int channel)
{
    (void)channel; /* the streamed speech channel: nothing streams yet */
    return 0;
}

void SetSampleVolume(SoundEmitterID emit_id, SoundSmplTblID smptbl_id, SoundVolume volume)
{
    for (int i = 0; i < VOICES; i++) {
        voice_t *v = &voices[i];
        if (v->emit_id == emit_id && v->smptbl_id == smptbl_id) {
            v->volume = volume;
            set_gain(v);
        }
    }
}

void SetSamplePan(SoundEmitterID emit_id, SoundSmplTblID smptbl_id, SoundPan pan)
{
    for (int i = 0; i < VOICES; i++) {
        voice_t *v = &voices[i];
        if (v->emit_id == emit_id && v->smptbl_id == smptbl_id) {
            v->pan = pan;
            set_gain(v);
        }
    }
}

void SetSamplePitch(SoundEmitterID emit_id, SoundSmplTblID smptbl_id, SoundPitch pitch)
{
    for (int i = 0; i < VOICES; i++) {
        voice_t *v = &voices[i];
        if (v->emit_id == emit_id && v->smptbl_id == smptbl_id)
            set_step(v, pitch);
    }
}

SoundMilesID play_sample(SoundEmitterID emit_id, SoundSmplTblID smptbl_id, SoundVolume volume, SoundPan pan,
                         SoundPitch pitch, char repeats, unsigned char ctype, SoundBankID bank_id)
{
    (void)ctype;
    if (!installed || emit_id <= 0 || bank_id > 1 || smptbl_id <= 0) {
        refused++;
        return 0;
    }
    const bank_t *b = &banks[bank_id];
    if (smptbl_id >= b->count || !b->s[smptbl_id].adpcm)
        return 0;
    uint32_t key = (uint32_t)bank_id << 16 | (uint16_t)smptbl_id;
    for (int i = 0; i < tick_nkeys; i++)
        if (tick_keys[i] == key)
            return 0;
    if (tick_nkeys < TICK_KEYS)
        tick_keys[tick_nkeys++] = key;
    for (int i = 0; i < VOICES; i++) {
        voice_t *v = &voices[i];
        if (v->on || v->emit_id != 0)
            continue;
        const sample_t *s = &b->s[smptbl_id];
        v->adpcm = s->adpcm;
        v->frames = s->frames;
        v->bank = bank_id;
        v->pos = 0;
        v->frac = 0;
        v->pred = 0;
        v->prev = 0;
        v->index = 0;
        v->repeat = repeats == -1;
        v->rate_pitch = KFX_SND_RATE;
        set_step(v, pitch);
        v->volume = volume;
        v->pan = pan;
        set_gain(v);
        v->emit_id = emit_id;
        v->smptbl_id = smptbl_id;
        v->mss_id = next_mss_id++;
        if (next_mss_id <= 0)
            next_mss_id = 1;
        __dmb();
        v->on = 1;
        plays++;
        return v->mss_id;
    }
    return 0;
}

void stop_sample(SoundEmitterID emit_id, SoundSmplTblID smptbl_id, SoundBankID bank_id)
{
    for (int i = 0; i < VOICES; i++) {
        voice_t *v = &voices[i];
        if (v->emit_id == emit_id && v->smptbl_id == smptbl_id && v->bank == bank_id) {
            v->on = 0;
            v->emit_id = 0;
            v->smptbl_id = 0;
        }
    }
}

SoundSFXID get_sample_sfxid(SoundSmplTblID smptbl_id, SoundBankID bank_id)
{
    if (bank_id > 1 || smptbl_id < 0 || smptbl_id >= banks[bank_id].count)
        return 0;
    return banks[bank_id].s[smptbl_id].sfxid;
}

TbBool play_streamed_sample(const char *fname, SoundVolume volume) { (void)fname; (void)volume; return false; }
void stop_streamed_samples(void) {}
void set_streamed_sample_volume(SoundVolume volume) { (void)volume; }

/* ---- the music ---- */
void set_music_volume(SoundVolume volume)
{
    music_volume = volume;
    music_gain();
}

TbBool play_music(const char *fname)
{
    if (strcmp(game.music_fname, fname) == 0 && mon)
        return true;
    game.music_track = -1;
    snprintf(game.music_fname, sizeof(game.music_fname), "%s", fname);
    /* a mod's own music (OGG, MP3): not on the board */
    music_off();
    WARNLOG("Music: cannot play %s on the board", fname);
    return false;
}

TbBool play_music_track(int track)
{
    if (track == game.music_track && mon) {
        mpaused = false;
        return true;
    }
    game.music_track = track;
    memset(game.music_fname, 0, sizeof(game.music_fname));
    if (track == 0) {
        stop_music();
        return true;
    }
    char fname[256];
    snprintf(fname, sizeof(fname), "%s", prepare_file_fmtpath(FGrp_Music, "keeper%02d.fdm", track));
    mpaused = false;
    return music_start(fname);
}

void pause_music(void) { mpaused = true; }

/* a film (kfx_movie.cpp): the music held meanwhile, then as it was */
void kfx_music_pause(bool on)
{
    static bool was;
    if (on) {
        was = mpaused;
        mpaused = true;
    } else {
        mpaused = was;
    }
}
void resume_music(void) { mpaused = false; }

void stop_music(void)
{
    music_off();
    mpaused = false;
    game.music_track = 0;
    memset(game.music_fname, 0, sizeof(game.music_fname));
}

void toggle_bbking_mode(void) {}
