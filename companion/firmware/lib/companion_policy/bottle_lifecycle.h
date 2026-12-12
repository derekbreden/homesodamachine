#pragma once

#include <stdint.h>

#include "companion_config.h"
#include "dosing_controller.h"

// Bottle dock lifecycle, automatic air-clear/re-prime, honest per-flavor
// freshness timers (including real-time Arrhenius degC-hour integration from
// LM75A for Pepsi Zero Sugar), and BLE-proximity-gated 6.0 s Cup Rinse.
namespace companion_policy {

enum class MaintenanceAction : uint8_t {
    None                = 0,
    DoorAirClear        = 1,  // 1.5 s reverse air-clear on bay door open
    DoorReprime         = 2,  // 0.9 s forward re-prime on bay door close
    IdleAirClear        = 3,  // 1.5 s reverse air-clear after 48 h idle
    CupRinseForward     = 4,  // 6.0 s BLE-gated warm-water flush (< 6.5 s HW ceiling)
    CupRinseBrake       = 5,  // 15 ms brake after forward rinse
    CupRinseSettlePause = 6,  // 3.0 s idle pause to reset ATtiny202 channel timer before reverse clear
    CupRinseAirClear    = 7,  // 2.0 s post-rinse air-clear reverse
};

enum class RinseStartResult : uint8_t {
    Started              = 0,
    BleProximityRequired = 1,
    DoorOpen             = 2,
    Busy                 = 3,
    HwFault              = 4,
    InvalidChannel       = 5,
};

struct BottleState {
    FlavorKind     flavor;
    bool           door_closed;
    float          remaining_ml;
    bool           line_air_cleared;
    bool           needs_post_idle_preprime;
    uint64_t       age_sec;
    uint64_t       idle_sec;
    uint64_t       since_rinse_sec;
    double         arrhenius_equiv_23c_sec;  // Pepsi Zero Sugar equivalent seconds at 23 C
    double         degree_c_hours;           // cumulative LM75A bay temp * hours
    FreshnessAlert alert;
    bool           rinse_due;
    bool           low_bottle;
    bool           empty_bottle;

    BottleState();
};

// Computes the Arrhenius acceleration factor relative to 23.0 C for aspartame
// hydrolysis (Pepsi Zero Sugar). Returns 1.0 at 23.0 C, ~1.66 at 28.0 C.
double pepsiZeroArrheniusFactor(float bay_temp_c);

class BottleLifecycle {
public:
    BottleLifecycle();

    void reset();

    // Configure installed bottle kind & reset capacity/age (e.g., on fresh bottle swap).
    void installBottle(PumpChannel ch, FlavorKind flavor, float initial_ml = kDefaultBottleMl);
    void setFlavorKind(PumpChannel ch, FlavorKind flavor);

    // Deduct dispensed concentrate mL and reset the 48 h stagnant-idle clock.
    void recordDispense(PumpChannel ch, float dispensed_ml);

    // BLE-proximity-gated 6.0 s warm-water Cup Rinse (refused over LAN/Cloud).
    RinseStartResult startCupRinse(PumpChannel ch, bool ble_proximity_verified, uint32_t now_ms,
                                   bool hw_safety_ok = true);
    void abortCupRinse(uint32_t now_ms);

    // Advances door Hall sensors, maintenance pump timing, and freshness/Arrhenius timers.
    // dt_sec allows fast-forwarding wall time in host soak tests (e.g., 30-day runs).
    PumpCommand tick(uint32_t now_ms, uint64_t dt_sec, bool door_a_closed, bool door_b_closed,
                     float bay_temp_c, bool hw_safety_ok, bool v12_fault);

    bool              maintenanceActive() const { return maint_action_ != MaintenanceAction::None; }
    MaintenanceAction activeMaintenance() const { return maint_action_; }
    PumpChannel       maintenanceChannel() const { return maint_channel_; }
    const BottleState &bottle(PumpChannel ch) const;
    uint8_t           remainingPct(PumpChannel ch) const;
    uint32_t          airClearCount(PumpChannel ch) const;
    uint32_t          reprimeCount(PumpChannel ch) const;
    uint32_t          rinseCount(PumpChannel ch) const;

private:
    static int channelIdx(PumpChannel ch);
    void       startMaintenance(PumpChannel ch, MaintenanceAction action, uint32_t now_ms);
    void       refreshAlerts(int idx);

    BottleState       bottles_[2];
    bool              doors_initialized_;
    MaintenanceAction maint_action_;
    PumpChannel       maint_channel_;
    uint32_t          maint_start_ms_;
    bool              rinse_aborting_;
    bool              queued_air_clear_[2];
    bool              queued_reprime_[2];
    uint32_t          air_clear_count_[2];
    uint32_t          reprime_count_[2];
    uint32_t          rinse_count_[2];
};

}  // namespace companion_policy
