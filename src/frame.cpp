/* Copyright (c) 2026 M.A.X. Port Team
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

#include "frame.hpp"

#include <SDL3/SDL.h>

#include <algorithm>

#include "pacing.hpp"

#if !defined(NDEBUG)
#include <cstdint>
#include <format>
#include <string>

#include "ailog.hpp"
#include "game_manager.hpp"
#include "svga.h"
#endif /* !defined(NDEBUG) */

static TickSchedule Frame_TickSchedule;
static PictureSchedule Frame_PictureSchedule{0};
static uint64_t Frame_PictureStart;
static uint64_t Frame_PresentStart;
static bool Frame_IsRestSkipped;

#if !defined(NDEBUG)

/* What was counted since a moment, all times in nanoseconds.
 */
struct Frame_Figures {
    uint64_t start;
    uint32_t ticks;
    uint32_t pictures;
    uint64_t present_time;
    uint64_t longest_present;
};

static Frame_Figures Frame_Second;
static Frame_Figures Frame_Turn;
static int32_t Frame_TurnNumber;
static std::string Frame_WindowTitle;

static double Frame_GetSeconds(const Frame_Figures& figures, const uint64_t now) {
    return static_cast<double>(now - figures.start) / SDL_NS_PER_SECOND;
}

static std::string Frame_Describe(const Frame_Figures& figures, const uint64_t now) {
    const double seconds = Frame_GetSeconds(figures, now);

    return std::format(
        "{:.1f} ticks and {:.1f} pictures per second, {:.1f} ms per second in present calls, the longest {:.1f} ms",
        figures.ticks / seconds, figures.pictures / seconds,
        static_cast<double>(figures.present_time) / SDL_NS_PER_MS / seconds,
        static_cast<double>(figures.longest_present) / SDL_NS_PER_MS);
}

static void Frame_CountPicture(Frame_Figures& figures, const uint64_t present_time) {
    ++figures.pictures;
    figures.present_time += present_time;
    figures.longest_present = std::max(figures.longest_present, present_time);
}

static void Frame_ShowInTitle(const uint64_t now) {
    SDL_Window* const window = Svga_GetWindow();

    if (Frame_WindowTitle.empty()) {
        Frame_WindowTitle = SDL_GetWindowTitle(window);
    }

    SDL_SetWindowTitle(window, std::format("{} - {}", Frame_WindowTitle, Frame_Describe(Frame_Second, now)).c_str());
}

void Frame_StartGame() { Frame_TurnNumber = 0; }

void Frame_CountTick() {
    const uint64_t now = SDL_GetTicksNS();

    if (Frame_TurnNumber != GameManager_TurnCounter) {
        if (Frame_TurnNumber > 0) {
            AILOG(log, "Frames of turn {}: {:.1f} s, {}.", Frame_TurnNumber, Frame_GetSeconds(Frame_Turn, now),
                  Frame_Describe(Frame_Turn, now));
        }

        Frame_TurnNumber = GameManager_TurnCounter;
        Frame_Turn = {};
        Frame_Turn.start = now;
    }

    ++Frame_Second.ticks;
    ++Frame_Turn.ticks;
}

#endif /* !defined(NDEBUG) */

void Frame_BeginRound() {
    const uint64_t now = SDL_GetTicksNS();
    const uint64_t next_work = std::min(Frame_TickSchedule.GetNextTick(), Frame_PictureSchedule.GetNextPicture());

    if (next_work > now && !Frame_IsRestSkipped) {
        SDL_DelayNS(std::min<uint64_t>(next_work - now, SDL_NS_PER_MS));
    }

    Frame_IsRestSkipped = false;
    Frame_TickSchedule.BeginRound(SDL_GetTicksNS());
}

void Frame_SkipRest() { Frame_IsRestSkipped = true; }

bool Frame_IsTickDue() { return Frame_TickSchedule.IsTickDue(SDL_GetTicksNS()); }

void Frame_RestartTicks() { Frame_TickSchedule.Restart(SDL_GetTicksNS()); }

void Frame_StartPictures(const float rate) {
    Frame_PictureSchedule = PictureSchedule(static_cast<uint64_t>(SDL_NS_PER_SECOND / rate));
}

bool Frame_BeginPicture() {
    Frame_PictureStart = SDL_GetTicksNS();

    return Frame_PictureSchedule.IsPictureDue(Frame_PictureStart);
}

void Frame_SkipPicture() { Frame_PictureSchedule.SkipPicture(Frame_PictureStart); }

void Frame_BeginPresent() { Frame_PresentStart = SDL_GetTicksNS(); }

void Frame_EndPresent() {
    const uint64_t now = SDL_GetTicksNS();

    Frame_PictureSchedule.AddPicture(Frame_PictureStart, Frame_PresentStart, now);

#if !defined(NDEBUG)
    Frame_CountPicture(Frame_Second, now - Frame_PresentStart);
    Frame_CountPicture(Frame_Turn, now - Frame_PresentStart);

    if (now - Frame_Second.start >= SDL_NS_PER_SECOND) {
        Frame_ShowInTitle(now);

        Frame_Second = {};
        Frame_Second.start = now;
    }
#endif /* !defined(NDEBUG) */
}
