/* Copyright (c) 2021 M.A.X. Port Team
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

#ifndef UNITINFO_HPP
#define UNITINFO_HPP

#include <optional>
#include <vector>

#include "button.hpp"
#include "complex.hpp"
#include "order_gate.hpp"
#include "paths.hpp"
#include "point.hpp"
#include "smartlist.hpp"
#include "smartobjectarray.hpp"
#include "task.hpp"
#include "unitvalues.hpp"

#define UNITINFO_MAX_POPUP_BUTTON_COUNT 10

class NetPacket;
struct MessageUnit;

struct PopupButtons {
    uint8_t popup_count;
    uint8_t position[UNITINFO_MAX_POPUP_BUTTON_COUNT];
    uint8_t key_code[UNITINFO_MAX_POPUP_BUTTON_COUNT];
    const char* caption[UNITINFO_MAX_POPUP_BUTTON_COUNT];
    bool state[UNITINFO_MAX_POPUP_BUTTON_COUNT];
    ButtonFunc r_func[UNITINFO_MAX_POPUP_BUTTON_COUNT];
    Button* buttons[UNITINFO_MAX_POPUP_BUTTON_COUNT];
    uint16_t ulx;
    uint16_t uly;
    uint16_t width;
    uint16_t height;
};

class UnitInfoGroup;

/* Whether a unit with the flags joins a complex: connectors, buildings and standalone units, but no ground cover.
 */
[[nodiscard]] constexpr bool UnitInfo_IsComplexMemberType(uint32_t flags) noexcept {
    return (flags & (CONNECTOR_UNIT | BUILDING | STANDALONE)) && !(flags & GROUND_COVER);
}

class UnitInfo : public FileObject {
private:
    Complex* CreateComplex(uint16_t team);
    static struct ImageMultiFrameHeader* GetSpriteFrame(struct ImageMultiHeader* sprite, uint16_t image_index);
    static void UpdateSpriteFrameBounds(Rect* bounds, int32_t x, int32_t y, struct ImageMultiHeader* sprite,
                                        uint16_t image_index);
    void DrawSpriteTurretFrame(uint16_t turret_image_index);
    void GainExperience(int32_t experience);
    void Build();
    UnitInfo* GetConnectedBuilding(uint32_t connector);
    void AttachComplex(Complex* complex);
    void TestConnections();
    UnitInfo* GetFirstUntestedConnection();
    void AttackAreaTargets(int32_t grid_x, int32_t grid_y, uint16_t firing_team, bool is_credited);
    void RadarPing();
    void UpgradeInt();
    static void CalcRomanDigit(char* text, const size_t size, int32_t value, const char* digit1, const char* digit2,
                               const char* digit3);
    void Regenerate();
    void StepMoveUnit(Point position);
    void PrepareConstructionSite(ResourceID unit_type);
    void RenderShadow(Point point, int32_t image_id, Rect* bounds);
    void RenderSprite(Point point, int32_t image_base, Rect* bounds);
    int32_t GetTargetUnitAngle();
    void UpdateInfoDisplay();
    void ClearInTransitFlag();
    void UpdatePowerUse(int32_t factor);

    static const uint8_t ExpResearchTopics[];

    SmartPointer<UnitInfo> parent_unit;
    char* name;
    Unit::SfxType sound;
    ResourceID unit_type;
    UnitOrderType orders;
    UnitOrderStateType state;
    // what the unit is beside what it does, the STATUS_ bits
    uint8_t status_bits;

public:
    // an order that waits beneath the current one, with the partners and the cells of its order
    struct OrderEntry {
        UnitOrderType order;
        UnitOrderStateType state;
        SmartPointer<UnitInfo> parent;
        SmartPointer<UnitInfo> enemy;
        Point move_to;
        Point fire_on;
    };

    /* the partners, the cells and the way of a new order, the fields that it leaves out keep their values; a request
     * carries them itself, as an order that the request ends first brings back those of the order beneath
     */
    struct OrderContext {
        std::optional<UnitInfo*> parent;
        std::optional<UnitInfo*> enemy;
        std::optional<Point> move_to;
        std::optional<Point> fire_on;
        std::optional<UnitPath*> path;
    };

    // deeper stacks are pushes without their pops, the order model needs four entries at most
    static constexpr uint32_t ORDER_STACK_DEPTH_LIMIT = 8;

private:
    // the orders beneath the current one, the next one last
    std::vector<OrderEntry> order_stack;

public:
    static constexpr uint32_t AI_STATE_NO_RETREAT = 0x00000001;
    static constexpr uint32_t AI_STATE_TARGET_COOLDOWN_MASK = 0x000000FE;
    static constexpr uint32_t AI_STATE_MOVE_FINISHED_REMINDER = 0x00000100;
    static constexpr uint32_t AI_STATE_RETREAT_REMINDER = 0x00000200;
    static constexpr uint32_t AI_STATE_NO_RIDE = 0x00000400;

    static constexpr uint8_t STATUS_SENTRY = 0x01;
    static constexpr uint8_t STATUS_POWER = 0x02;
    static constexpr uint8_t STATUS_DISABLED = 0x04;
    static constexpr uint8_t STATUS_BUILD_STOPPED = 0x08;
    static constexpr uint8_t STATUS_BUILD_STARVED = 0x10;

    // id of units that are not in the unit hash
    static constexpr uint32_t NO_ID = UINT32_MAX;

    // a unit that an area attack reaches, with the distance of its cell nearest to the impact
    struct AreaTarget {
        SmartPointer<UnitInfo> unit;
        int32_t distance;
    };

    /**
     * The default constructor is only usable in special use cases.
     */
    UnitInfo();

    /**
     * Construct a particular unit type for a given team.
     *
     * \param unit_type one of the ResourceID enum values below UNIT_END
     * \param team unit one of the PlayerTeamType enum values
     * \param id unique unit id, NO_ID for units that are not in the unit hash
     * \param angle one of the UnitAngle enum values
     */
    UnitInfo(ResourceID unit_type, uint16_t team, uint32_t id, uint8_t angle = 0);

    /** Copy constructor. */
    UnitInfo(const UnitInfo& other);

    /** Destructor. */
    ~UnitInfo();

    /**
     * Get UTF-8 encoded null terminated name of unit without mark segment.
     *
     * \param text a plain char* buffer to hold the returned unit name
     * \param size buffer size in bytes
     */
    void GetName(char* const text, const size_t size) const;

    /**
     * Get UTF-8 encoded null terminated full name of unit.
     *
     * \param text a plain char* buffer to hold the returned unit name
     * \param size buffer size in bytes
     */
    void GetDisplayName(char* const text, const size_t size) const;

    /* The unit as the argument of a message.
     */
    [[nodiscard]] MessageUnit GetMessageUnit() const;

    /**
     * Set UTF-8 encoded null terminated name of unit without mark segment.
     *
     * \param text a plain char* buffer that holds the name to set
     */
    void SetName(const char* const text) noexcept;

    /**
     * Get sound effect type being played by the sound manager for the unit.
     * SFX_TYPE_INVALID means no sound effect is associated with the unit.
     *
     * \returns one of the SfxType enum values
     */
    [[nodiscard]] Unit::SfxType GetSfxType() const noexcept;

    /**
     * Set sound effect type being played by the sound manager for the unit.
     *
     * \param sound one of the SfxType enum values
     * \returns previous sound type
     */
    Unit::SfxType SetSfxType(Unit::SfxType sound) noexcept;

    /**
     * Get type of unit.
     *
     * \returns one of the ResourceID enum values below UNIT_END
     */
    [[nodiscard]] ResourceID GetUnitType() const noexcept;

    /**
     * Set type of unit.
     *
     * \param unit_type one of the ResourceID enum values below UNIT_END
     */
    void SetUnitType(ResourceID unit_type) noexcept;

    /**
     * Get the current order of unit.
     *
     * \returns one of the UnitOrderType enum values.
     */
    [[nodiscard]] UnitOrderType GetOrder() const noexcept;

    /**
     * Set current order of unit. The prior order is not changed.
     *
     * \param order one of the UnitOrderType enum values.
     * \returns the previous value of the current unit order.
     */
    UnitOrderType SetOrder(UnitOrderType order) noexcept;

    /* The order beneath the current one, await when none waits.
     */
    [[nodiscard]] UnitOrderType GetPriorOrder() const noexcept;

    /**
     * Get the current order state of unit.
     *
     * \returns one of the UnitOrderStateType enum values.
     */
    [[nodiscard]] UnitOrderStateType GetOrderState() const noexcept;

    /**
     * Set current order state of unit. The prior order state is not changed.
     *
     * \param order_state one of the UnitOrderStateType enum values.
     * \returns the previous value of the current unit order state.
     */
    UnitOrderStateType SetOrderState(UnitOrderStateType order_state) noexcept;

    /* The state of the order beneath the current one, that of await when none waits.
     */
    [[nodiscard]] UnitOrderStateType GetPriorOrderState() const noexcept;

    /* The number of orders that wait beneath the current one.
     */
    [[nodiscard]] uint32_t GetOrderStackDepth() const noexcept;

    /* An order that waits beneath the current one, the bottom one at index 0.
     */
    [[nodiscard]] const OrderEntry& GetOrderEntry(uint32_t index) const noexcept;

    /* Lets go of the unit as the partner of the orders that wait beneath the current one, but for those whose order
     * tests it when it resolves.
     */
    void LetGoOfPartnerInOrders(const UnitInfo* unit) noexcept;

    /* Replaces the orders that wait beneath the current one, as a network peer reports them.
     */
    void SetOrderStack(std::vector<OrderEntry>&& stack) noexcept;

    static FileObject* Allocate() noexcept;
    uint32_t GetTypeIndex() const;
    void FileLoad(SmartFileReader& file) noexcept;
    void FileSave(SmartFileWriter& file) noexcept;
    static int32_t GetDrawLayer(ResourceID unit_type);
    bool IsVisibleToTeam(uint16_t team) const;
    void SetVisibleToTeam(uint16_t team, bool visible);
    void SetEnemy(UnitInfo* enemy);
    UnitInfo* GetEnemy() const;
    uint32_t GetId() const;

    // connectors, buildings and standalone units that are not ground cover belong to a complex
    [[nodiscard]] bool IsComplexMember() const noexcept { return UnitInfo_IsComplexMemberType(flags) && id != NO_ID; }

    // the orders that move a unit along its path
    [[nodiscard]] bool HasMoveOrder() const noexcept {
        return orders == ORDER_MOVE || orders == ORDER_MOVE_TO_UNIT || orders == ORDER_MOVE_TO_ATTACK;
    }

    // a hidden unit's side step goes on top of a move that waits for its path or for the next turn
    [[nodiscard]] bool HasWaitingMove() const noexcept { return HasMoveOrder() && GetPriorOrder() == ORDER_MOVE; }

    // the order has to finish before the turn can end, which an order that the disable holds cannot
    [[nodiscard]] bool IsBlockingEndTurn() const noexcept {
        return !IsHeldByDisable() &&
               (orders == ORDER_FIRE || orders == ORDER_EXPLODE || orders == ORDER_ACTIVATE ||
                orders == ORDER_AWAIT_TAPE_POSITIONING || orders == ORDER_AWAIT_DISABLE_UNIT ||
                orders == ORDER_AWAIT_STEAL_UNIT || orders == ORDER_AWAIT_SCALING || state == ORDER_STATE_DESTROY ||
                (HasMoveOrder() && state != ORDER_STATE_EXECUTING_ORDER) ||
                (orders == ORDER_BUILD && (state == ORDER_STATE_IN_PROGRESS || state == ORDER_STATE_IN_TRANSITION ||
                                           state == ORDER_STATE_BUILD_CANCEL || state == ORDER_STATE_BUILD_ABORT)) ||
                state == ORDER_STATE_INIT);
    }

    // a sequence that has to run to its end
    [[nodiscard]] bool IsInSequence() const noexcept {
        return orders == ORDER_AWAIT_SCALING || orders == ORDER_TAKE_OFF || orders == ORDER_AWAIT_TAPE_POSITIONING ||
               orders == ORDER_AWAIT_STEAL_UNIT || orders == ORDER_AWAIT_DISABLE_UNIT;
    }

    // a build or a clearing under way, which the turn start advances
    [[nodiscard]] bool IsBuildRunning() const noexcept {
        return (orders == ORDER_BUILD && (flags & STATIONARY) && state == ORDER_STATE_EXECUTING_ORDER) ||
               (orders == ORDER_BUILD && !(flags & STATIONARY) && state == ORDER_STATE_BUILD_IN_PROGRESS) ||
               (orders == ORDER_CLEAR && state == ORDER_STATE_IN_PROGRESS);
    }

    // the finished unit waits for its builder, inside a factory until it is placed or on its site until the builder
    // leaves
    [[nodiscard]] bool IsHoldingFinishedUnit() const noexcept {
        const UnitInfo* const unit = GetParent();

        return orders == ORDER_BUILD && state == ORDER_STATE_UNIT_READY && unit && unit->GetParent() == this &&
               unit->orders == ORDER_IDLE &&
               (unit->state == ORDER_STATE_STORE || unit->state == ORDER_STATE_BUILDING_READY);
    }

    // units ride in it
    [[nodiscard]] bool HasPassengers() const noexcept;

    // an infiltrator steals only a mobile unit that holds no other unit, neither passengers nor the unit that it
    // finished building
    [[nodiscard]] bool IsStealable() const noexcept {
        return !(flags & STATIONARY) && !HasPassengers() && !IsHoldingFinishedUnit();
    }

    // the owner stopped the build, the factory keeps its build list and the turns left until the owner starts it
    [[nodiscard]] bool IsBuildStopped() const noexcept {
        return orders == ORDER_AWAIT && (status_bits & STATUS_BUILD_STOPPED);
    }

    // the economy stopped the build for want of materials, power or workers, and starts it again once they suffice
    [[nodiscard]] bool IsBuildStarved() const noexcept {
        return orders == ORDER_AWAIT && (status_bits & STATUS_BUILD_STARVED);
    }

    // a build stopped partway, by the owner or by the economy
    [[nodiscard]] bool IsBuildSuspended() const noexcept { return IsBuildStopped() || IsBuildStarved(); }

    // disabled by an infiltrator or a derelict, on the map or in a holder
    [[nodiscard]] bool IsDisabled() const noexcept { return (status_bits & STATUS_DISABLED) != 0; }

    // the disable holds the order on top until it ends; an explosion, the expand out of a holder and the stay in a
    // holder go on
    [[nodiscard]] bool IsHeldByDisable() const noexcept {
        return (status_bits & STATUS_DISABLED) && orders != ORDER_EXPLODE && orders != ORDER_AWAIT_SCALING &&
               orders != ORDER_IDLE;
    }

    // a disabled bridge keeps its height, so units pass it only as it stands
    [[nodiscard]] bool IsBridgeHeightFixed() const noexcept { return unit_type == BRIDGE && IsDisabled(); }

    // shrinks to enter a container
    [[nodiscard]] bool IsEnteringContainer() const noexcept {
        return orders == ORDER_AWAIT_SCALING && state == ORDER_STATE_SHRINK && GetPriorOrder() == ORDER_IDLE;
    }

    // an infiltrator's steal or disable, the scaling under it included
    [[nodiscard]] bool IsInStealthAction() const noexcept {
        return orders == ORDER_AWAIT_STEAL_UNIT || orders == ORDER_AWAIT_DISABLE_UNIT ||
               (orders == ORDER_AWAIT_SCALING &&
                (GetPriorOrder() == ORDER_AWAIT_STEAL_UNIT || GetPriorOrder() == ORDER_AWAIT_DISABLE_UNIT));
    }

    // the order that the production follows: a new order once it started, the order beneath until then
    [[nodiscard]] UnitOrderType GetProductionOrder() const noexcept {
        return state == ORDER_STATE_INIT ? GetPriorOrder() : orders;
    }

    // the production order as the info display shows it, an upgrade of all units of a type by the order beneath
    [[nodiscard]] UnitOrderType GetDisplayedProductionOrder() const noexcept {
        return (orders == ORDER_UPGRADE && state == ORDER_STATE_EXECUTING_ORDER) ? GetPriorOrder()
                                                                                 : GetProductionOrder();
    }

    // a move on its way or waiting for its path
    [[nodiscard]] bool IsMoveUnderWay() const noexcept {
        return HasMoveOrder() && state != ORDER_STATE_EXECUTING_ORDER && state != ORDER_STATE_ELEVATE &&
               state != ORDER_STATE_LOWER && state != ORDER_STATE_STORE;
    }

    // the order as the status line shows it: an order that the disable holds as the disable, a sentry switch by the
    // order that it goes back to, a build stopped by the owner as the cancel and one stopped by the economy as the
    // starved build, a building with a power switch at rest by its power
    [[nodiscard]] UnitOrderType GetDisplayedOrder() const noexcept;

    // switched on, its production goes into the complex
    [[nodiscard]] bool IsPowered() const noexcept { return (status_bits & STATUS_POWER) != 0; }

    // switched on as the economy plans it: a power switch that has not run decides, the power flag otherwise
    [[nodiscard]] bool IsSwitchedOn() const noexcept {
        return orders == ORDER_POWER_ON || (orders != ORDER_POWER_OFF && (status_bits & STATUS_POWER));
    }

    // a building with a power switch that is not switched on
    [[nodiscard]] bool IsSwitchedOff() const noexcept;

    // at rest with the sentry flag, or switched on sentry and the switch has not run
    [[nodiscard]] bool IsOnSentry() const noexcept {
        return (orders == ORDER_AWAIT && (status_bits & STATUS_SENTRY)) ||
               (orders == ORDER_SENTRY && state != ORDER_STATE_INACTIVE);
    }

    UnitInfo* GetFirstFromUnitList() const;
    SmartList<UnitInfo>* GetUnitList() const;
    uint32_t GetAiStateBits() const;
    void SetAiStateBits(const uint32_t value);
    void ChangeAiStateBits(const uint32_t value, const bool mode);
    uint16_t GetImageIndex() const;
    void SetBaseValues(UnitValues* unit_values);
    UnitValues* GetBaseValues() const;
    bool IsDetectedByTeam(uint16_t team) const;

    /* Whether a team other than the unit's own detects it, as a busted stealth unit.
     */
    bool IsDetectedByOtherTeam() const;

    bool IsBuildSiteVisibleToTeam(uint16_t team) const;
    Complex* GetComplex() const;
    int32_t GetLayingState() const;
    void SetLayingState(int32_t state);
    [[nodiscard]] uint8_t GetStatusBits() const noexcept;
    void SetSentry(bool sentry) noexcept;
    void SetDisabled(bool disabled) noexcept;
    void SetBuildRate(int32_t value);
    int32_t GetBuildRate() const;
    void SetRepeatBuildState(bool value);
    bool GetRepeatBuildState() const;
    bool AreTherePins();
    void UpdateSpriteFrame(uint16_t image_base, uint16_t image_index_max);
    void DrawSpriteFrame(uint16_t image_index);
    void OffsetDrawZones(int32_t offset_x, int32_t offset_y);
    void UpdateUnitDrawZones();
    void RefreshScreen();
    void UpdateAngle(uint16_t image_index);
    void AddToDrawList(uint32_t override_flags = 0);
    void SetPosition(int32_t grid_x, int32_t grid_y, bool skip_map_status_update);
    void RemoveDelayedTasks();
    void AttackUnit(UnitInfo* enemy, uint16_t enemy_team, bool is_enemy_credited, int32_t attack_potential,
                    int32_t direction);
    bool ExecuteMove();
    void ClearBuildListAndPath();
    void Move();
    void AllocateUnitList();
    void AssignUnitList(UnitInfo* unit);
    void ClearUnitList();
    void MoveToFrontInUnitList();
    void AttachToPrimaryComplex();
    void DetachComplex();
    void UpdateTurretAngle(int32_t turret_angle, bool redraw = false);
    std::vector<AreaTarget> GetAreaAttackTargets(int32_t grid_x, int32_t grid_y);
    void Attack(int32_t grid_x, int32_t grid_y, uint16_t firing_team);
    SmartPointer<UnitInfo> MakeCopy();
    void MoveFinished(bool mode = true);
    void StopMove();

    /* The move that waits beneath a side step ends.
     */
    void EndWaitingMove() noexcept;
    void BlockedOnPathRequest(bool mode = true, bool skip_notification = false);
    void RestoreOrders();
    void PushOrder() noexcept;
    void ApplyOrderContext(const OrderContext& context) noexcept;
    void InsertOrderBeneath(UnitOrderType order, UnitOrderStateType order_state, const OrderContext& context) noexcept;
    void ClearOrders() noexcept;
    void FollowUnit();
    void InitStealthStatus();
    void Draw(uint16_t team);
    bool IsStealthy();
    void DrawStealth(uint16_t team);
    void StopMovement();
    void SpotByTeam(uint16_t team);
    static void GetVersion(char* text, const size_t size, int32_t version);
    int32_t GetRaw();
    int32_t GetRawFreeCapacity();
    void TransferRaw(int32_t amount);
    int32_t GetFuel();
    int32_t GetFuelFreeCapacity();
    void TransferFuel(int32_t amount);
    int32_t GetGold();
    int32_t GetGoldFreeCapacity();
    void TransferGold(int32_t amount);
    int32_t GetTurnsToRepair();
    int32_t Repair(int32_t materials);
    void Resupply();
    int32_t GetExperience();
    int32_t GetRawConsumptionRate();
    void UpdateProduction();
    int32_t GetNormalRateBuildCost() const;
    int32_t GetUpgradeCost() const;
    SmartObjectArray<ResourceID> GetBuildList();
    void SetBuildList(const SmartObjectArray<ResourceID>& units);
    ResourceID GetConstructedUnitType() const;
    void CancelBuilding();
    bool HasUpgradeableAttributes() const;
    bool IsUpgradeAvailable();
    void DeployConstructionSiteUtilities(ResourceID unit_type);
    int32_t GetMaxAllowedBuildRate();
    void StartBuilding();
    void SpawnNewUnit();
    void ReadPacket(NetPacket& packet);
    void WritePacket(NetPacket& packet);
    void Reload(UnitInfo* parent);
    bool Upgrade(UnitInfo* parent);
    void BuildOrder(OrderRequest request, const OrderContext& context);
    void MoveInTransitUnitInMapHash(int32_t grid_x, int32_t grid_y);
    void RemoveInTransitUnitFromMapHash();
    void GetBounds(Rect* bounds);
    void BusyWaitOrder();
    void ScheduleDelayedTasks(bool priority);
    Task* GetTask() const;
    SmartList<Task>& GetTasks();
    void AddDelayedTask(Task* task);
    void RemoveDelayedTask(Task* task);
    void AddTask(Task* task);
    void RemoveTasks();
    void RemoveTask(Task* task, bool mode = true);
    bool IsReadyForOrders(Task* task);
    int32_t GetAttackRange();
    bool IsBridgeElevated() const;
    bool IsInGroupZone(UnitInfoGroup* group);
    void RenderAirShadow(Rect* bounds);
    void Render(Rect* bounds);
    void RenderWithConnectors(Rect* bounds);
    void PositionInTape();
    void ReturnToConstructionSite(UnitInfo* building);
    void PlaceMine();
    void PickUpMine();
    bool ShakeWater();
    bool ShakeAir();
    void ShakeSabotage();
    void FinishShakeSabotage();
    bool Land();
    bool Take();
    void PrepareFire();
    void ProgressFire();

    /* Spends one of the turn's shots, which the unit must have left.
     */
    void SpendShot();

    void SpinningTurretAdvanceAnimation();
    void Redraw();
    void ChangeTeam(uint16_t target_team);
    bool AttemptSideStep(int32_t grid_x, int32_t grid_y, int32_t angle);
    int32_t GetTurnsToBuild(ResourceID unit_type, int32_t build_speed_multiplier, int32_t* turns_to_build);
    void DrawBustedCommando();
    void TestBustedVisibility();
    void SetSpriteFrameForTerrain(int32_t grid_x, int32_t grid_y);
    void Init();
    [[nodiscard]] UnitInfo* GetParent() const noexcept;
    void SetParent(UnitInfo* const parent) noexcept;
    void CheckIfDestroyed();
    void UpdateGridPosition(int32_t grid_x, int32_t grid_y);
    void Animate();
    void PowerUp();
    void PowerDown();
    void ProcessLanding();
    void ProcessLoading();
    void ProcessUnloading();
    bool AimAtTarget();
    void ProcessRepair();
    void ProcessTransfer();

    static constexpr uint16_t MOVEMENT_WAIT_LIMIT = 512u;

    [[nodiscard]] bool RegisterMovementWait() noexcept;
    void ClearMovementWait() noexcept;

    struct PopupFunctions* popup;
    uint32_t flags;
    uint16_t x;
    uint16_t y;
    int16_t grid_x;
    int16_t grid_y;
    Point attack_site;
    ColorIndex* color_cycling_lut;
    uint8_t team;
    uint8_t unit_id;
    uint8_t brightness;
    uint8_t angle;
    uint8_t max_velocity;
    uint8_t velocity;
    uint8_t scaler_adjust;
    uint8_t turret_angle;
    int8_t turret_offset_x;
    int8_t turret_offset_y;
    int16_t total_images;
    int16_t image_base;
    int16_t turret_image_base;
    int16_t firing_image_base;
    int16_t connector_image_base;
    int16_t image_index_max;
    int16_t move_to_grid_x;
    int16_t move_to_grid_y;
    int16_t fire_on_grid_x;
    int16_t fire_on_grid_y;
    uint8_t build_time;
    uint8_t total_mining;
    uint8_t raw_mining;
    uint8_t fuel_mining;
    uint8_t gold_mining;
    uint8_t raw_mining_max;
    uint8_t gold_mining_max;
    uint8_t fuel_mining_max;
    uint16_t hits;
    uint16_t speed;
    uint16_t group_speed;
    uint8_t shots;
    uint8_t move_and_fire;
    int16_t storage;
    int16_t experience;
    int16_t transfer_cargo;
    uint8_t stealth_dice_roll;
    uint8_t ammo;
    uint8_t targeting_mode;
    uint8_t enter_mode;
    uint8_t cursor;
    uint8_t firing_recoil_frames;
    uint8_t disabled_turns_remaining;
    uint8_t delayed_reaction;
    bool damaged_this_turn;
    bool disabled_reaction_fire;
    bool auto_survey;
    uint8_t research_topic;
    uint8_t moved;
    bool bobbed;
    uint8_t engine;
    uint8_t weapon;
    uint8_t move_fraction;
    uint16_t movement_wait_count;
    SmartPointer<UnitPath> path;
    uint16_t connectors;
    uint8_t shake_effect_state;
    SmartPointer<UnitValues> base_values;
    SmartPointer<Complex> complex;
    SmartObjectArray<ResourceID> build_list;
    uint16_t build_rate;
    uint8_t repeat_build;
    uint32_t id;
    SmartList<UnitInfo>* unit_list;
    SmartPointer<UnitInfo> enemy_unit;
    SmartList<Task> tasks;
    SmartList<Task> delayed_tasks;
    bool in_transit;
    Point last_target;
    int16_t pin_count;
    // the number of the live attack that this unit holds, 0 for none
    uint32_t live_attack;
    bool tasks_enabled;
    uint8_t laying_state;
    uint8_t visible_to_team[PLAYER_TEAM_MAX];
    uint8_t spotted_by_team[PLAYER_TEAM_MAX];
    Rect sprite_bounds;
    Rect shadow_bounds;
    int16_t image_index;
    int16_t turret_image_index;
    Point shadow_offset;
    uint32_t ai_state_bits;
    bool emergency_stop_queued;
};

/* How far a unit with these values reaches with its shots in a turn.
 */
int32_t UnitInfo_GetAttackRange(UnitValues* values);
int32_t UnitInfo_GetNormalRateBuildCost(ResourceID unit_type, uint32_t flags, UnitValues* values);
bool UnitInfo_IsStealthy(ResourceID unit_type, Point position);

/* Whether units of the type operate hidden and step aside, unseen, from a mover that runs into them: infiltrators,
 * submarines and personnel carriers.
 */
bool UnitInfo_IsStealthUnitType(ResourceID unit_type);

#endif /* UNITINFO_HPP */
