//! The engine synthesizer from the Win/Mac versions (src/audio.rs there),
//! copied as-is apart from the loop length, which is a parameter here.
//! Do not change the sound here alone: keep it in step with audio.rs.
#![allow(dead_code)]

use std::f32::consts::{PI, TAU};

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum EngineSound { TwoStroke250, TwoStroke125, FourStroke450, FourStroke250, VintageTwoStroke, VTwin, TwinTwoStroke, FourCylinder }

pub const RATE: u32 = 44_100;

struct Rng(u32);
impl Rng {
    fn next(&mut self) -> f32 {
        self.0 ^= self.0 << 13;
        self.0 ^= self.0 >> 17;
        self.0 ^= self.0 << 5;
        (self.0 as f32 / u32::MAX as f32) * 2.0 - 1.0
    }
}

impl Rng {
    /// Uniform in 0..1.
    fn unit(&mut self) -> f32 {
        self.next() * 0.5 + 0.5
    }
    /// Roughly normal, mean 0 and standard deviation 1.
    fn gauss(&mut self) -> f32 {
        (self.next() + self.next() + self.next() + self.next()) * 0.866
    }
}

/// Second-order filter (RBJ cookbook biquad).
#[derive(Clone, Copy)]
struct Biquad {
    b: [f32; 3],
    a: [f32; 2],
}

impl Biquad {
    fn new(b: [f32; 3], a0: f32, a1: f32, a2: f32) -> Biquad {
        Biquad {
            b: [b[0] / a0, b[1] / a0, b[2] / a0],
            a: [a1 / a0, a2 / a0],
        }
    }
    fn coeffs(f: f32, q: f32) -> (f32, f32) {
        let w = TAU * f.min(RATE as f32 * 0.45) / RATE as f32;
        (w.cos(), w.sin() / (2.0 * q))
    }
    /// Band-pass with 0 dB peak gain.
    fn band(f: f32, q: f32) -> Biquad {
        let (c, al) = Self::coeffs(f, q);
        Biquad::new([al, 0.0, -al], 1.0 + al, -2.0 * c, 1.0 - al)
    }
    fn low(f: f32) -> Biquad {
        let (c, al) = Self::coeffs(f, std::f32::consts::FRAC_1_SQRT_2);
        let b = (1.0 - c) * 0.5;
        Biquad::new([b, 2.0 * b, b], 1.0 + al, -2.0 * c, 1.0 - al)
    }
    fn high(f: f32) -> Biquad {
        let (c, al) = Self::coeffs(f, std::f32::consts::FRAC_1_SQRT_2);
        let b = (1.0 + c) * 0.5;
        Biquad::new([b, -2.0 * b, b], 1.0 + al, -2.0 * c, 1.0 - al)
    }
    fn run(&self, x: &[f32]) -> Vec<f32> {
        let (mut x1, mut x2, mut y1, mut y2) = (0.0, 0.0, 0.0, 0.0);
        x.iter()
            .map(|&x0| {
                let y0 = self.b[0] * x0 + self.b[1] * x1 + self.b[2] * x2
                    - self.a[0] * y1
                    - self.a[1] * y2;
                x2 = x1;
                x1 = x0;
                y2 = y1;
                y1 = y0;
                y0
            })
            .collect()
    }
}

/// Feedback comb filter: the exhaust pipe's echo.
fn comb(x: &[f32], delay_s: f32, g: f32) -> Vec<f32> {
    let d = ((delay_s * RATE as f32) as usize).max(1);
    let mut y = vec![0.0f32; x.len()];
    for i in 0..x.len() {
        y[i] = x[i] + if i >= d { g * y[i - d] } else { 0.0 };
    }
    y
}

fn std_dev(x: &[f32]) -> f32 {
    let m = x.iter().sum::<f32>() / x.len() as f32;
    (x.iter().map(|v| (v - m) * (v - m)).sum::<f32>() / x.len() as f32).sqrt()
}

/// Recipe for one engine's sound.
#[derive(Clone, Copy)]
pub struct Voice {
    pub two_stroke: bool,
    /// When each cylinder fires, as a fraction of the engine cycle.
    pub fires: &'static [f32],
    pub idle: f32,
    pub redline: f32,
    pub pulse_ms: f32,
    pub jitter: f32,
    /// Chance of skipping a firing when lightly loaded at low revs.
    pub misfire: f32,
    /// Pulse strength with the throttle shut (1 = wide open).
    pub base: f32,
    pub pulse_noise: f32,
    pub pipe_ms: f32,
    pub pipe_g: f32,
    /// (frequency, Q, gain) body resonances.
    pub formants: &'static [(f32, f32, f32)],
    /// Upper resonances that swell "on the pipe" in the powerband.
    pub pipe_formants: &'static [(f32, f32, f32)],
    pub powerband: (f32, f32),
    pub thump: f32,
    pub rasp: f32,
    pub rasp_hp: f32,
    pub intake: f32,
    pub intake_f: f32,
    pub whine: f32,
    pub whine_ratio: f32,
    pub lp: f32,
    pub drive: f32,
    pub mech: f32,
    pub mech_f: f32,
    /// Overrun pops when the throttle snaps shut.
    pub pops: f32,
}

const BASE: Voice = Voice {
    two_stroke: true,
    fires: &[0.0],
    idle: 1700.0,
    redline: 9800.0,
    pulse_ms: 1.4,
    jitter: 0.12,
    misfire: 0.0,
    base: 0.35,
    pulse_noise: 0.3,
    pipe_ms: 3.6,
    pipe_g: 0.55,
    formants: &[],
    pipe_formants: &[],
    powerband: (0.45, 0.8),
    thump: 0.6,
    rasp: 0.3,
    rasp_hp: 2500.0,
    intake: 0.0,
    intake_f: 900.0,
    whine: 0.0,
    whine_ratio: 3.1,
    lp: 9000.0,
    drive: 1.6,
    mech: 0.12,
    mech_f: 2200.0,
    pops: 0.0,
};

pub fn voice(e: EngineSound) -> Voice {
    match e {
        EngineSound::TwoStroke250 => Voice {
            misfire: 0.3,
            formants: &[(160.0, 1.2, 1.0), (520.0, 2.0, 0.8), (1250.0, 3.0, 0.5)],
            pipe_formants: &[(2300.0, 2.5, 0.6), (3600.0, 3.0, 0.35)],
            rasp: 0.45,
            thump: 0.45,
            drive: 2.2,
            ..BASE
        },
        EngineSound::TwoStroke125 => Voice {
            idle: 2200.0,
            redline: 13000.0,
            pulse_ms: 1.0,
            misfire: 0.25,
            pipe_ms: 2.6,
            pipe_g: 0.6,
            formants: &[(260.0, 1.4, 0.8), (780.0, 2.0, 0.9), (1700.0, 3.0, 0.6)],
            pipe_formants: &[(3000.0, 2.5, 0.7), (4700.0, 3.5, 0.4)],
            powerband: (0.55, 0.88),
            rasp: 0.55,
            thump: 0.3,
            drive: 2.4,
            lp: 11000.0,
            ..BASE
        },
        EngineSound::FourStroke450 => Voice {
            two_stroke: false,
            idle: 1600.0,
            redline: 10500.0,
            pulse_ms: 3.2,
            jitter: 0.16,
            pipe_ms: 5.5,
            pipe_g: 0.45,
            base: 0.3,
            mech: 0.07,
            formants: &[(95.0, 1.0, 1.4), (330.0, 1.8, 0.8), (900.0, 2.5, 0.35)],
            pipe_formants: &[(1500.0, 2.0, 0.35), (2600.0, 2.5, 0.2)],
            powerband: (0.2, 0.7),
            rasp: 0.2,
            rasp_hp: 1800.0,
            thump: 1.1,
            intake: 0.25,
            intake_f: 650.0,
            whine: 0.03,
            whine_ratio: 2.9,
            lp: 7000.0,
            drive: 1.8,
            pops: 0.25,
            ..BASE
        },
        EngineSound::FourStroke250 => Voice {
            two_stroke: false,
            idle: 1900.0,
            redline: 13500.0,
            pulse_ms: 2.4,
            pipe_ms: 4.4,
            pipe_g: 0.5,
            base: 0.3,
            mech: 0.07,
            formants: &[(130.0, 1.1, 1.1), (450.0, 1.8, 0.9), (1150.0, 2.5, 0.5)],
            pipe_formants: &[(2000.0, 2.2, 0.45), (3300.0, 3.0, 0.25)],
            powerband: (0.45, 0.9),
            rasp_hp: 2200.0,
            thump: 0.8,
            intake: 0.35,
            intake_f: 800.0,
            whine: 0.04,
            whine_ratio: 3.3,
            lp: 8500.0,
            drive: 2.0,
            pops: 0.15,
            ..BASE
        },
        EngineSound::VintageTwoStroke => Voice {
            idle: 1400.0,
            redline: 8000.0,
            pulse_ms: 2.0,
            misfire: 0.35,
            pipe_ms: 4.5,
            pipe_g: 0.35,
            base: 0.4,
            jitter: 0.18,
            formants: &[(120.0, 1.0, 1.2), (420.0, 1.5, 0.9), (1000.0, 2.0, 0.6)],
            pipe_formants: &[(1800.0, 2.0, 0.5), (2900.0, 2.5, 0.4)],
            powerband: (0.35, 0.75),
            rasp: 0.6,
            rasp_hp: 1800.0,
            thump: 0.7,
            drive: 2.8,
            lp: 7500.0,
            ..BASE
        },
        // uneven 270-degree firing
        EngineSound::VTwin => Voice {
            two_stroke: false,
            fires: &[0.0, 0.375],
            idle: 1300.0,
            redline: 9500.0,
            pulse_ms: 3.0,
            pipe_ms: 5.0,
            pipe_g: 0.45,
            base: 0.3,
            mech: 0.07,
            formants: &[(110.0, 1.0, 1.3), (380.0, 1.8, 0.8), (950.0, 2.5, 0.4)],
            pipe_formants: &[(1600.0, 2.0, 0.35), (2700.0, 2.5, 0.2)],
            powerband: (0.3, 0.8),
            rasp: 0.2,
            rasp_hp: 1800.0,
            thump: 1.0,
            intake: 0.25,
            intake_f: 600.0,
            whine: 0.03,
            lp: 7000.0,
            drive: 1.8,
            pops: 0.15,
            ..BASE
        },
        EngineSound::TwinTwoStroke => Voice {
            fires: &[0.0, 0.5],
            idle: 1600.0,
            redline: 11000.0,
            pulse_ms: 1.2,
            misfire: 0.2,
            pipe_ms: 3.2,
            formants: &[(220.0, 1.2, 0.9), (650.0, 2.0, 0.8), (1500.0, 3.0, 0.5)],
            pipe_formants: &[(2600.0, 2.5, 0.6), (4000.0, 3.0, 0.35)],
            powerband: (0.5, 0.85),
            rasp: 0.45,
            thump: 0.35,
            drive: 2.2,
            lp: 10000.0,
            ..BASE
        },
        EngineSound::FourCylinder => Voice {
            two_stroke: false,
            fires: &[0.0, 0.25, 0.5, 0.75],
            idle: 1400.0,
            redline: 14000.0,
            pulse_ms: 1.8,
            jitter: 0.06,
            pipe_ms: 3.0,
            pipe_g: 0.5,
            base: 0.3,
            mech: 0.06,
            formants: &[(180.0, 1.2, 0.9), (600.0, 2.0, 0.9), (1400.0, 2.5, 0.6)],
            pipe_formants: &[(2400.0, 2.5, 0.5), (3800.0, 3.0, 0.3)],
            powerband: (0.5, 0.95),
            rasp: 0.25,
            intake: 0.4,
            intake_f: 1100.0,
            whine: 0.03,
            lp: 9500.0,
            drive: 1.8,
            pops: 0.1,
            ..BASE
        },
    }
}

impl Voice {
    fn cycles_per_rev(&self) -> f32 {
        if self.two_stroke {
            1.0
        } else {
            0.5
        }
    }

    /// Render a seamless loop of the engine held at `rpm` with throttle `load`
    /// (0..1). Returns the loop's exact rpm and its samples (not yet
    /// normalised).
    pub fn render_loop(&self, rpm: f32, load: f32, seed: u32, secs: f32) -> (f32, Vec<f32>) {
        let rate = RATE as f32;
        let cpr = self.cycles_per_rev();
        let fc = rpm / 60.0 * cpr;
        let k = (fc * secs).round().max(3.0); // about `secs` of whole cycles
        let n = (k / fc * rate).round() as usize;
        let fc = k * rate / n as f32;
        let rpm = fc * 60.0 / cpr;
        let norm = ((rpm - self.idle) / (self.redline - self.idle)).clamp(0.0, 1.2);
        let mut rng = Rng(seed | 1);

        // firing pulses, wrapped around the loop
        let mut exc = vec![0.0f32; n];
        let mut rasp = vec![0.0f32; n];
        let tau = self.pulse_ms / 1000.0 * (1.0 - 0.45 * norm.min(1.0));
        let klen = ((self.pulse_ms / 1000.0 * 5.0 * rate) as usize).min(n);
        for c in 0..k as usize {
            for off in self.fires {
                if rng.unit() < self.misfire * (1.0 - load) * (1.0 - norm * 2.5).max(0.0) {
                    continue;
                }
                let pos = ((c as f32 + off) / fc * rate) as usize;
                let amp =
                    (self.base + (1.0 - self.base) * load) * (1.0 + self.jitter * rng.gauss());
                for j in 0..klen {
                    let t = j as f32 / rate;
                    let shape = (-t / tau).exp() * (1.0 - (-t / (tau * 0.12)).exp());
                    let noise = rng.gauss();
                    let i = (pos + j) % n;
                    exc[i] += amp * shape * (1.0 + self.pulse_noise * noise);
                    rasp[i] += amp * shape * noise;
                }
            }
        }
        let mean = exc.iter().sum::<f32>() / n as f32;
        exc.iter_mut().for_each(|v| *v -= mean);
        let mut noise: Vec<f32> = (0..n).map(|_| rng.gauss()).collect();

        // run the filters over two laps so the second lap is in steady state
        let twice = |v: &mut Vec<f32>| v.extend_from_within(..);
        twice(&mut exc);
        twice(&mut rasp);
        twice(&mut noise);
        let m = 2 * n;

        let pipe = comb(&exc, self.pipe_ms / 1000.0, self.pipe_g);
        let (lo, hi) = self.powerband;
        let pb = ((norm - lo) / (hi - lo)).clamp(0.0, 1.0) * load;
        let mut out = vec![0.0f32; m];
        let add = |out: &mut Vec<f32>, src: &[f32], g: f32| {
            for (o, s) in out.iter_mut().zip(src) {
                *o += g * s;
            }
        };
        for &(f, q, g) in self.formants {
            add(&mut out, &Biquad::band(f, q).run(&pipe), g);
        }
        for &(f, q, g) in self.pipe_formants {
            add(
                &mut out,
                &Biquad::band(f, q).run(&pipe),
                g * (0.25 + 1.6 * pb),
            );
        }
        add(&mut out, &Biquad::low(220.0).run(&exc), self.thump);
        let r = Biquad::high(self.rasp_hp).run(&rasp);
        add(&mut out, &r, self.rasp * (0.4 + 0.8 * load));
        if self.intake > 0.0 {
            add(
                &mut out,
                &Biquad::band(self.intake_f, 3.0).run(&rasp),
                self.intake * load,
            );
        }
        let sd = std_dev(&out[n..]);
        if self.whine > 0.0 {
            let cycles = (rpm / 60.0 * self.whine_ratio * n as f32 / rate).round();
            let g = self.whine * (0.3 + norm) * sd;
            for (i, o) in out.iter_mut().enumerate() {
                *o += g * (TAU * cycles * (i % n) as f32 / n as f32).sin();
            }
        }
        // mechanical clatter, pulsing once per revolution
        let mech = Biquad::band(self.mech_f, 1.5).run(&noise);
        let msd = std_dev(&mech[n..]).max(1e-9);
        let revs = k / cpr;
        for (i, o) in out.iter_mut().enumerate() {
            let rev = (TAU * revs * (i % n) as f32 / n as f32).sin();
            *o += self.mech * sd * mech[i] / msd * (0.6 + 0.4 * rev);
        }
        let out = Biquad::high(35.0).run(&out);
        let out = Biquad::low(self.lp).run(&out);
        (rpm, out[n..].to_vec())
    }
}

/// Level that 99.7 % of samples stay under.
pub fn loud_level(x: &[f32]) -> f32 {
    let mut a: Vec<f32> = x.iter().map(|v| v.abs()).collect();
    let i = ((a.len() as f32 * 0.997) as usize).min(a.len() - 1);
    a.select_nth_unstable_by(i, |p, q| p.total_cmp(q));
    a[i]
}

