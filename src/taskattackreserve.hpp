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

#ifndef TASKATTACKRESERVE_HPP
#define TASKATTACKRESERVE_HPP

#include <map>
#include <vector>

#include "task.hpp"

/* Where idle members wait for the next attack: on the line from the own base circle nearest an enemy base circle
 * toward it, just outside the own base. The share is the part of the reserve's value that the enemy base's value asks
 * for, and held is the value of the members sent there.
 */
struct RallyPoint {
    Point home;
    int32_t home_radius;
    Point enemy;
    uint16_t enemy_team;
    int32_t enemy_value;
    Point ideal;
    int32_t length;
    int32_t along;
    int32_t share;
    int32_t held;
};

class TaskAttackReserve : public Task {
    /* The enemy base whose rally point a member was sent to, and the member's value.
     */
    struct RallyMember {
        Point enemy;
        uint16_t enemy_team;
        int32_t value;
    };

    static constexpr int32_t RallyMargin{3};
    static constexpr int32_t FinishPercent{75};

    SmartList<UnitInfo> units;
    Point site;
    int32_t total_worth;
    std::vector<RallyPoint> rallies;
    std::map<uint32_t, RallyMember> rally_members;
    uint32_t rally_version{UINT32_MAX};
    int32_t finish_turn{-1};

    static void MoveFinishedCallback(Task* task, UnitInfo* unit, char result);
    bool ChaseAttacker(UnitInfo* unit);
    int32_t GetValue();
    void UpdateRallies();
    int32_t FindRally(Point enemy, uint16_t enemy_team) const;
    void FinishWeakTeams();

public:
    TaskAttackReserve(uint16_t team, Point site);
    ~TaskAttackReserve();

    void GetRallyOrder(UnitInfo& unit, std::vector<int32_t>& order);
    const RallyPoint& GetRally(int32_t index) const;
    void JoinRally(UnitInfo& unit, int32_t index);
    void LeaveRally(UnitInfo& unit);

    bool IsUnitUsable(UnitInfo& unit);
    std::string WriteStatusLog() const;
    uint8_t GetType() const;
    void AddUnit(UnitInfo& unit);
    void BeginTurn();
    void ChildComplete(Task* task);
    void EndTurn();
    bool Execute(UnitInfo& unit);
    void RemoveSelf();
    void RemoveUnit(UnitInfo& unit);
};

#endif /* TASKATTACKRESERVE_HPP */
