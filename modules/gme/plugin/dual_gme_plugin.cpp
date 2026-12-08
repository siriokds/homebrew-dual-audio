// Adattatore: espone Game_Music_Emu (libgme, libreria stock di Homebrew, LGPL, YM2612 "Nuked"
// LGPL di serie) dietro l'ABI dual_audio_plugin.h. Suona le musiche di console: NES (nsf, nsfe),
// Super Nintendo (spc), Mega Drive (gym), Game Boy (gbs), PC Engine (hes), MSX (kss),
// ZX Spectrum e Amstrad (ay). Provata l'8/12/2026 (Dual Rust, docs/audio-estensioni-prova.md § 4c).
//
// Due cose in piu' di libgme:
// - i GYM compressi ("packed"): libgme li rifiuta ("Packed GYM file not supported"); qui si
//   scompattano in memoria con zlib (testa di 428 byte, campo "packed" = dimensione originale,
//   poi il flusso zlib) e si passano a libgme col campo a zero;
// - HES e KSS dichiarano 256 tracce possibili, molte mute (spesso la 0): senza una lista .m3u
//   accanto al file, si parte dalla prima traccia che suona.
// libgme rende a qualsiasi frequenza scelta all'apertura: si apre a preferred_rate_hz.

#define DUAL_AUDIO_PLUGIN_BUILDING
#include "dual_audio_plugin.h"

#include <gme/gme.h>
#include <zlib.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

// ── Misure ───────────────────────────────────────────────────────────────────

static const int kFadeMs = 8000;            // dissolvenza in fondo a un brano senza fine
static const int kProbeMs = 3000;           // quanto si ascolta una traccia HES/KSS per dire se suona
static const int kProbeTracks = 32;         // quante tracce si provano al massimo
static const int kSilent = 64;              // sotto questo picco (su 32767) e' silenzio
static const size_t kGymHeader = 428;       // la testa di un GYM con "GYMX"
static const uint32_t kGymMaxUnpacked = 64u << 20; // tetto alla dimensione scompattata

// ── Stato per istanza ────────────────────────────────────────────────────────

struct gme_plugin_state_t {
    Music_Emu* emu {nullptr};
    int rate {0};
    int playing {0};
    int num_subsongs {1};
    int current_subsong {0};
    bool has_m3u {false};
    char base[256] {};
    char title[256] {};
    char line1[256] {};
    char line2[256] {};
    char line3[64] {};
    char last_error[256] {};

    ~gme_plugin_state_t() { if (emu) gme_delete(emu); }
};

static char g_create_error[256] = "";

static const char* const kExtensions[] = {
    "nsf", "nsfe", "spc", "gym", "ay", "gbs", "hes", "kss",
    nullptr
};

// ── Aiuti ────────────────────────────────────────────────────────────────────

static uint32_t le32(const unsigned char* p) {
    return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}

// Un GYM compresso diventa uno normale; ogni altro file resta com'e'. false = compresso ma rotto.
static bool unpack_gym(std::vector<unsigned char>& data, char* err, size_t err_len) {
    if (data.size() <= kGymHeader || memcmp(data.data(), "GYMX", 4) != 0) return true;
    const uint32_t unpacked = le32(&data[kGymHeader - 4]);
    if (unpacked == 0) return true;
    if (unpacked > kGymMaxUnpacked) {
        snprintf(err, err_len, "packed GYM too large: %u bytes", unpacked);
        return false;
    }
    std::vector<unsigned char> out(kGymHeader + unpacked);
    memcpy(out.data(), data.data(), kGymHeader - 4);
    memset(&out[kGymHeader - 4], 0, 4);
    uLongf len = unpacked;
    const int z = uncompress(&out[kGymHeader], &len, &data[kGymHeader], uLong(data.size() - kGymHeader));
    if (z != Z_OK) {
        snprintf(err, err_len, "packed GYM: zlib error %d", z);
        return false;
    }
    out.resize(kGymHeader + len);
    data.swap(out);
    return true;
}

static bool track_sounds(Music_Emu* emu, int track, int rate) {
    if (gme_start_track(emu, track)) return false;
    std::vector<short> buf(size_t(rate) * 2 * kProbeMs / 1000);
    if (gme_play(emu, int(buf.size()), buf.data())) return false;
    for (short x : buf) if (x > kSilent || x < -kSilent) return true;
    return false;
}

static void copy_str(char* dst, size_t len, const char* src) {
    snprintf(dst, len, "%s", src ? src : "");
}

// Titolo, righe e durata della traccia corrente; e la fine (dissolvenza) se il brano non ne ha.
static void fill_meta(gme_plugin_state_t* s, dual_song_meta_t* out_meta) {
    gme_info_t* info = nullptr;
    int play_ms = 0;
    bool known = false; // durata vera del brano (finisce da se'), non una stima
    s->title[0] = s->line1[0] = s->line2[0] = s->line3[0] = '\0';
    if (!gme_track_info(s->emu, &info, s->current_subsong) && info) {
        if (info->song && *info->song) copy_str(s->title, sizeof(s->title), info->song);
        else if (info->game && *info->game) copy_str(s->title, sizeof(s->title), info->game);
        if (info->system && *info->system)
            snprintf(s->line1, sizeof(s->line1), "Format: %s", info->system);
        if (info->game && *info->game && strcmp(info->game, s->title) != 0)
            snprintf(s->line2, sizeof(s->line2), "Game: %s", info->game);
        else if (info->author && *info->author)
            snprintf(s->line2, sizeof(s->line2), "Author: %s", info->author);
        play_ms = info->play_length; // la durata vera, o intro + 2 giri, o 150 s
        known = info->length > 0;
        gme_free_info(info);
    }
    if (!s->title[0]) copy_str(s->title, sizeof(s->title), s->base);
    // Un brano con la sua durata finisce li'; uno che gira all'infinito sfuma dopo la stima.
    const int fade = known ? 0 : kFadeMs;
    if (play_ms > 0) {
        if (fade) gme_set_fade_msecs(s->emu, play_ms, fade);
        const int total = (play_ms + fade) / 1000;
        snprintf(s->line3, sizeof(s->line3), "%d:%02d", total / 60, total % 60);
    }
    if (s->num_subsongs > 1) {
        char sub[32];
        snprintf(sub, sizeof(sub), "%s%d subsongs", s->line3[0] ? " \xc2\xb7 " : "", s->num_subsongs);
        strncat(s->line3, sub, sizeof(s->line3) - strlen(s->line3) - 1);
    }
    out_meta->title           = s->title;
    out_meta->line1           = s->line1;
    out_meta->line2           = s->line2;
    out_meta->line3           = s->line3;
    out_meta->duration_s      = play_ms > 0 ? (play_ms + fade) / 1000.0 : 0.0;
    out_meta->num_subsongs    = s->num_subsongs;
    out_meta->current_subsong = s->current_subsong;
}

// ── ops ──────────────────────────────────────────────────────────────────────

static void* DUAL_AUDIO_PLUGIN_ABI gme_p_create(int preferred_rate_hz) {
    auto s = std::make_unique<gme_plugin_state_t>();
    s->rate = preferred_rate_hz > 0 ? preferred_rate_hz : 44100;
    return s.release();
}

static void DUAL_AUDIO_PLUGIN_ABI gme_p_destroy(void* self) {
    delete static_cast<gme_plugin_state_t*>(self);
}

static const char* DUAL_AUDIO_PLUGIN_ABI gme_p_last_error(void* self) {
    auto* s = static_cast<gme_plugin_state_t*>(self);
    return s ? s->last_error : g_create_error;
}

static int DUAL_AUDIO_PLUGIN_ABI gme_p_can_handle(void* self, const char* path) {
    (void)self;
    const char* dot = strrchr(path, '.');
    if (!dot || !dot[1]) return 0;
    for (const char* const* ext = kExtensions; *ext; ext++) {
        const char* a = dot + 1;
        const char* b = *ext;
        while (*a && *b) {
            char ca = (*a >= 'A' && *a <= 'Z') ? char(*a + 32) : *a;
            if (ca != *b) break;
            a++; b++;
        }
        if (!*a && !*b) return 1;
    }
    return 0;
}

static int DUAL_AUDIO_PLUGIN_ABI gme_p_load(void* self, const char* path, dual_song_meta_t* out_meta) {
    auto* s = static_cast<gme_plugin_state_t*>(self);
    if (s->emu) { gme_delete(s->emu); s->emu = nullptr; }
    s->playing = 0;

    std::ifstream file(path, std::ios::binary);
    if (!file.is_open()) {
        snprintf(s->last_error, sizeof(s->last_error), "cannot open: %s", path);
        return 0;
    }
    std::vector<unsigned char> data((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    if (!unpack_gym(data, s->last_error, sizeof(s->last_error))) return 0;

    if (gme_err_t err = gme_open_data(data.data(), long(data.size()), &s->emu, s->rate)) {
        snprintf(s->last_error, sizeof(s->last_error), "gme_open_data() rejected %s: %s", path, err);
        s->emu = nullptr;
        return 0;
    }

    const char* b = strrchr(path, '/');
    copy_str(s->base, sizeof(s->base), b ? b + 1 : path);

    // La lista .m3u accanto al file (stesso nome), se c'e': tracce, nomi e durate.
    std::string m3u(path);
    const size_t dot = m3u.find_last_of('.');
    if (dot != std::string::npos) m3u.resize(dot);
    s->has_m3u = !gme_load_m3u(s->emu, (m3u + ".m3u").c_str());

    s->num_subsongs = std::max(1, gme_track_count(s->emu));
    s->current_subsong = 0;
    const gme_type_t type = gme_type(s->emu);
    if (!s->has_m3u && (type == gme_hes_type || type == gme_kss_type)) {
        const int last = std::min(s->num_subsongs, kProbeTracks);
        for (int t = 0; t < last; t++)
            if (track_sounds(s->emu, t, s->rate)) { s->current_subsong = t; break; }
    }

    if (gme_err_t err = gme_start_track(s->emu, s->current_subsong)) {
        snprintf(s->last_error, sizeof(s->last_error), "gme_start_track() failed: %s", err);
        return 0;
    }
    s->playing = 1;
    fill_meta(s, out_meta);
    return 1;
}

static void DUAL_AUDIO_PLUGIN_ABI gme_p_pause(void* self)  { (void)self; }
static void DUAL_AUDIO_PLUGIN_ABI gme_p_resume(void* self) { (void)self; }
static void DUAL_AUDIO_PLUGIN_ABI gme_p_stop(void* self) {
    static_cast<gme_plugin_state_t*>(self)->playing = 0;
}

static int DUAL_AUDIO_PLUGIN_ABI gme_p_sample_rate(void* self) {
    return static_cast<gme_plugin_state_t*>(self)->rate;
}

static int DUAL_AUDIO_PLUGIN_ABI gme_p_render(void* self, int16_t* out, int frames) {
    auto* s = static_cast<gme_plugin_state_t*>(self);
    if (!s->playing || !s->emu) return 0;
    if (gme_track_ended(s->emu)) { s->playing = 0; return 0; }
    if (gme_err_t err = gme_play(s->emu, frames * 2, out)) {
        snprintf(s->last_error, sizeof(s->last_error), "gme_play() failed: %s", err);
        s->playing = 0;
        return -1;
    }
    return frames;
}

static int DUAL_AUDIO_PLUGIN_ABI gme_p_is_playing(void* self) {
    return static_cast<gme_plugin_state_t*>(self)->playing;
}
static int DUAL_AUDIO_PLUGIN_ABI gme_p_is_paused(void* self) { (void)self; return 0; }

static void DUAL_AUDIO_PLUGIN_ABI gme_p_set_volume(void* self, int pct) { (void)self; (void)pct; }
static int DUAL_AUDIO_PLUGIN_ABI gme_p_get_volume(void* self) { (void)self; return 100; }

static void DUAL_AUDIO_PLUGIN_ABI gme_p_set_subsong(void* self, int idx_0based, dual_song_meta_t* out_meta) {
    auto* s = static_cast<gme_plugin_state_t*>(self);
    if (!s->emu) return;
    idx_0based = std::clamp(idx_0based, 0, s->num_subsongs - 1);
    if (gme_start_track(s->emu, idx_0based)) return;
    s->current_subsong = idx_0based;
    s->playing = 1;
    fill_meta(s, out_meta);
}

static double DUAL_AUDIO_PLUGIN_ABI gme_p_get_position_seconds(void* self) {
    auto* s = static_cast<gme_plugin_state_t*>(self);
    return s->emu ? gme_tell(s->emu) / 1000.0 : 0.0;
}

static int  DUAL_AUDIO_PLUGIN_ABI gme_p_can_seek(void* self) { (void)self; return 0; }
static void DUAL_AUDIO_PLUGIN_ABI gme_p_seek_seconds(void* self, double seconds) { (void)self; (void)seconds; }

// ── Descrittore statico ──────────────────────────────────────────────────────

static const dual_audio_plugin_t kPlugin = {
    /* info */ {
        DUAL_AUDIO_PLUGIN_TYPE_GENERATOR,
        DUAL_AUDIO_PLUGIN_API_VMAJOR,
        DUAL_AUDIO_PLUGIN_API_VMINOR,
        0, 6, // libgme 0.6.x (stock Homebrew)
        "gme",
        "Game_Music_Emu",
        "Console music: NES, SNES, Mega Drive, Game Boy, PC Engine, MSX, ZX Spectrum",
        "Game_Music_Emu (libgme)\n"
        "Copyright (C) 2003-2009 Shay Green and contributors\n"
        "GNU Lesser General Public License v2.1-or-later\n"
        "https://github.com/libgme/game-music-emu",
        "https://github.com/siriokds/homebrew-dual-audio",
        kExtensions,
        nullptr, // config_dialog
        0.0f,    // fade_in_seconds: il default
        nullptr, // extended_params
    },
    /* ops */ {
        gme_p_create, gme_p_destroy, gme_p_last_error, gme_p_can_handle,
        gme_p_load, gme_p_pause, gme_p_resume, gme_p_stop,
        gme_p_sample_rate, gme_p_render,
        gme_p_is_playing, gme_p_is_paused,
        gme_p_set_volume, gme_p_get_volume,
        nullptr, // set_option: nessuna opzione
        gme_p_set_subsong, gme_p_get_position_seconds,
        gme_p_can_seek, gme_p_seek_seconds,
    },
};

extern "C" DUAL_AUDIO_PLUGIN_EXPORT const dual_audio_plugin_t* DUAL_AUDIO_PLUGIN_ABI
dual_audio_plugin_load(void) {
    return &kPlugin;
}
