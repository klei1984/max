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

/* Ticks and pictures over time. The clock decides when a tick may start, never what it computes, so no rule of the game
 * may use a time or a figure of this module.
 */

/* Begins a round of a loop that waits for input. If neither a tick nor a picture is due the loop rests first, but for
 * no longer than a millisecond, because paths, network packets and the clocks of other loops cannot end the rest. The
 * time of a loop that runs no ticks is not made up.
 */
void Frame_BeginRound();

/* Lets the next round begin without a rest, for the debug mode without timer.
 */
void Frame_SkipRest();

/* Whether the next of the 24 ticks per second is due. A yes moves their schedule on, so a loop asks once per round.
 */
[[nodiscard]] bool Frame_IsTickDue();

/* Starts the schedule of the ticks anew, the next one is due a period from now.
 */
void Frame_RestartTicks();

/* Starts the schedule of the pictures, which follow each other no faster than at the given rate per second.
 */
void Frame_StartPictures(const float rate);

/* Whether it is time for the next picture, whose drawing then begins.
 */
[[nodiscard]] bool Frame_BeginPicture();

/* Leaves out the picture that was due, as nobody can see it.
 */
void Frame_SkipPicture();

/* Stand around the call that hands a picture to the display. A frame limiter or a forced vsync holds that call, and the
 * schedule of the pictures learns from the time that it takes.
 */
void Frame_BeginPresent();
void Frame_EndPresent();

/* Debug builds count ticks and pictures and show both once per second in the title of the window and once per turn in
 * ai_log.txt. Release builds compile these hooks to nothing.
 */

#if !defined(NDEBUG)

/* Starts the figures of a turn anew, as a new or loaded game begins.
 */
void Frame_StartGame();

/* Counts a tick. The first one of a turn writes the figures of the turn before.
 */
void Frame_CountTick();

#else

inline void Frame_StartGame() {}
inline void Frame_CountTick() {}

#endif /* !defined(NDEBUG) */

#endif /* FRAME_HPP */
