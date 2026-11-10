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

#ifndef KILL_LOG_HPP
#define KILL_LOG_HPP

/* Kill log of debug builds, written into the AI log at each shot that destroys a unit: the victim with its tasks, the
 * shooter and whether the victim's team knew it, and for a computer victim the damage its team predicted at its cell.
 * Release builds compile the hook to nothing.
 */

#if !defined(NDEBUG)

#include <cstdint>

class UnitInfo;

void KillLog_Log(UnitInfo* victim, UnitInfo* shooter, int32_t damage);

#define KILL_LOG(victim, shooter, damage) KillLog_Log(victim, shooter, damage)

#else

#define KILL_LOG(victim, shooter, damage)

#endif /* !defined(NDEBUG) */

#endif /* KILL_LOG_HPP */
