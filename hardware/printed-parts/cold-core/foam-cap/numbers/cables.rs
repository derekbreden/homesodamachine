//! The lid's two filled cable seats, where the wiring places them (`tools/hsm/assembly-docs/src/
//! wiring/manifold-bank.json` and `rear-level-hook.json`): the front manifold bank, a stacked
//! round-bundle U-cradle for the PET-braided J1 and J2 manifold trunks (plus bare J2-FAN), and
//! the buttressed hook that holds reservoir A's five bare level leads. Each is a section in the
//! enclosure's XZ plane, extruded along Y over its span.
use crate::P3;
use serde::Deserialize;
use std::sync::OnceLock;

/// The front manifold bank: a stacked open-top U-cradle with semicircular R = bore_width / 2
/// floor, opposed 45-degree support-free snap beaks, and 45-degree exterior root feet.
#[derive(Clone, Debug, Deserialize)]
pub struct Bank {
    pub origin: P3,
    pub bore_width: f64,
    pub seat_height: f64,
    pub span: f64,
    pub stock: f64,
    pub floor: f64,
    pub beak: f64,
    pub beak_land: f64,
    pub west_foot: f64,
    pub east_foot: f64,
    #[serde(default)]
    pub bundles: Vec<String>,
    #[serde(default)]
    pub loose_leads: Vec<String>,
}

impl Bank {
    /// Core wall-to-wall width excluding exterior 45-degree root feet.
    pub fn width(&self) -> f64 {
        2. * self.stock + self.bore_width
    }

    /// World X centre of the stacked U-cradle bore.
    pub fn centre_x(&self) -> f64 {
        self.origin[0] + self.stock + self.bore_width / 2.
    }

    /// World Z centre of the lower semicircular floor (J1 sleeved trunk seat).
    pub fn lower_seat_z(&self) -> f64 {
        self.origin[2] + self.floor + self.bore_width / 2.
    }

    /// Overall height above the lid deck to the top of the opposed lead-in beaks.
    pub fn max_height(&self) -> f64 {
        self.floor + self.seat_height + 2. * self.beak + self.beak_land
    }

    /// Bounding box in appliance coordinates including exterior root feet and `root` sink into lid.
    pub fn stock_bounds(&self, root: f64) -> [P3; 2] {
        let [x, y, z] = self.origin;
        [
            [x - self.west_foot, y - self.span / 2., z - root],
            [x + self.width() + self.east_foot, y + self.span / 2., z + self.max_height()],
        ]
    }
}

/// The level hook: one U-floored seat with its east 45-degree buttress for bare 5P J6 ribbon.
#[derive(Clone, Copy, Debug, Deserialize)]
pub struct Hook {
    pub origin: P3,
    pub seat_depth: f64,
    pub seat_height: f64,
    pub span: f64,
    pub stock: f64,
    pub floor: f64,
    pub crown: f64,
    pub beak: f64,
    pub east_buttress: f64,
}

impl Hook {
    pub fn total_width(&self) -> f64 {
        2. * self.stock + self.seat_depth + self.east_buttress
    }

    pub fn height(&self) -> f64 {
        self.floor + self.seat_height + self.crown + self.beak
    }

    pub fn stock_bounds(&self, root: f64) -> [P3; 2] {
        let [x, y, z] = self.origin;
        [
            [x, y - self.span / 2., z - root],
            [x + self.total_width(), y + self.span / 2., z + self.height()],
        ]
    }
}

pub fn manifold_bank() -> &'static Bank {
    static SITE: OnceLock<Bank> = OnceLock::new();
    SITE.get_or_init(|| {
        serde_json::from_str(include_str!("../../../../../tools/hsm/assembly-docs/src/wiring/manifold-bank.json"))
            .expect("the manifold bank's site parses")
    })
}

pub fn level_hook() -> Hook {
    static SITE: OnceLock<Hook> = OnceLock::new();
    *SITE.get_or_init(|| {
        serde_json::from_str(include_str!("../../../../../tools/hsm/assembly-docs/src/wiring/rear-level-hook.json"))
            .expect("the reservoir A level hook's site parses")
    })
}
