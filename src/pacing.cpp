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

#include "pacing.hpp"

#include <algorithm>

void TickSchedule::Restart(const uint64_t now) { m_next_tick = now + Period; }

void TickSchedule::BeginRound(const uint64_t now) {
    if (!m_is_asked) {
        m_next_tick = std::max(m_next_tick, now);
    }

    m_is_asked = false;
}

bool TickSchedule::IsTickDue(const uint64_t now) {
    const bool result = now >= m_next_tick;

    m_is_asked = true;

    if (result) {
        if (now - m_next_tick > LongestDelay) {
            m_next_tick = now - LongestDelay;
        }

        m_next_tick += Period;
    }

    return result;
}
