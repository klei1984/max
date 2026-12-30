/* Copyright (c) 2022 M.A.X. Port Team
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#include "movie.hpp"

#include <SDL3/SDL.h>

#include <filesystem>
#include <memory>

#include "cursor.hpp"
#include "gnw.h"
#include "language.hpp"
#include "moviesubtitle.hpp"
#include "mvelib32.h"
#include "resource_manager.hpp"
#include "settings.hpp"
#include "sound_manager.hpp"
#include "window_manager.hpp"

// track list is determined by multiplexer of MVE container
enum MovieAudioTrack : int32_t { Track_English, Track_French, Track_German, Track_Italian, Track_Spanish };

/* The size of the English intro, which is the same movie in every release of the game. */
static constexpr std::uintmax_t MOVIE_ENGLISH_INTRO_SIZE{71325284};

/* The languages of the audio tracks. */
static const char* const movie_voices[] = {"en", "fr", "de", "it", "es"};

static void* mve_cb_alloc(size_t size);
static void mve_cb_free(void* p);
static int32_t mve_cb_read(FILE* handle, void* buf, size_t count);
static int32_t mve_cb_ctl(void);
static void movie_cb_show_frame(uint8_t* buffer, int32_t bufw, int32_t bufh, int32_t sx, int32_t sy, int32_t w,
                                int32_t h, int32_t dstx, int32_t dsty);
static void movie_draw_frame(void);
static void movie_cb_set_palette(uint8_t* p, int32_t start, int32_t count);
static void movie_init_palette(void);
static int32_t movie_get_track_for_language(void);
static int32_t movie_run(ResourceID resource_id, int32_t track = Track_English, ResourceID subtitle_id = INVALID_ID);

static uint32_t movie_sound_volume;

static uint8_t* gfx_buf;
static SDL_Rect movie_frame_bounds;
static std::unique_ptr<MovieSubtitle> movie_subtitle;
static int32_t movie_frame_index;

void* mve_cb_alloc(size_t size) { return SDL_malloc(size); }

void mve_cb_free(void* p) { SDL_free(p); }

int32_t mve_cb_read(FILE* handle, void* buf, size_t count) { return fread(buf, 1, count, handle); }

int32_t mve_cb_ctl(void) {
    int32_t input;
    int32_t result;

    input = get_input();

    if (input > 0 || (mouse_get_buttons() & (MOUSE_PRESS_LEFT | MOUSE_PRESS_RIGHT))) {
        result = 1;

    } else {
        result = 0;
    }

    return result;
}

void movie_cb_show_frame(uint8_t* buffer, int32_t bufw, int32_t bufh, int32_t sx, int32_t sy, int32_t w, int32_t h,
                         int32_t dstx, int32_t dsty) {
    const int32_t window_width = Svga_GetScreenWidth();
    const int32_t window_height = Svga_GetScreenHeight();

    const float scale_w = static_cast<float>(window_width) / bufw;
    const float scale_h = static_cast<float>(window_height) / bufh;
    const float scale = (scale_h >= scale_w) ? scale_w : scale_h;

    int32_t frame_width = scale * bufw;
    int32_t frame_height = scale * bufh;

    frame_width = std::min(frame_width, window_width);
    frame_height = std::min(frame_height, window_height);

    cscale(buffer, bufw, bufh, bufw, gfx_buf, frame_width, frame_height, window_width);

    movie_frame_bounds = {(window_width - frame_width) / 2, (window_height - frame_height) / 2, frame_width,
                          frame_height};
}

/* Draws the frame that the last step has brought, if any. New colors follow behind their frame, so it is drawn after
 * the step, and the captions go over the converted picture.
 */
void movie_draw_frame(void) {
    const SDL_Rect bounds = movie_frame_bounds;

    if (bounds.w > 0) {
        // Blit indexed surface to RGB surface
        Svga_BlitIndex8ToRGB(gfx_buf, Svga_GetScreenWidth(), Svga_GetScreenHeight(), 0, 0, bounds.w, bounds.h, bounds.x,
                             bounds.y);

        if (movie_subtitle && movie_subtitle->RenderSubtitle(bounds.w, bounds.h, movie_frame_index)) {
            // Overlay RGBA subtitle onto RGB surface, then finalize the full frame
            Svga_BlitRGBA(movie_subtitle->GetCacheBuffer(), movie_subtitle->GetCacheWidth(),
                          movie_subtitle->GetCacheHeight(), 0, 0, movie_subtitle->GetCopyWidth(),
                          movie_subtitle->GetCopyHeight(), bounds.x + movie_subtitle->GetDestX(),
                          bounds.y + movie_subtitle->GetDestY(), bounds.x, bounds.y, bounds.w, bounds.h);
        } else {
            // No subtitle - just finalize
            Svga_BlitFinalize(bounds.x, bounds.y, bounds.w, bounds.h);
        }

        movie_frame_bounds = {};
    }
}

void movie_cb_set_palette(uint8_t* p, int32_t start, int32_t count) {
    for (int32_t i = start; i < (start + count); i++) {
        SDL_Color color;

        color.r = p[PALETTE_STRIDE * i + 0] * 4;
        color.g = p[PALETTE_STRIDE * i + 1] * 4;
        color.b = p[PALETTE_STRIDE * i + 2] * 4;
        color.a = SDL_ALPHA_OPAQUE;

        Svga_SetPaletteColor(i, &color);
    }
}

static void movie_init_palette(void) {
    SDL_Color color;

    for (int32_t i = 0; i < PALETTE_SIZE; i++) {
        color.r = 0;
        color.g = 0;
        color.b = 0;
        color.a = SDL_ALPHA_OPAQUE;

        Svga_SetPaletteColor(i, &color);
    }

    color.r = 50;
    color.g = 50;
    color.b = 50;
    color.a = SDL_ALPHA_OPAQUE;

    Svga_SetPaletteColor(PALETTE_SIZE - 1, &color);
}

/* A movie can have English, French, German and Spanish audio tracks. The movies of the game CDs have only one voice, in
 * the first track. */
static int32_t movie_get_track_for_language(void) {
    const std::string language = Language_GetSubtag(ResourceManager_GetLanguages().GetLanguage());
    int32_t track;

    if (language == "fr") {
        track = Track_French;

    } else if (language == "de") {
        track = Track_German;

    } else if (language == "es") {
        track = Track_Spanish;

    } else {
        track = Track_English;
    }

    return track;
}

int32_t movie_run(ResourceID resource_id, int32_t track, ResourceID subtitle_id) {
    int32_t result;
    uint8_t* palette;

    ResourceManager_GetSoundManager().FreeMusic();

    WindowManager_ClearWindow();

    std::filesystem::path path;
    auto fp{ResourceManager_OpenFileResource(resource_id, ResourceType_GameData, "rb", &path)};

    if (fp) {
        const char* voice = movie_voices[track];

        palette = Color_GetSystemPalette();
        Cursor_SetCursor(CURSOR_HIDDEN);
        mouse_show();

        movie_frame_index = 0;

        MVE_memCallbacks(mve_cb_alloc, mve_cb_free);
        MVE_ioCallbacks(mve_cb_read);
        MVE_rmCallbacks(mve_cb_ctl);
        MVE_sfCallbacks(movie_cb_show_frame);

        movie_init_palette();
        MVE_palCallbacks(movie_cb_set_palette);

        movie_sound_volume = (32767 * ResourceManager_GetSettings()->GetNumericValue("movie_level")) / 100;

        if (ResourceManager_GetSettings()->GetNumericValue("disable_movie")) {
            movie_sound_volume = 0;
        }

        MVE_sndVolume(movie_sound_volume);

        const int32_t gfx_buf_size = Svga_GetScreenWidth() * Svga_GetScreenHeight();

        gfx_buf = (uint8_t*)SDL_malloc(Svga_GetScreenWidth() * Svga_GetScreenHeight());

        memset(gfx_buf, 0, gfx_buf_size);

        MVE_sfSVGA(Svga_GetScreenWidth(), Svga_GetScreenHeight(), Svga_GetScreenWidth(), 0, nullptr, 0, 0, nullptr, 0);

        if (!MVE_rmHasTrack(fp, track)) {
            std::error_code error;

            track = Track_English;

            if (std::filesystem::file_size(path, error) == MOVIE_ENGLISH_INTRO_SIZE) {
                voice = movie_voices[Track_English];
            }
        }

        if (subtitle_id != INVALID_ID) {
            movie_subtitle = std::make_unique<MovieSubtitle>();

            if (!movie_subtitle->LoadFromResource(subtitle_id, voice)) {
                movie_subtitle.reset();

                SDL_Log("movie_run: Failed to load subtitle resource %d.", subtitle_id);
            }
        }

        if (!MVE_rmPrepMovie(fp, -1, -1, track)) {
            int32_t aborted = 0;

            for (; (result = MVE_rmStepMovie()) == 0 && !aborted;) {
                movie_draw_frame();

                if (mve_cb_ctl()) {
                    aborted = 1;
                    result = 1;
                }

                ++movie_frame_index;
            }

            MVE_rmEndMovie();
        }

        SDL_free(gfx_buf);
        gfx_buf = NULL;
        movie_subtitle.reset();
        movie_frame_index = 0;
        movie_frame_bounds = {};

        MVE_ReleaseMem();

        Color_SetColorPalette(palette);
        fclose(fp);

        result = 0;

    } else {
        result = 1;
    }

    if (!result || result == 3) {
        win_reinit(Svga_Init);
        WindowManager_ClearWindow();

        result = 0;
    }

    return result;
}

int32_t Movie_PlayOemLogo(void) { return movie_run(LOGOFLIC, movie_get_track_for_language()); }

int32_t Movie_PlayIntro(void) {
    auto settings = ResourceManager_GetSettings();
    int32_t intro_movie = settings->GetNumericValue("intro_movie");

    if (intro_movie == 0) {
        return 0;
    }

    int32_t result = movie_run(INTROFLC, movie_get_track_for_language(), INTROSUB);

    if (intro_movie == 2) {
        settings->SetNumericValue("intro_movie", 0);
    }

    return result;
}

int32_t Movie_Play(ResourceID resource_id) { return movie_run(resource_id, 0); }
