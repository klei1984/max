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

#include <gtest/gtest.h>

static constexpr uint64_t PacingTest_Millisecond{1'000'000};
static constexpr uint64_t PacingTest_Second{1'000'000'000};

/* The clock of the tests moves only when a test says so.
 */
class TickScheduleTest : public ::testing::Test {
protected:
    TickSchedule schedule;
    uint64_t now{5 * PacingTest_Second};

    void SetUp() override { schedule.Restart(now); }

    /* Runs a loop with rounds of a millisecond and returns the number of its ticks.
     */
    int32_t RunGame(const uint64_t duration) {
        const uint64_t end = now + duration;
        int32_t result = 0;

        while (now < end) {
            now += PacingTest_Millisecond;

            schedule.BeginRound(now);

            if (schedule.IsTickDue(now)) {
                ++result;
            }
        }

        return result;
    }

    /* Runs the loop of a menu that stops the game.
     */
    void RunMenu(const uint64_t duration) {
        const uint64_t end = now + duration;

        while (now < end) {
            now += PacingTest_Millisecond;

            schedule.BeginRound(now);
        }
    }

    /* The number of ticks that follow each other at this moment.
     */
    int32_t CountDueTicks() {
        int32_t result = 0;

        while (schedule.IsTickDue(now)) {
            schedule.BeginRound(now);

            ++result;
        }

        return result;
    }
};

TEST_F(TickScheduleTest, KeepsItsRate) {
    EXPECT_EQ(RunGame(PacingTest_Second), 24);
    EXPECT_EQ(RunGame(60 * PacingTest_Second), 60 * 24);
}

TEST_F(TickScheduleTest, WaitsForAPeriod) {
    now += TickSchedule::Period - 1;
    EXPECT_FALSE(schedule.IsTickDue(now));

    now += 1;
    EXPECT_TRUE(schedule.IsTickDue(now));
    EXPECT_FALSE(schedule.IsTickDue(now));
}

TEST_F(TickScheduleTest, MakesALateTickUp) {
    now += 2 * TickSchedule::Period + PacingTest_Millisecond;
    EXPECT_EQ(CountDueTicks(), 2);
}

TEST_F(TickScheduleTest, IsNotMovedByALateTick) {
    now += TickSchedule::Period + PacingTest_Millisecond;
    EXPECT_TRUE(schedule.IsTickDue(now));

    now += TickSchedule::Period - 2 * PacingTest_Millisecond;
    EXPECT_FALSE(schedule.IsTickDue(now));

    now += PacingTest_Millisecond;
    EXPECT_TRUE(schedule.IsTickDue(now));
}

/* After a stop the tick that is due follows at once, and with it the six ticks of the last quarter of a second.
 */
TEST_F(TickScheduleTest, MakesOnlyTheEndOfALongStopUp) {
    now += 10 * PacingTest_Second;

    EXPECT_EQ(CountDueTicks(), 1 + 6);
    EXPECT_EQ(RunGame(PacingTest_Second), 24);
}

TEST_F(TickScheduleTest, RestsInAMenu) {
    EXPECT_EQ(RunGame(PacingTest_Second), 24);

    RunMenu(10 * PacingTest_Second);
    EXPECT_EQ(CountDueTicks(), 1);
    EXPECT_EQ(RunGame(PacingTest_Second), 24);
}

/* The first round of a menu does not know yet that the menu runs no ticks, the last round leaves the schedule at rest.
 */
TEST_F(TickScheduleTest, GoesOnAfterAShortMenu) {
    for (int32_t i = 0; i < 100; ++i) {
        RunMenu(100 * PacingTest_Millisecond);

        EXPECT_LE(CountDueTicks(), 1);
    }
}
