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

#ifndef FRAME_HPP
#define FRAME_HPP

/* Ticks and pictures over time. Debug builds count both and show them once per second in the title of the window and
 * once per turn in ai_log.txt. The figures come from the clock, so no rule of the game may use them. Release builds
 * compile every hook to nothing.
 */

#if !defined(NDEBUG)

/* Starts the figures of a turn anew, as a new or loaded game begins.
 */
void Frame_StartGame();

/* Counts a tick. The first one of a turn writes the figures of the turn before.
 */
void Frame_CountTick();

/* Stand around the call that hands a picture to the display, count the picture and measure how long the call was held.
 */
void Frame_BeginPresent();
void Frame_EndPresent();

#else

inline void Frame_StartGame() {}
inline void Frame_CountTick() {}
inline void Frame_BeginPresent() {}
inline void Frame_EndPresent() {}

#endif /* !defined(NDEBUG) */

#endif /* FRAME_HPP */
