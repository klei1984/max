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

#ifndef SPOTTEDUNIT_HPP
#define SPOTTEDUNIT_HPP

#include "unitinfo.hpp"

class SpottedUnit : public SmartObject {
    enum : uint8_t {
        OBSERVED_IDLE = 0x01,
        OBSERVED_DISABLED = 0x02,
        OBSERVED_BUILDING = 0x04,
        OBSERVED_AREA = 0x08,
    };

    SmartPointer<UnitInfo> unit;
    SmartPointer<Task> task;
    SmartPointer<UnitValues> observed_values;
    uint16_t team;
    Point last_position;
    bool visible_to_team;
    uint16_t last_seen_turn{0};
    uint16_t observed_hits{0};
    uint16_t observed_speed{0};
    uint8_t observed_ammo{0};
    uint8_t observed_shots{0};
    uint8_t observed_flags{0};
    uint8_t observed_disabled_turns{0};
    ResourceID unit_type{INVALID_ID};
    uint16_t unit_team{0};
    uint32_t unit_id{UnitInfo::NO_ID};

    void TakeSnapshot();
    void TakeFullStrengthSnapshot(UnitValues* values);
    int32_t GetTurnsSinceSeen() const;

public:
    SpottedUnit(UnitInfo* unit, uint16_t team);
    SpottedUnit(UnitInfo* attacker, uint16_t team, Point center);
    SpottedUnit(SmartFileReader& file);
    ~SpottedUnit();

    void FileLoad(SmartFileReader& file);
    void FileSave(SmartFileWriter& file);

    Task* GetTask() const;
    void SetTask(Task* task);

    Point GetLastPosition() const;
    int32_t GetLastPositionX() const;
    int32_t GetLastPositionY() const;
    void GetLastBounds(Rect* bounds) const;
    void UpdatePosition();
    void SetVisible(bool visible);
    void DropUnit();
    bool IsArea() const;
    int32_t GetAreaRadius() const;
    bool IsWithinArea(Point site) const;
    void MoveArea(Point center);
    static Point GetAreaCenter(UnitInfo* attacker, Point site);

    UnitInfo* GetUnit() const;
    UnitInfo* GetVisibleUnit() const;
    bool IsVisible() const;

    ResourceID GetUnitType() const;
    uint16_t GetUnitTeam() const;
    uint32_t GetUnitFlags() const;
    uint32_t GetUnitId() const;
    bool IsStealthy() const;
    int32_t GetNormalRateBuildCost() const;

    int32_t GetLastSeenTurn() const;
    int32_t GetHits() const;
    int32_t GetAmmo() const;
    int32_t GetShots() const;
    int32_t GetSpeed() const;
    bool IsIdle() const;
    bool IsDisabled() const;
    bool IsBuilding() const;
    int32_t GetTurnsFreeToMove() const;
    UnitValues* GetValues() const;
    int32_t GetAttackRange() const;

    uint16_t GetTeam() const;
};

#endif /* SPOTTEDUNIT_HPP */
