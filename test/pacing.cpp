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

#include <algorithm>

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

/* Only a loop that runs ticks rests until the next one.
 */
TEST_F(TickScheduleTest, TellsTheNextTick) {
    const uint64_t start = now;

    RunGame(PacingTest_Millisecond);
    EXPECT_EQ(schedule.GetNextTick(), start + TickSchedule::Period);

    RunMenu(2 * PacingTest_Millisecond);
    EXPECT_EQ(schedule.GetNextTick(), UINT64_MAX);
}

/* A display that takes the next picture after a while only and holds each call that comes before, as a frame limiter
 * does.
 */
class PictureScheduleTest : public ::testing::Test {
protected:
    static constexpr uint64_t DrawingTime{PacingTest_Millisecond / 5};

    uint64_t round{PacingTest_Millisecond / 50};
    uint64_t now{5 * PacingTest_Second};
    uint64_t limit_interval{0};
    uint64_t next_slot{0};
    uint64_t held_time{0};
    uint64_t call_time{0};

    void SetLimit(const int32_t rate) { limit_interval = rate > 0 ? PacingTest_Second / rate : 0; }

    void ShowPicture(PictureSchedule& schedule) {
        const uint64_t start = now;
        const uint64_t call_start = start + DrawingTime;

        now = std::max(call_start, next_slot);
        next_slot = now + limit_interval;
        held_time += now - call_start;
        now += call_time;

        schedule.AddPicture(start, call_start, now);
    }

    /* Runs a loop whose ticks take some time, and returns the number of pictures per second.
     */
    double Run(PictureSchedule& schedule, const uint64_t duration, const uint64_t tick_time = 0) {
        const uint64_t start = now;
        uint64_t next_tick = now;
        int32_t pictures = 0;

        held_time = 0;

        while (now < start + duration) {
            if (now >= next_tick) {
                next_tick += TickSchedule::Period;
                now += tick_time;
            }

            if (schedule.IsPictureDue(now)) {
                ShowPicture(schedule);

                ++pictures;
            }

            now += round;
        }

        return static_cast<double>(pictures) * PacingTest_Second / duration;
    }
};

TEST_F(PictureScheduleTest, KeepsTheRateOfTheDisplay) {
    for (const int32_t rate : {24, 60, 144, 240}) {
        PictureSchedule schedule(PacingTest_Second / rate);

        EXPECT_NEAR(Run(schedule, 10 * PacingTest_Second), rate, rate * 0.01);
    }
}

/* A loop that rests for a millisecond sees most pictures late.
 */
TEST_F(PictureScheduleTest, IsNotMovedByALatePicture) {
    round = PacingTest_Millisecond;

    for (const int32_t rate : {24, 60, 144}) {
        PictureSchedule schedule(PacingTest_Second / rate);

        EXPECT_NEAR(Run(schedule, 10 * PacingTest_Second), rate, rate * 0.01);
    }
}

/* Under a limit the calls come right before their slots, so nearly all of the time is left for the game.
 */
TEST_F(PictureScheduleTest, FollowsALimit) {
    for (const int32_t rate : {24, 30, 40, 50, 60, 100}) {
        PictureSchedule schedule(PacingTest_Second / 144);

        SetLimit(rate);
        Run(schedule, PacingTest_Second);

        const double picture_rate = Run(schedule, 10 * PacingTest_Second);

        EXPECT_NEAR(picture_rate, rate, rate * 0.01);
        EXPECT_LT(held_time / 10, picture_rate * PictureSchedule::HeadStart + 30 * PacingTest_Millisecond) << rate;
    }
}

TEST_F(PictureScheduleTest, NoticesThatALimitIsGone) {
    PictureSchedule schedule(PacingTest_Second / 60);

    SetLimit(30);
    EXPECT_LT(Run(schedule, 5 * PacingTest_Second), 32);

    SetLimit(0);
    Run(schedule, PictureSchedule::ProbePeriod);
    EXPECT_NEAR(Run(schedule, 10 * PacingTest_Second), 60, 1);
}

/* A long tick delays a picture, but the interval of the next pictures stays.
 */
TEST_F(PictureScheduleTest, LearnsNothingFromTicks) {
    for (const int32_t limit : {0, 50}) {
        PictureSchedule schedule(PacingTest_Second / 60);
        const int32_t rate = limit > 0 ? limit : 60;

        SetLimit(limit);
        EXPECT_NEAR(Run(schedule, 5 * PacingTest_Second), rate, 1);
        EXPECT_LT(Run(schedule, 5 * PacingTest_Second, 30 * PacingTest_Millisecond), rate);
        EXPECT_NEAR(Run(schedule, 5 * PacingTest_Second), rate, 1);
    }
}

TEST_F(PictureScheduleTest, SkipsAPicture) {
    PictureSchedule schedule(PacingTest_Second / 60);

    EXPECT_TRUE(schedule.IsPictureDue(now));

    schedule.SkipPicture(now);
    EXPECT_FALSE(schedule.IsPictureDue(now));
    EXPECT_EQ(schedule.GetNextPicture(), now + PacingTest_Second / 60);
}

/* A loop with slow steps shows each of them. The gaps are long, but the calls only took a while by themselves.
 */
TEST_F(PictureScheduleTest, LearnsNothingFromSlowSteps) {
    call_time = 7 * PacingTest_Millisecond / 5;

    for (const int32_t rate : {60, 144}) {
        PictureSchedule schedule(PacingTest_Second / rate);

        EXPECT_NEAR(Run(schedule, PacingTest_Second), rate, rate * 0.05);

        for (int32_t i = 0; i < 10; ++i) {
            now += PacingTest_Second / 24;

            ASSERT_TRUE(schedule.IsPictureDue(now));
            ShowPicture(schedule);
        }

        EXPECT_NEAR(Run(schedule, PacingTest_Second), rate, rate * 0.05);
    }
}

TEST_F(PictureScheduleTest, GoesOnAfterALongStop) {
    PictureSchedule schedule(PacingTest_Second / 60);

    SetLimit(30);
    Run(schedule, 2 * PacingTest_Second);

    now += 10 * PacingTest_Second;
    EXPECT_NEAR(Run(schedule, PacingTest_Second), 30, 1);
}
