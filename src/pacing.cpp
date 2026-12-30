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

uint64_t TickSchedule::GetNextTick() const { return m_is_asked ? m_next_tick : UINT64_MAX; }

PictureSchedule::PictureSchedule(const uint64_t shortest_interval)
    : m_shortest_interval(shortest_interval), m_interval(shortest_interval) {
    m_gaps.fill(shortest_interval);
}

bool PictureSchedule::IsPictureDue(const uint64_t now) const { return now >= m_next_picture; }

uint64_t PictureSchedule::GetNextPicture() const { return m_next_picture; }

/* Pictures come early as long as one of the last calls was held, otherwise one that starts late does not move the
 * schedule. Now and then a picture comes at the shortest interval, so that a limit which is gone gets noticed.
 */
void PictureSchedule::AddPicture(const uint64_t start, const uint64_t call_start, const uint64_t call_end) {
    const uint64_t gap = call_end - m_last_call_end;
    const bool is_late = start - std::max(m_next_picture, m_last_call_end) > HeadStart;
    const uint64_t delay = start - m_next_picture;

    m_last_call_end = call_end;
    m_gaps[m_gap_index] = gap;
    m_gap_index = (m_gap_index + 1) % m_gaps.size();

    if (call_end - call_start > (is_late ? HeldLateCall : HeldCall)) {
        m_interval = *std::min_element(m_gaps.begin(), m_gaps.end());
        m_early_pictures = m_gaps.size();

    } else {
        m_interval = std::min(m_interval, gap);
        m_early_pictures -= m_early_pictures > 0 ? 1 : 0;
    }

    m_interval = std::max(m_interval, m_shortest_interval);

    if (m_early_pictures > 0) {
        m_next_picture = call_end + m_interval - (call_start - start) - HeadStart;

    } else {
        m_next_picture = start + m_interval - (delay < m_interval ? delay : 0);
    }

    if (call_end >= m_next_probe) {
        m_next_probe = call_end + ProbePeriod;
        m_next_picture = std::min(m_next_picture, start + m_shortest_interval);
    }
}

void PictureSchedule::SkipPicture(const uint64_t now) { m_next_picture = now + m_shortest_interval; }
