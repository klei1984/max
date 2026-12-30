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

#ifndef PACING_HPP
#define PACING_HPP

#include <array>
#include <cstddef>
#include <cstdint>

/* The schedules of the ticks and of the pictures. They read no clock, the caller gives the times in nanoseconds.
 */

/* A tick that starts late does not move the schedule, so the ticks after it make the lost time up, but of a long stop
 * only the last quarter of a second. The schedule rests while a loop runs no ticks, as in a menu that stops the game.
 */
class TickSchedule {
    uint64_t m_next_tick{0};
    bool m_is_asked{false};

public:
    static constexpr int32_t TicksPerSecond{24};
    static constexpr uint64_t Period{1'000'000'000 / TicksPerSecond};
    static constexpr uint64_t LongestDelay{250'000'000};

    /* Starts the schedule anew, the next tick is due a period from now.
     */
    void Restart(const uint64_t now);

    /* Begins a round of a loop. A loop that asked for no tick in its last round runs none, so its time is not made up.
     */
    void BeginRound(const uint64_t now);

    /* Whether a tick is due. A yes moves the schedule on, so a loop asks once per round.
     */
    [[nodiscard]] bool IsTickDue(const uint64_t now);

    /* When the next tick is due, the end of all time for a loop that runs no ticks.
     */
    [[nodiscard]] uint64_t GetNextTick() const;
};

/* A frame limiter or a forced vsync holds the call that hands a picture to the display until its next slot, and the
 * whole game waits with it. So the interval of the slots is learned from the gaps between the calls, and each call is
 * made right before its slot. A gap is never shorter than the interval, but it can be longer for other reasons, so only
 * a call that was held may lengthen what was learned. After a late start the gap is long in any case and a call can
 * take a few milliseconds by itself, so there it must have been held for longer.
 */
class PictureSchedule {
    std::array<uint64_t, 8> m_gaps;
    size_t m_gap_index{0};
    size_t m_early_pictures{0};
    uint64_t m_shortest_interval;
    uint64_t m_interval;
    uint64_t m_last_call_end{0};
    uint64_t m_next_picture{0};
    uint64_t m_next_probe{0};

public:
    static constexpr uint64_t HeldCall{1'000'000};
    static constexpr uint64_t HeldLateCall{5'000'000};
    static constexpr uint64_t HeadStart{1'500'000};
    static constexpr uint64_t ProbePeriod{2'000'000'000};

    /* The pictures follow each other no faster than at this interval, that of the display or of the player's limit.
     */
    explicit PictureSchedule(const uint64_t shortest_interval);

    [[nodiscard]] bool IsPictureDue(const uint64_t now) const;

    [[nodiscard]] uint64_t GetNextPicture() const;

    /* Takes in when the drawing of a picture and the call that handed it over began, and when that call returned.
     */
    void AddPicture(const uint64_t start, const uint64_t call_start, const uint64_t call_end);

    /* Leaves out the picture that was due.
     */
    void SkipPicture(const uint64_t now);
};

#endif /* PACING_HPP */
