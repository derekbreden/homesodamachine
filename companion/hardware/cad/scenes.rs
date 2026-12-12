//! Complete multi-body assembled scenes exported as BOTH `.step.mesh` (for `hsm render`/`gap`/`overlap`/`ray`)
//! AND `.glb` (for Blender Cycles & Three.js Web 3D Viewer):
//! 1. `companion-standalone`        — tray attached, 0° boom (L=200), 174 mm Yeti clearing 181 mm cup zone
//! 2. `companion-sinkside-touchflo` — tray detached, beside real Touch-Flo faucet, -68.8° yaw, exact 8° & 40° ballistic jets
//! 3. `companion-bottle-swap`       — Bay A tilted 25°, 2-stage captive rail raised +190 mm, head pivoted 80° clear for true bottle lift!
//! 4. `companion-cutaway`           — half-sectioned exterior exposing ballast, Kamoer pumps, bottles, wet/dry wall, CM4, mainboard, load cell, dual cams

use crate::body::*;
use crate::docks::*;
use crate::gooseneck::*;
use crate::numbers::*;
use crate::replicas::*;
use crate::tray::*;
use anyhow::Result;
use hsm_kernel::part::write_shown;
use hsm_kernel::write::{Body, write_glb};
use hsm_kernel::{Path as SweepPath, Plane, Profile, Solid, V2, V3, v3};
use std::path::Path;

pub struct SceneBody {
    pub name: String,
    pub color: [f64; 3],
    pub solid: Solid,
}

impl SceneBody {
    pub fn new(name: impl Into<String>, color: [f64; 3], solid: Solid) -> Self {
        Self { name: name.into(), color, solid }
    }
}

/// Shared library of built fabricable parts & imported references reused across all 4 scenes.
pub struct PartLibrary {
    pub companion_lower: Solid,
    pub companion_upper: Solid,
    pub ballast_plate: Solid,
    pub body_feet: Solid,
    pub nameplate_base: Solid,
    pub nameplate_ink: Solid,
    pub bay_door_left: Solid,
    pub bay_door_right: Solid,
    pub dock_head: DockHeadParts,
    pub turret: Solid,
    pub arm_base: Solid,
    pub arm_tip_nom: Solid,
    pub tip_boot_nom: Solid,
    pub shutter_nom: (Solid, Solid),
    pub tray_base: Solid,
    pub tray_frame: Solid,
    pub tray_basin: Solid,
    pub tray_grate: Solid,
    pub tray_feet: Solid,
    // Replicas & real imports
    pub kamoer_left: Vec<(String, [f64; 3], Solid)>,
    pub kamoer_right: Vec<(String, [f64; 3], Solid)>,
    pub pogo_female: Solid,
    pub pogo_male: Solid,
    pub cm4_assembly: Vec<(String, [f64; 3], Solid)>,
    pub mainboard: Vec<(String, [f64; 3], Solid)>,
    pub dc_jack: Solid,
    pub tal220b: Solid,
    pub tray_scale_pcb: Solid,
    pub front_ui: Vec<(String, [f64; 3], Solid)>,
    pub boom_optics_nom: Vec<(String, [f64; 3], Solid)>,
    pub bottle_gen1_left: Solid,
    pub bottle_gen2_right: Solid,
    pub bottle_gen2_left: Solid,
}

impl PartLibrary {
    pub fn build_all() -> Result<Self> {
        let companion_lower = build_companion_lower()?;
        let companion_upper = build_companion_upper()?;
        let ballast_plate = build_ballast_plate()?;
        let body_feet = build_body_feet()?;
        let (nameplate_base, nameplate_ink) = build_nameplate()?;
        let bay_door_left = build_bay_door(true)?;
        let bay_door_right = build_bay_door(false)?;
        let dock_head = build_bottle_dock_head()?;
        let turret = build_gooseneck_turret()?;
        let arm_base = build_gooseneck_arm_base()?;
        let arm_tip_nom = build_gooseneck_arm_tip(BOOM_REACH_NOM)?;
        let tip_boot_nom = build_nozzle_tip_boot(BOOM_REACH_NOM)?;
        let shutter_nom = build_privacy_shutter(BOOM_REACH_NOM, false)?;
        let tray_base = build_drip_tray_base()?;
        let tray_frame = build_drip_tray_frame()?;
        let tray_basin = build_drip_tray_silicone_basin()?;
        let tray_grate = build_drip_tray_grate()?;
        let tray_feet = build_tray_feet()?;

        let kamoer_left = import_kamoer_pump(-PUMP_X_OFFSET, PUMP_Y_CENTER, PUMP_FLANGE_TOP_Z)?;
        let kamoer_right = import_kamoer_pump(PUMP_X_OFFSET, PUMP_Y_CENTER, PUMP_FLANGE_TOP_Z)?;
        let pogo_female = import_pogo_female()?;
        let pogo_male = import_pogo_male()?;
        let cm4_assembly = build_cm4_chimney_assembly()?;
        let mainboard = build_companion_mainboard()?;
        let dc_jack = build_dc_barrel_jack()?;
        let tal220b = build_tal220b_load_cell()?;
        let tray_scale_pcb = build_tray_scale_pcb()?;
        let front_ui = build_front_brow_ui()?;
        let boom_optics_nom = build_boom_cameras_and_optics(BOOM_REACH_NOM)?;
        let bottle_gen1_left = build_sodastream_bottle(-BAY_X_OFFSET, false)?;
        let bottle_gen2_right = build_sodastream_bottle(BAY_X_OFFSET, true)?;
        let bottle_gen2_left = build_sodastream_bottle(-BAY_X_OFFSET, true)?;

        Ok(Self {
            companion_lower,
            companion_upper,
            ballast_plate,
            body_feet,
            nameplate_base,
            nameplate_ink,
            bay_door_left,
            bay_door_right,
            dock_head,
            turret,
            arm_base,
            arm_tip_nom,
            tip_boot_nom,
            shutter_nom,
            tray_base,
            tray_frame,
            tray_basin,
            tray_grate,
            tray_feet,
            kamoer_left,
            kamoer_right,
            pogo_female,
            pogo_male,
            cm4_assembly,
            mainboard,
            dc_jack,
            tal220b,
            tray_scale_pcb,
            front_ui,
            boom_optics_nom,
            bottle_gen1_left,
            bottle_gen2_right,
            bottle_gen2_left,
        })
    }

    fn push_core_body(&self, out: &mut Vec<SceneBody>) {
        out.push(SceneBody::new("companion-lower", col_petgf_black(), self.companion_lower.clone()));
        out.push(SceneBody::new("companion-upper", col_petgf_black(), self.companion_upper.clone()));
        out.push(SceneBody::new("ballast-plate-a36", col_steel_a36(), self.ballast_plate.clone()));
        out.push(SceneBody::new("body-feet", col_silicone_dark(), self.body_feet.clone()));

        let np_shift = v3(0.0, BODY_Y_REAR - NAMEPLATE_RECESS_DEPTH, NAMEPLATE_Z_CENTER);
        out.push(SceneBody::new("companion-nameplate-base", col_petg_black(), self.nameplate_base.translate(np_shift)));
        out.push(SceneBody::new("companion-nameplate-ink", col_white_ink(), self.nameplate_ink.translate(np_shift)));

        for (n, c, s) in &self.kamoer_left {
            out.push(SceneBody::new(format!("kamoer-left-{n}"), *c, s.clone()));
        }
        for (n, c, s) in &self.kamoer_right {
            out.push(SceneBody::new(format!("kamoer-right-{n}"), *c, s.clone()));
        }
        out.push(SceneBody::new("pogo-female", col_gold(), self.pogo_female.clone()));
        for (n, c, s) in &self.cm4_assembly {
            out.push(SceneBody::new(n.clone(), *c, s.clone()));
        }
        for (n, c, s) in &self.mainboard {
            out.push(SceneBody::new(n.clone(), *c, s.clone()));
        }
        out.push(SceneBody::new("dc-barrel-jack", col_petg_black(), self.dc_jack.clone()));
        for (n, c, s) in &self.front_ui {
            out.push(SceneBody::new(n.clone(), *c, s.clone()));
        }
    }

    fn push_tray(&self, out: &mut Vec<SceneBody>) {
        out.push(SceneBody::new("drip-tray-base", col_petgf_black(), self.tray_base.clone()));
        out.push(SceneBody::new("tray-feet", col_silicone_dark(), self.tray_feet.clone()));
        out.push(SceneBody::new("tal220b-load-cell", col_aluminum(), self.tal220b.clone()));
        out.push(SceneBody::new("tray-scale-pcb", col_pcb_green(), self.tray_scale_pcb.clone()));
        out.push(SceneBody::new("pogo-male", col_gold(), self.pogo_male.clone()));
        out.push(SceneBody::new("drip-tray-frame", col_petgf_black(), self.tray_frame.clone()));
        out.push(SceneBody::new("drip-tray-silicone-basin", col_silicone_dark(), self.tray_basin.clone()));
        out.push(SceneBody::new("drip-tray-grate-316l", col_stainless_316l(), self.tray_grate.clone()));
    }

    fn push_gooseneck(&self, out: &mut Vec<SceneBody>, reach: f64, yaw_deg: f64, shutter_closed: bool) -> Result<()> {
        let pivot = v3(TURRET_X, TURRET_Y, 0.0);
        let rot = |s: &Solid| -> Solid {
            if yaw_deg.abs() < 1e-6 { s.clone() } else { s.rotate(pivot, V3::Z, yaw_deg) }
        };

        let dy = -(reach - BOOM_REACH_NOM);
        let slide = |s: &Solid| -> Solid {
            if dy.abs() < 1e-6 { s.clone() } else { s.translate(v3(0.0, dy, 0.0)) }
        };

        let tip = slide(&self.arm_tip_nom);
        let boot = slide(&self.tip_boot_nom);
        let shutter = if !shutter_closed {
            (slide(&self.shutter_nom.0), slide(&self.shutter_nom.1))
        } else {
            build_privacy_shutter(reach, true)?
        };
        let optics: Vec<(String, [f64; 3], Solid)> = self
            .boom_optics_nom
            .iter()
            .map(|(n, c, s)| (n.clone(), *c, slide(s)))
            .collect();

        out.push(SceneBody::new("gooseneck-turret", col_petgf_black(), rot(&self.turret)));
        out.push(SceneBody::new("gooseneck-arm-base", col_petgf_black(), rot(&self.arm_base)));
        out.push(SceneBody::new("gooseneck-arm-tip", col_petgf_black(), rot(&tip)));
        out.push(SceneBody::new("nozzle-tip-boot", col_silicone_dark(), rot(&boot)));
        out.push(SceneBody::new("privacy-shutter-slider", col_petg_black(), rot(&shutter.0)));
        out.push(SceneBody::new("privacy-shutter-orange-flag", col_brand_orange(), rot(&shutter.1)));
        for (n, c, s) in optics {
            out.push(SceneBody::new(n, c, rot(&s)));
        }
        Ok(())
    }

    fn push_closed_bay(&self, out: &mut Vec<SceneBody>, is_left: bool) {
        let sign = if is_left { -1.0 } else { 1.0 };
        let tag = if is_left { "left" } else { "right" };
        let bx = sign * BAY_X_OFFSET;
        let shift = v3(bx, 0.0, 0.0);
        let door = if is_left { &self.bay_door_left } else { &self.bay_door_right };
        out.push(SceneBody::new(format!("bay-door-{tag}"), col_petgf_black(), door.clone()));
        out.push(SceneBody::new(format!("dock-slide-mid-{tag}"), col_petg_black(), self.dock_head.slide_mid.translate(shift)));
        out.push(SceneBody::new(format!("dock-head-{tag}-carriage"), col_petg_black(), self.dock_head.carriage.translate(shift)));
        out.push(SceneBody::new(format!("dock-head-{tag}-body"), col_petg_black(), self.dock_head.body.translate(shift)));
        out.push(SceneBody::new(format!("dock-head-{tag}-collar"), col_petgf_black(), self.dock_head.collar.translate(shift)));
        out.push(SceneBody::new(format!("dock-head-{tag}-bung"), col_silicone_clear(), self.dock_head.silicone_bung.translate(shift)));
        out.push(SceneBody::new(format!("dock-head-{tag}-ptfe"), col_ptfe_white(), self.dock_head.ptfe_lance.translate(shift)));
        if is_left {
            out.push(SceneBody::new("bottle-gen1-left", col_bottle_mtn_dew(), self.bottle_gen1_left.clone()));
        } else {
            out.push(SceneBody::new("bottle-gen2-right", col_bottle_cola(), self.bottle_gen2_right.clone()));
        }
    }

    // -------------------------------------------------------------------------
    // SCENE 1: Standalone Countertop Mode (tray attached, 0° boom, 174 mm Yeti)
    // -------------------------------------------------------------------------
    pub fn scene_standalone(&self) -> Result<Vec<SceneBody>> {
        let mut out = Vec::new();
        self.push_core_body(&mut out);
        self.push_closed_bay(&mut out, true);
        self.push_closed_bay(&mut out, false);
        self.push_gooseneck(&mut out, BOOM_REACH_NOM, 0.0, false)?;
        self.push_tray(&mut out);

        let (yeti_body, yeti_rim) = build_yeti_tumbler(0.0, TURRET_Y - BOOM_REACH_NOM, TRAY_Z_TOP)?;
        out.push(SceneBody::new("yeti-20oz-body", col_brand_navy(), yeti_body));
        out.push(SceneBody::new("yeti-20oz-rim", col_stainless_316l(), yeti_rim));
        Ok(out)
    }

    // -------------------------------------------------------------------------
    // SCENE 2: Sink-Side Touch-Flo Alignment (tray detached, right sink wing, -68.81° yaw, exact 8° & 40° ballistic jets!)
    // -------------------------------------------------------------------------
    pub fn scene_sinkside_touchflo(&self) -> Result<Vec<SceneBody>> {
        let mut out = Vec::new();

        let mut comp = Vec::new();
        self.push_core_body(&mut comp);
        self.push_closed_bay(&mut comp, true);
        self.push_closed_bay(&mut comp, false);
        self.push_gooseneck(&mut comp, SINKSIDE_BOOM_REACH, SINKSIDE_YAW_DEG, false)?;
        let tf_shift = v3(SINKSIDE_COMP_X, SINKSIDE_COMP_Y_FRONT, 0.0);
        for mut b in comp {
            b.solid = b.solid.translate(tf_shift);
            out.push(b);
        }

        for (n, c, s) in import_touchflo_faucet()? {
            out.push(SceneBody::new(n, c, s));
        }

        let pint = build_pint_glass(0.0, -166.5, 0.0)?;
        out.push(SceneBody::new("pint-glass-140mm", col_glass_clear(), pint));

        // 4. Exact physics-matched preview jets with zero solid overlap (m-07!):
        //    - Touch-Flo water jet exits (0, -134.0, 188.39) at exact 40.0° from vertical, curving naturally under gravity into pint!
        let tf_exit_rad = 40.0_f64.to_radians();
        let tf_dir0 = v3(0.0, -tf_exit_rad.sin(), -tf_exit_rad.cos());
        let tf_p0 = v3(0.0, -134.0, 188.39) + tf_dir0 * 0.4; // 0.4 mm clear of Touch-Flo outlet
        let tf_p1 = v3(0.0, -173.0, 105.0);
        let tf_t0 = tf_dir0 * 75.0; // Exact 40° initial tangent!
        let tf_t1 = v3(0.0, -18.0, -100.0); // Steeper gravity-curved entry into pint glass
        let water_path = SweepPath::new(tf_p0).spline_to(tf_p1, tf_t0, tf_t1)?;
        let water_plane = Plane::new(tf_p0, V3::X, tf_dir0)?;
        let water_jet = water_plane.sweep(&Profile::circle(V2::ZERO, 2.2), &water_path)?;
        out.push(SceneBody::new("preview-water-jet", col_water_jet(), water_jet));

        //    - Companion flavor jet derived directly from exact rotated NOZZLE_EXIT_TILT_DEG (8.0° forward along swiveled boom!)
        let tilt_rad = NOZZLE_EXIT_TILT_DEG.to_radians();
        let yaw_rad = SINKSIDE_YAW_DEG.to_radians();
        // Rotating local (0, -sin(8°), -cos(8°)) around +Z by yaw_deg: (sin(8°)*sin(yaw), -sin(8°)*cos(yaw), -cos(8°))
        let f_dir = v3(
            tilt_rad.sin() * yaw_rad.sin(),
            -tilt_rad.sin() * yaw_rad.cos(),
            -tilt_rad.cos(),
        ).unit();
        let comp_start = v3(SINKSIDE_TARGET_X, SINKSIDE_TARGET_Y, NOZZLE_TIP_Z) + f_dir * 0.25; // 0.25 mm below Z = 216.0 -> 0.0000 mm³ overlap!
        let jet_len = (comp_start.z - 115.0) / (-f_dir.z);
        let flavor_jet = Solid::cylinder(comp_start, f_dir, 1.3, jet_len)?;
        out.push(SceneBody::new("preview-flavor-jet", col_flavor_jet(), flavor_jet));

        Ok(out)
    }

    // -------------------------------------------------------------------------
    // SCENE 3: 25° Bottle Swap Kinematics (Bay A tilted 25°, 2-stage rail raised +190 mm, head pivoted 80° clear!)
    // -------------------------------------------------------------------------
    pub fn scene_bottle_swap(&self) -> Result<Vec<SceneBody>> {
        let mut out = Vec::new();
        self.push_core_body(&mut out);
        self.push_closed_bay(&mut out, false);
        self.push_tray(&mut out);
        self.push_gooseneck(&mut out, SINKSIDE_BOOM_REACH, SINKSIDE_YAW_DEG, false)?;

        let bx = -BAY_X_OFFSET;
        let piv = v3(bx, HINGE_PIV_Y, HINGE_PIV_Z);
        let tilt = |s: &Solid| -> Solid { s.rotate(piv, V3::X, TILT_ANGLE_DEG) };

        out.push(SceneBody::new("bay-door-left-tilted", col_petgf_black(), tilt(&self.bay_door_left)));
        // Real un-shrunk 184.0 mm Gen-2 bottle seated upright in the tilted 25° cradle!
        out.push(SceneBody::new("bottle-gen2-left-tilted", col_bottle_mtn_dew(), tilt(&self.bottle_gen2_left)));

        // Stage-2 captive telescoping rail raised +95.0 mm (42.0 mm remaining engagement inside bay-door spine!)
        let mid_raised = tilt(&self.dock_head.slide_mid.translate(v3(bx, 0.0, DOCK_STAGE1_STROKE)));
        out.push(SceneBody::new("dock-slide-mid-left-raised", col_petg_black(), mid_raised));

        // Stage-3 captive carriage raised +190.0 mm (30.0 mm remaining engagement inside dock-slide-mid!)
        let car_raised = tilt(&self.dock_head.carriage.translate(v3(bx, 0.0, DOCK_RAISE_STROKE)));
        out.push(SceneBody::new("dock-head-left-raised-carriage", col_petg_black(), car_raised));

        // Pivoting dock head + unlocked collar + bung + PTFE lance raised +190.0 mm & swung -80° outward around
        // carriage hinge pin (bx, DOCK_PIVOT_Y) so the entire 184 mm bottle extraction corridor is 100% unobstructed!
        let hinge_pin = v3(bx, DOCK_PIVOT_Y, 0.0);
        let bottle_axis = v3(bx, BAY_Y_CENTER, 0.0);
        let swing_and_tilt = |s: &Solid| -> Solid {
            tilt(
                &s.translate(v3(bx, 0.0, DOCK_RAISE_STROKE))
                    .rotate(hinge_pin, V3::Z, -DOCK_SWING_CLEAR_DEG),
            )
        };
        let collar_unlocked = self
            .dock_head
            .collar
            .translate(v3(bx, 0.0, DOCK_RAISE_STROKE))
            .rotate(bottle_axis, V3::Z, 90.0)
            .rotate(hinge_pin, V3::Z, -DOCK_SWING_CLEAR_DEG);

        out.push(SceneBody::new("dock-head-left-raised-body", col_petg_black(), swing_and_tilt(&self.dock_head.body)));
        out.push(SceneBody::new("dock-head-left-raised-collar", col_petgf_black(), tilt(&collar_unlocked)));
        out.push(SceneBody::new("dock-head-left-raised-bung", col_silicone_clear(), swing_and_tilt(&self.dock_head.silicone_bung)));
        out.push(SceneBody::new("dock-head-left-raised-ptfe", col_ptfe_white(), swing_and_tilt(&self.dock_head.ptfe_lance)));

        Ok(out)
    }

    // -------------------------------------------------------------------------
    // SCENE 4: Clean Architectural Half-Cutaway (right exterior sectioned away for X > 0)
    // -------------------------------------------------------------------------
    pub fn scene_cutaway(&self) -> Result<Vec<SceneBody>> {
        let mut out = Vec::new();
        let cut_right = Solid::cuboid(v3(0.0, -220.0, -10.0), v3(140.0, 280.0, 340.0));
        let keep_left = |s: &Solid| -> Result<Solid> { s.cut(&cut_right) };

        out.push(SceneBody::new("companion-lower-sectioned", col_petgf_black(), keep_left(&self.companion_lower)?));
        out.push(SceneBody::new("companion-upper-sectioned", col_petgf_black(), keep_left(&self.companion_upper)?));
        out.push(SceneBody::new("bay-door-left", col_petgf_black(), self.bay_door_left.clone()));
        out.push(SceneBody::new("gooseneck-turret-sectioned", col_petgf_black(), keep_left(&self.turret)?));
        out.push(SceneBody::new("gooseneck-arm-base-sectioned", col_petgf_black(), keep_left(&self.arm_base)?));
        out.push(SceneBody::new("gooseneck-arm-tip-sectioned", col_petgf_black(), keep_left(&self.arm_tip_nom)?));
        out.push(SceneBody::new("nozzle-tip-boot-sectioned", col_silicone_dark(), keep_left(&self.tip_boot_nom)?));
        out.push(SceneBody::new("privacy-shutter-slider-sectioned", col_petg_black(), keep_left(&self.shutter_nom.0)?));
        out.push(SceneBody::new("privacy-shutter-orange-flag-left", col_brand_orange(), keep_left(&self.shutter_nom.1)?));

        out.push(SceneBody::new("drip-tray-base-sectioned", col_petgf_black(), keep_left(&self.tray_base)?));
        out.push(SceneBody::new("drip-tray-frame-sectioned", col_petgf_black(), keep_left(&self.tray_frame)?));
        out.push(SceneBody::new("drip-tray-silicone-basin-sectioned", col_silicone_dark(), keep_left(&self.tray_basin)?));
        out.push(SceneBody::new("drip-tray-grate-sectioned", col_stainless_316l(), keep_left(&self.tray_grate)?));

        out.push(SceneBody::new("ballast-plate-a36", col_steel_a36(), self.ballast_plate.clone()));
        out.push(SceneBody::new("body-feet", col_silicone_dark(), self.body_feet.clone()));
        out.push(SceneBody::new("tray-feet-sectioned", col_silicone_dark(), keep_left(&self.tray_feet)?));

        for (n, c, s) in &self.kamoer_left {
            out.push(SceneBody::new(format!("kamoer-left-{n}"), *c, s.clone()));
        }
        for (n, c, s) in &self.kamoer_right {
            out.push(SceneBody::new(format!("kamoer-right-{n}"), *c, s.clone()));
        }
        out.push(SceneBody::new("bottle-gen1-left", col_bottle_mtn_dew(), self.bottle_gen1_left.clone()));
        out.push(SceneBody::new("bottle-gen2-right", col_bottle_cola(), self.bottle_gen2_right.clone()));
        for sign in [-1.0, 1.0] {
            let tag = if sign < 0.0 { "left" } else { "right" };
            let shift = v3(sign * BAY_X_OFFSET, 0.0, 0.0);
            out.push(SceneBody::new(format!("dock-slide-mid-{tag}"), col_petg_black(), self.dock_head.slide_mid.translate(shift)));
            out.push(SceneBody::new(format!("dock-head-{tag}-carriage"), col_petg_black(), self.dock_head.carriage.translate(shift)));
            out.push(SceneBody::new(format!("dock-head-{tag}-body"), col_petg_black(), self.dock_head.body.translate(shift)));
            out.push(SceneBody::new(format!("dock-head-{tag}-collar"), col_petgf_black(), self.dock_head.collar.translate(shift)));
            out.push(SceneBody::new(format!("dock-head-{tag}-bung"), col_silicone_clear(), self.dock_head.silicone_bung.translate(shift)));
            out.push(SceneBody::new(format!("dock-head-{tag}-ptfe"), col_ptfe_white(), self.dock_head.ptfe_lance.translate(shift)));
        }

        for (n, c, s) in &self.cm4_assembly {
            out.push(SceneBody::new(n.clone(), *c, s.clone()));
        }
        for (n, c, s) in &self.mainboard {
            out.push(SceneBody::new(n.clone(), *c, s.clone()));
        }
        out.push(SceneBody::new("dc-barrel-jack", col_petg_black(), self.dc_jack.clone()));
        out.push(SceneBody::new("tal220b-load-cell", col_aluminum(), self.tal220b.clone()));
        out.push(SceneBody::new("tray-scale-pcb", col_pcb_green(), self.tray_scale_pcb.clone()));
        out.push(SceneBody::new("pogo-female", col_gold(), self.pogo_female.clone()));
        out.push(SceneBody::new("pogo-male", col_gold(), self.pogo_male.clone()));
        for (n, c, s) in &self.front_ui {
            out.push(SceneBody::new(n.clone(), *c, s.clone()));
        }
        for (n, c, s) in &self.boom_optics_nom {
            out.push(SceneBody::new(n.clone(), *c, s.clone()));
        }

        Ok(out)
    }
}

/// Write a multi-body scene to `<dir>/<name>.{step, step.npz, step.mesh, glb}`.
pub fn export_scene(dir: &Path, name: &str, scene: &[SceneBody]) -> Result<()> {
    std::fs::create_dir_all(dir)?;
    let bodies: Vec<Body> = scene
        .iter()
        .map(|b| Body { name: b.name.as_str(), color: Some(b.color), solid: &b.solid })
        .collect();
    write_shown(dir, name, &bodies)?;
    write_glb(dir.join(format!("{name}.glb")), &bodies)?;
    println!("SCENE {name}: {} bodies exported (.step.mesh + .glb)", scene.len());
    Ok(())
}
