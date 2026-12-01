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

#ifndef TASKDEFENSERESERVE_HPP
#define TASKDEFENSERESERVE_HPP

#include <map>
#include <vector>

#include "defense_manager.hpp"

#define TASK_DEFENSE_MANAGER_COUNT 8

class TaskDefenseReserve : public Task {
    static constexpr int32_t GoalPercent{50};
    static constexpr int32_t RingDistance{2};
    static constexpr int32_t PostDistance{5};

    /* The team's 2x2 buildings and radars that lie close together: the enemy threats and own turrets assigned to
     * them, and what each defense manager needs and holds there.
     */
    struct DefenseArea {
        Point site;
        Point center;
        int32_t site_value;
        int32_t buildings;
        int32_t assets_land;
        int32_t assets_sea;
        int32_t threat_land;
        int32_t threat_sea;
        int32_t threat_air;
        int32_t threat_stealth_land;
        int32_t threat_stealth_sea;
        int32_t turrets_ground;
        int32_t turrets_air;
        int32_t needs[TASK_DEFENSE_MANAGER_COUNT];
        int32_t values[TASK_DEFENSE_MANAGER_COUNT];
        std::vector<Point> threat_sites;
    };

    /* The area that a mobile member defends, by the cell of its most valuable building, and the manager that holds
     * the member.
     */
    struct DefenseHome {
        Point site;
        int32_t area_index;
        int32_t manager;
    };

    SmartList<UnitInfo> units;
    Point site;
    DefenseManager managers[TASK_DEFENSE_MANAGER_COUNT];
    std::vector<DefenseArea> areas;
    std::map<uint32_t, DefenseHome> homes;
    std::vector<uint32_t> stationary_ids;
    std::vector<int32_t> stationary_scans;
    std::vector<int32_t> labels;
    std::vector<int32_t> distances;
    std::vector<int32_t> sight_margins;
    int32_t enemy_range{0};

    static bool IsAdjacentToWater(UnitInfo* unit);
    static void MoveFinishedCallback(Task* task, UnitInfo* unit, char result);
    static void PlanNeeds(DefenseArea& area);

    void SendHome(UnitInfo* unit);
    bool IsReleasable(UnitInfo& unit);
    int32_t FindHome(int32_t manager, UnitInfo& unit);
    void BuildAreas();
    void BuildSight();
    void UpdateAreas();
    void UpdateThreats();
    void UpdateMembers();

public:
    TaskDefenseReserve(uint16_t team, Point site);
    ~TaskDefenseReserve();

    int32_t GetHomeArea(UnitInfo& unit);
    bool IsInsideArea(int32_t area, Point cell) const;
    bool IsTurretRing(int32_t area, Point cell) const;
    uint8_t GetPostScore(int32_t area, Point cell) const;

    bool IsUnitUsable(UnitInfo& unit);
    std::string WriteStatusLog() const;
    uint8_t GetType() const;
    void AddUnit(UnitInfo& unit);
    void BeginTurn();
    void EndTurn();
    bool Execute(UnitInfo& unit);
    void RemoveSelf();
    void RemoveUnit(UnitInfo& unit);
};

#endif /* TASKDEFENSERESERVE_HPP */
