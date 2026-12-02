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

#ifndef TASKMOVEHOME_HPP
#define TASKMOVEHOME_HPP

#include "accessmap.hpp"
#include "task.hpp"

class TaskAttackReserve;
class TaskDefenseReserve;
struct RallyPoint;

class TaskMoveHome : public Task {
    enum { RALLY_NONE, RALLY_STAY, RALLY_MOVE };

    static constexpr int32_t RallyWindow{12};
    static constexpr int32_t RallyStayDistance{3};

    SmartPointer<UnitInfo> unit;

    static void MoveFinishedCallback(Task* task, UnitInfo* unit, char result);

    TaskDefenseReserve* GetDefenseReserve();
    TaskAttackReserve* GetAttackReserve();
    void PopulateTeamZones(AccessMap& map);
    void PopulateAreaZones(AccessMap& map, TaskDefenseReserve& reserve, int32_t area);
    void PopulateDefenses(AccessMap& map, ResourceID unit_type);
    void PopulateOccupiedSites(AccessMap& map, SmartList<UnitInfo>* units);
    void ClearOccupiedSites(AccessMap& map);
    bool FindPost(AccessMap& reachable, TaskDefenseReserve& reserve, int32_t area, Point& destination);
    bool IsInsideOwnBase(Point site) const;
    void FillSafeCells(AccessMap& map);
    bool FindRallySite(const RallyPoint& rally, AccessMap& free_cells, AccessMap& reachable, bool is_inside,
                       Point& destination);
    int32_t MoveToRally(TaskAttackReserve& reserve);
    bool MoveToBase();

public:
    TaskMoveHome(UnitInfo* unit, Task* task);
    ~TaskMoveHome();

    std::string WriteStatusLog() const;
    uint8_t GetType() const;
    void Init();
    void EndTurn();
    bool Execute(UnitInfo& unit);
    void RemoveSelf();
    void RemoveUnit(UnitInfo& unit);
};

#endif /* TASKMOVEHOME_HPP */
