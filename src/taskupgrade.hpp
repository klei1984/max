/* Copyright (c) 2022 M.A.X. Port Team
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

#ifndef TASKUPGRADE_HPP
#define TASKUPGRADE_HPP

#include "taskrepair.hpp"

class TaskUpgrade : public TaskRepair {
public:
    TaskUpgrade(UnitInfo* unit);
    ~TaskUpgrade();

    /* Whether the computers upgrade the unit when there is a chance to. That starts with the level Expert.
     */
    static bool IsDue(UnitInfo& unit);

    /* Sends a unit without other duties to the shop for an upgrade that is due, when it gets to one that can pay.
     */
    static bool Begin(UnitInfo* unit);

    std::string WriteStatusLog() const;
    uint8_t GetType() const;

    bool IsShopUsable(UnitInfo& shop);
    void SelectOperator();
    int32_t GetTurnsToComplete();
    bool IsInPerfectCondition();
    void CreateUnit();
};

#endif /* TASKUPGRADE_HPP */
