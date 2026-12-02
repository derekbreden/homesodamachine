//! The lid's two filled cable seats, where the wiring places them (`tools/hsm/assembly-docs/src/
//! wiring/manifold-bank.json` and `rear-level-hook.json`): the front manifold bank, three low
//! U-floored seats for the eleven J1 and J2 leads, and the buttressed hook that holds reservoir
//! A's five level leads. Each is a section in the enclosure's XZ plane, extruded along Y over its
//! span.
use crate::P3;
use serde::Deserialize;
use std::sync::OnceLock;

/// The manifold bank: its section's origin on the lid's face, each seat's width, the lane
/// heights, its span, wall width, U-floor height, crown above roof and retaining lip.
#[derive(Clone, Debug, Deserialize)]
pub struct Bank {
    pub origin: P3,
    pub seat_depth: f64,
    pub seat_heights: Vec<f64>,
    pub span: f64,
    pub stock: f64,
    pub floor: f64,
    pub crown: f64,
    pub beak: f64,
}

impl Bank {
    pub fn width(&self) -> f64 {
        let n = self.seat_heights.len() as f64;
        (n + 1.) * self.stock + n * self.seat_depth
    }

    pub fn max_height(&self) -> f64 {
        let max_seat = self.seat_heights.iter().copied().fold(0.0_f64, f64::max);
        self.floor + max_seat + self.crown + self.beak
    }

    pub fn stock_bounds(&self, root: f64) -> [P3; 2] {
        let [x, y, z] = self.origin;
        [
            [x, y - self.span / 2., z - root],
            [x + self.width(), y + self.span / 2., z + self.max_height()],
        ]
    }
}

/// The level hook: one U-floored seat with its east 45-degree buttress.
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
