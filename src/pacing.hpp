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

#include <cstdint>

/* The schedule of the ticks. It reads no clock, the caller gives the time in nanoseconds.
 *
 * A tick that starts late does not move the schedule, so the ticks after it make the lost time up, but of a long stop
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
};

#endif /* PACING_HPP */
