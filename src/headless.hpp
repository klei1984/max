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

#ifndef HEADLESS_HPP
#define HEADLESS_HPP

/* Hidden games of debug builds. The command line max-port --headless <folder> plays a game of computers without a
 * window, a sound or a box, writes its figures into headless.txt in the folder and ends with an exit code. Release
 * builds do not know the option. Only the start, the boxes, the sound, the assertions and the end of a turn may ask
 * whether a game is hidden, never a rule of the game.
 */

#include <cstdint>
#include <cstdlib>
#include <string_view>

#if !defined(NDEBUG)

/* Reads the command line. Without the option the game starts as always, a mistake in it ends the program.
 */
void Headless_Start(int argc, char* argv[]);

/* Whether the game is hidden, safe on any thread.
 */
[[nodiscard]] bool Headless_IsActive() noexcept;

/* Puts the folder of the game in the place of the player's own and copies the settings and the save that it lacks.
 */
void Headless_PrepareFolder();

/* Sets the settings of the command line.
 */
void Headless_ApplySettings();

/* Writes down what a box would tell the player.
 */
void Headless_ReportMessage(std::string_view message);

/* Plays the game and ends the program.
 */
void Headless_Play();

/* The seed of the game, or the given one for a game that is not hidden.
 */
[[nodiscard]] uint32_t Headless_GetSeed(uint32_t seed);

/* Writes the figures of the turn that ends. The result tells whether the game is over.
 */
[[nodiscard]] bool Headless_FinishTurn(int32_t turn);

/* The exit code of the program: how a hidden game ended, or success.
 */
[[nodiscard]] int Headless_GetExitCode();

#else

inline void Headless_Start(int /* argc */, char* /* argv */[]) {}
[[nodiscard]] constexpr bool Headless_IsActive() noexcept { return false; }
inline void Headless_PrepareFolder() {}
inline void Headless_ApplySettings() {}
inline void Headless_ReportMessage(std::string_view /* message */) {}
inline void Headless_Play() {}
[[nodiscard]] constexpr uint32_t Headless_GetSeed(uint32_t seed) { return seed; }
[[nodiscard]] constexpr bool Headless_FinishTurn(int32_t /* turn */) { return false; }
[[nodiscard]] constexpr int Headless_GetExitCode() { return EXIT_SUCCESS; }

#endif /* !defined(NDEBUG) */

#endif /* HEADLESS_HPP */
