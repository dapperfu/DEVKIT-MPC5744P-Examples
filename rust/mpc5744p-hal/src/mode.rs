//! Mode entry (MC_ME, MPC5744P RM ch. 59): operating modes, their clock and
//! power configuration, and peripheral clock gating.
//!
//! A mode's configuration (`DRUN_MC`, `RUN0_MC`, ...) selects the system
//! clock and which clock sources, flash and regulators run in it; it takes
//! effect on the next transition to that mode, which software requests by
//! writing `MCTL` twice with the target mode and the key `0x5AF0`/`0xA50F`
//! ([`ModeEntry::transition`]; the C examples' `MC_ME.MCTL.R = 0x30005AF0;
//! MC_ME.MCTL.R = 0x3000A50F; while (MC_ME.GS.B.S_MTRANS);`).
//!
//! Peripheral clocks are gated per mode: each peripheral's `PCTLn` selects one
//! of eight run configurations `RUN_PC[0..7]` and one of eight low power
//! configurations `LP_PC[0..7]`, which list the modes the peripheral runs in.

use crate::pac;

/// MC_ME operating modes (`MCTL[TARGET_MODE]`, `GS[S_CURRENT_MODE]`).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
#[repr(u8)]
pub enum Mode {
    /// Reset.
    Reset = 0x0,
    /// Test.
    Test = 0x1,
    /// Safe mode (entered on hardware faults or by software).
    Safe = 0x2,
    /// The mode after reset.
    Drun = 0x3,
    /// Run mode 0.
    Run0 = 0x4,
    /// Run mode 1.
    Run1 = 0x5,
    /// Run mode 2.
    Run2 = 0x6,
    /// Run mode 3.
    Run3 = 0x7,
    /// Halt.
    Halt0 = 0x8,
    /// Stop.
    Stop0 = 0xA,
}

impl Mode {
    /// The mode with code `bits`, if any.
    pub const fn from_bits(bits: u8) -> Option<Self> {
        Some(match bits {
            0x0 => Mode::Reset,
            0x1 => Mode::Test,
            0x2 => Mode::Safe,
            0x3 => Mode::Drun,
            0x4 => Mode::Run0,
            0x5 => Mode::Run1,
            0x6 => Mode::Run2,
            0x7 => Mode::Run3,
            0x8 => Mode::Halt0,
            0xA => Mode::Stop0,
            _ => return None,
        })
    }
}

/// System clock of a mode (`*_MC[SYSCLK]`).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
#[repr(u8)]
pub enum SysClk {
    /// 16 MHz internal RC oscillator.
    Irc = 0,
    /// External crystal oscillator (40 MHz on the DEVKIT).
    Xosc = 1,
    /// PLL0 PHI output.
    Pll0Phi = 2,
    /// PLL1 PHI output.
    Pll1Phi = 4,
    /// System clock disabled.
    Disabled = 15,
}

/// Flash state of a mode (`*_MC[FLAON]`).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
#[repr(u8)]
pub enum FlashMode {
    /// Powered down.
    PowerDown = 1,
    /// Low power.
    LowPower = 2,
    /// Normal.
    Normal = 3,
}

/// A mode configuration register value (`DRUN_MC`, `RUN0_MC`, `SAFE_MC`,
/// `STOP0_MC`, ...).
///
/// Bits (LSB 0): PWRLVL 30:28, PDO 23, MVRON 20, FLAON 17:16, PLL1ON 7,
/// PLL0ON 6, XOSCON 5, IRCON 4, SYSCLK 3:0.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct ModeConfig(u32);

impl ModeConfig {
    /// The usual base: main regulator and IRC on, flash in normal mode,
    /// IRC as system clock (`0x0013_0010`).
    pub const fn new() -> Self {
        Self(0).mvr(true).flash(FlashMode::Normal).irc(true).sysclk(SysClk::Irc)
    }
    /// From a raw register value.
    pub const fn from_bits(bits: u32) -> Self {
        Self(bits)
    }
    /// The raw register value.
    pub const fn bits(self) -> u32 {
        self.0
    }
    const fn bit(self, b: u32, on: bool) -> Self {
        Self(if on { self.0 | 1 << b } else { self.0 & !(1 << b) })
    }
    /// System clock source.
    pub const fn sysclk(self, clk: SysClk) -> Self {
        Self(self.0 & !0xF | clk as u32)
    }
    /// Internal RC oscillator on.
    pub const fn irc(self, on: bool) -> Self {
        self.bit(4, on)
    }
    /// External oscillator on.
    pub const fn xosc(self, on: bool) -> Self {
        self.bit(5, on)
    }
    /// PLL0 on.
    pub const fn pll0(self, on: bool) -> Self {
        self.bit(6, on)
    }
    /// PLL1 on.
    pub const fn pll1(self, on: bool) -> Self {
        self.bit(7, on)
    }
    /// Flash state.
    pub const fn flash(self, f: FlashMode) -> Self {
        Self(self.0 & !(3 << 16) | (f as u32) << 16)
    }
    /// Main voltage regulator on.
    pub const fn mvr(self, on: bool) -> Self {
        self.bit(20, on)
    }
    /// Output pads powered down.
    pub const fn pdo(self, on: bool) -> Self {
        self.bit(23, on)
    }
}

impl Default for ModeConfig {
    fn default() -> Self {
        Self::new()
    }
}

/// A set of modes, for `ME` (enabled modes) and the peripheral
/// configurations `RUN_PC[n]` and `LP_PC[n]`: bit `m` is the mode with code
/// `m` (RUN_PC: RESET 0 .. RUN3 7; LP_PC: HALT0 8, STOP0 10).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Modes(u32);

impl Modes {
    /// No mode.
    pub const NONE: Self = Self(0);
    /// Every run mode of `RUN_PC` (SAFE, DRUN and RUN0..3: `0xFE` with TEST).
    pub const ALL_RUN: Self = Self(0xFE);

    /// From a raw value.
    pub const fn from_bits(bits: u32) -> Self {
        Self(bits)
    }
    /// The raw value.
    pub const fn bits(self) -> u32 {
        self.0
    }
    /// Adds a mode.
    pub const fn with(self, m: Mode) -> Self {
        Self(self.0 | 1 << m as u32)
    }
}

/// Peripheral control registers `PCTLn` (MPC5744P RM Table 59-x, the numbers
/// the C examples use).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
#[repr(u8)]
pub enum Peripheral {
    /// PIT_0.
    Pit0 = 30,
    /// DMAMUX_0.
    Dmamux0 = 36,
    /// FlexCAN 2.
    Can2 = 77,
    /// FlexCAN 1.
    Can1 = 78,
    /// FlexCAN 0.
    Can0 = 79,
    /// LINFlexD_1.
    LinflexD1 = 91,
    /// DSPI_1.
    Spi1 = 98,
    /// ADC_1.
    Adc1 = 126,
    /// DMAMUX_1.
    Dmamux1 = 146,
    /// LINFlexD_0.
    LinflexD0 = 204,
    /// DSPI_2.
    Spi2 = 209,
    /// SGEN_0.
    Sgen0 = 239,
    /// eTimer_0.
    Etimer0 = 247,
    /// FlexPWM_0.
    FlexPwm0 = 255,
}

/// The `MCTL` keys.
const KEY: u32 = 0x5AF0;
const INVERTED_KEY: u32 = 0xA50F;

/// The MC_ME driver.
pub struct ModeEntry {
    me: pac::McMe,
}

impl ModeEntry {
    /// Takes MC_ME.
    pub fn new(me: pac::McMe) -> Self {
        Self { me }
    }

    /// The registers, for field-level accesses.
    pub fn regs(&self) -> &pac::mc_me::RegisterBlock {
        &self.me
    }

    /// Releases MC_ME.
    pub fn free(self) -> pac::McMe {
        self.me
    }

    /// Writes the configuration of `mode` (`<MODE>_MC.R = cfg`).
    ///
    /// # Panics
    ///
    /// For modes without a configuration register (RESET).
    pub fn configure(&mut self, mode: Mode, cfg: ModeConfig) {
        let me = &self.me;
        let bits = cfg.bits();
        match mode {
            Mode::Test => me.test_mc().write(|w| w.set(bits)),
            Mode::Safe => me.safe_mc().write(|w| w.set(bits)),
            Mode::Drun => me.drun_mc().write(|w| w.set(bits)),
            Mode::Run0 => me.run0_mc().write(|w| w.set(bits)),
            Mode::Run1 => me.run1_mc().write(|w| w.set(bits)),
            Mode::Run2 => me.run2_mc().write(|w| w.set(bits)),
            Mode::Run3 => me.run3_mc().write(|w| w.set(bits)),
            Mode::Halt0 => me.halt0_mc().write(|w| w.set(bits)),
            Mode::Stop0 => me.stop0_mc().write(|w| w.set(bits)),
            Mode::Reset => panic!("RESET has no mode configuration"),
        };
    }

    /// Enables modes (`ME.R = modes`).
    pub fn enable_modes(&mut self, modes: Modes) {
        self.me.me().write(|w| w.set(modes.bits()));
    }

    /// Writes run peripheral configuration `n` (`RUN_PC[n].R = modes`).
    pub fn set_run_pc(&mut self, n: usize, modes: Modes) {
        self.me.run_pc(n).write(|w| w.set(modes.bits()));
    }

    /// Writes low power peripheral configuration `n` (`LP_PC[n].R = modes`).
    pub fn set_lp_pc(&mut self, n: usize, modes: Modes) {
        self.me.lp_pc(n).write(|w| w.set(modes.bits()));
    }

    fn pctl(&self, p: Peripheral) -> *mut u8 {
        // The PCTL registers are bytes at 0xC0 + n with one layout (DBG_F,
        // LP_CFG, RUN_CFG); the PAC names each separately.
        (self.me.pctl30().as_ptr() as *mut u8).wrapping_sub(30).wrapping_add(p as usize)
    }

    /// Selects the run configuration of a peripheral
    /// (`PCTLn.B.RUN_CFG = run_pc`, read-modify-write).
    pub fn set_run_config(&mut self, p: Peripheral, run_pc: u8) {
        let r = self.pctl(p);
        // SAFETY: `r` is the PCTL byte of `p`.
        unsafe { r.write_volatile(r.read_volatile() & !0x07 | run_pc & 0x07) }
    }

    /// Writes a whole `PCTLn` (`PCTLn.R = bits`: RUN_CFG 2:0, LP_CFG 5:3,
    /// DBG_F 6).
    pub fn write_pctl(&mut self, p: Peripheral, bits: u8) {
        // SAFETY: `pctl` is the PCTL byte of `p`.
        unsafe { self.pctl(p).write_volatile(bits) }
    }

    /// Requests a transition to `mode` (the two `MCTL` writes with the key
    /// and the inverted key).
    pub fn request(&mut self, mode: Mode) {
        let m = (mode as u32) << 28;
        self.me.mctl().write(|w| w.set(m | KEY));
        self.me.mctl().write(|w| w.set(m | INVERTED_KEY));
    }

    /// Whether a mode transition is in progress (`GS[S_MTRANS]`).
    pub fn in_transition(&self) -> bool {
        self.me.gs().read().s_mtrans().bit()
    }

    /// Waits until no mode transition is in progress.
    pub fn wait_transition(&self) {
        while self.in_transition() {}
    }

    /// Requests a transition to `mode` and waits until it is done.
    pub fn transition(&mut self, mode: Mode) {
        self.request(mode);
        self.wait_transition();
    }

    /// The current mode code (`GS[S_CURRENT_MODE]`).
    pub fn current_mode_bits(&self) -> u8 {
        self.me.gs().read().s_current_mode().bits()
    }

    /// The current mode.
    pub fn current_mode(&self) -> Option<Mode> {
        Mode::from_bits(self.current_mode_bits())
    }

    /// Waits until the current mode is `mode`.
    pub fn wait_mode(&self, mode: Mode) {
        while self.current_mode_bits() != mode as u8 {}
    }

    /// Whether PLL0 is running (`GS[S_PLL0]`).
    pub fn pll0_on(&self) -> bool {
        self.me.gs().read().s_pll0().bit()
    }

    /// Enters STOP0 and returns once the core runs again (the C examples'
    /// `enter_STOP_mode()`).
    pub fn enter_stop(&mut self) {
        self.transition(Mode::Stop0);
    }
}
