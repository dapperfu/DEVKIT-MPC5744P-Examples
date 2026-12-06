; ==========================================================================
; RGB_LED_Blink - the three colours of the RGB LED blink, in LLVM IR
;
; The LLVM IR counterpart of examples/basics/Hello_World_FreeRTOS, with the
; same timings:
;
;   LED          Pin    PIT channel   Blinks at   Changes every
;   red          PC11   0             0.5 Hz      1000 ms
;   green        PC12   1             1 Hz        500 ms
;   blue         PC13   2             2 Hz        250 ms
;
; One blink is the LED on and then off, so a LED that blinks at 1 Hz
; changes twice a second: every 500 ms.
;
; There is no RTOS and no interrupt here: each LED has one channel of the
; periodic interrupt timer (PIT_0). A channel counts down, sets its flag TIF
; when it reaches zero and starts again by itself. main() polls the three
; flags in turn and toggles a LED when its flag is set.
;
; Everything in this file is IR: the peripheral registers are reached with
; volatile loads and stores at their addresses (MPC5744P.h, the SIUL2, PIT_0,
; MC_CGM, MC_ME and PLLDIG registers). The startup code is not in IR. It is
; platform/MPC5744P/Startup_Code/startup.S, which sets up the stack and
; turns off the watchdog (SWT) and then calls main().
;
; Clocks: the system clock is 160 MHz from PLL0 (40 MHz crystal) and the PIT
; clock is the system clock / 4 = 40 MHz. The sequence is the one of the C
; examples' system160mhz() and PLL_160MHz().
;
; Register values were taken from the MPC5744P.h of the C examples. A
; read-modify-write (RMW) changes only the fields named here.
;
; Test HW:   DEVKIT-MPC5744P
; Fsys:      160 MHz PLL with 40 MHz crystal reference
; A LED is on when its pin is low.
; ==========================================================================

target datalayout = "E-m:e-p:32:32-Fn32-i64:64-n32"
target triple = "powerpc-unknown-unknown-eabi"

; Register addresses are the decimal values of the MPC5744P.h addresses,
; given in each comment in hexadecimal:
;   MC_ME   0xFFFB8000   GS 0x00, MCTL 0x04, DRUN_MC 0x2C, RUN_PC[0] 0x80,
;                        RUN_PC[1] 0x84, PCTL30 0xDE (PIT_0)
;   MC_CGM  0xFFFB0000   SC_DC0 0x7E8, AC3_SC 0x860, AC4_SC 0x880
;   PLLDIG  0xFFFB0100   PLL0DV 0x08, PLL1DV 0x28
;   PIT_0   0xFFF84000   MCR 0x00, TIMER[n] at 0x100 + 0x10 n:
;                        LDVAL +0x0, TCTRL +0x8, TFLG +0xC
;   SIUL2   0xFFFC0000   MSCR[n] at 0x240 + 4 n (PC11 = 43, PC12 = 44,
;                        PC13 = 45), GPDO[n] at 0x1300 + n (one byte each)

; --------------------------------------------------------------------------
; Memory access. Every access is volatile: the compiler keeps each one and
; never merges or reorders them.
; --------------------------------------------------------------------------

define internal i32 @read32(i32 %addr) alwaysinline {
entry:
  %p = inttoptr i32 %addr to ptr
  %v = load volatile i32, ptr %p, align 4
  ret i32 %v
}

define internal void @write32(i32 %addr, i32 %value) alwaysinline {
entry:
  %p = inttoptr i32 %addr to ptr
  store volatile i32 %value, ptr %p, align 4
  ret void
}

define internal i8 @read8(i32 %addr) alwaysinline {
entry:
  %p = inttoptr i32 %addr to ptr
  %v = load volatile i8, ptr %p, align 1
  ret i8 %v
}

define internal void @write8(i32 %addr, i8 %value) alwaysinline {
entry:
  %p = inttoptr i32 %addr to ptr
  store volatile i8 %value, ptr %p, align 1
  ret void
}

; Read-modify-write of a 32-bit register: the bits in %clear are cleared,
; then the bits in %set are set. The other bits are kept.
define internal void @rmw32(i32 %addr, i32 %clear, i32 %set) alwaysinline {
entry:
  %old = call i32 @read32(i32 %addr)
  %not_clear = xor i32 %clear, -1
  %kept = and i32 %old, %not_clear
  %new = or i32 %kept, %set
  call void @write32(i32 %addr, i32 %new)
  ret void
}

; The same for an 8-bit register
define internal void @rmw8(i32 %addr, i8 %clear, i8 %set) alwaysinline {
entry:
  %old = call i8 @read8(i32 %addr)
  %not_clear = xor i8 %clear, -1
  %kept = and i8 %old, %not_clear
  %new = or i8 %kept, %set
  call void @write8(i32 %addr, i8 %new)
  ret void
}

; --------------------------------------------------------------------------
; Clocks: peripheral gating and the 160 MHz system clock
; --------------------------------------------------------------------------

; The peripheral clocks are on in every run mode. PIT_0 gets its clock
; through PCTL30 (RUN_CFG 1 = RUN_PC[1]). This must be written before the
; mode transition in system_160mhz() takes effect.
define internal void @peripheral_clock_gating() {
entry:
  call void @write32(i32 4294672512, i32 0)     ; RUN_PC[0] = 0x00000000: no clock in any RUN mode
  call void @write32(i32 4294672516, i32 254)   ; RUN_PC[1] = 0x000000FE: clocks on in every RUN mode
  call void @rmw8(i32 4294672606, i8 7, i8 1)   ; PCTL30.RUN_CFG = 1 (bits 2:0)
  ret void
}

; Switches the system clock to PLL0 at 160 MHz; the PIT clock (the system
; clock / 4) is then 40 MHz.
define internal void @system_160mhz() {
entry:
  ; Peripheral bridge clock: sysclk / (3 + 1) = 40 MHz, the PIT clock
  call void @rmw32(i32 4294641640, i32 4128768, i32 196608)     ; SC_DC0.DIV = 3 (0x003F0000 / 0x00030000)
  call void @rmw32(i32 4294641640, i32 2147483648, i32 2147483648) ; SC_DC0.DE = 1 (0x80000000)

  ; PLL0 input: the 40 MHz crystal (AC3_SC.SELCTL = 1)
  call void @rmw32(i32 4294641760, i32 16777216, i32 16777216)   ; AC3_SC.SELCTL = 1 (0x01000000)

  ; PLL1 input: PLL0 PHI1 (AC4_SC.SELCTL = 3)
  call void @rmw32(i32 4294641792, i32 50331648, i32 50331648)   ; AC4_SC.SELCTL = 3 (0x03000000)

  ; PLL1 at the frequency of PLL0: RFDPHI 10, MFD 10
  call void @rmw32(i32 4294639912, i32 4128895, i32 655370)      ; PLL1DV: 0x003F007F cleared, 0x000A000A set

  ; PLL0 at 160 MHz from the 40 MHz crystal: 40 MHz * 16 / (1 * 4). RFDPHI1 4,
  ; RFDPHI 4, PREDIV 1, MFD 16
  call void @rmw32(i32 4294639880, i32 2017423487, i32 537137168) ; PLL0DV: 0x783F707F cleared, 0x20041010 set

  ; Run mode DRUN with PLL0 PHI as system clock (MC_ME.DRUN_MC = 0x00130072),
  ; then the mode transition: the key and the inverted key (MC_ME.MCTL)
  call void @write32(i32 4294672428, i32 1245298)               ; DRUN_MC = 0x00130072
  call void @write32(i32 4294672388, i32 805329648)              ; MCTL = 0x30005AF0 (key)
  call void @write32(i32 4294672388, i32 805348623)              ; MCTL = 0x3000A50F (inverted key)

  ; Wait until the mode transition is complete (GS.S_MTRANS = 0x08000000)
  br label %wait

wait:
  %gs = call i32 @read32(i32 4294672384)
  %mtrans = and i32 %gs, 134217728
  %busy = icmp ne i32 %mtrans, 0
  br i1 %busy, label %wait, label %done

done:
  ret void
}

; --------------------------------------------------------------------------
; The LED pins: outputs, LEDs on
; --------------------------------------------------------------------------

define internal void @led_pins_init() {
entry:
  ; Data first, so that a LED does not switch on when its pad becomes an output
  call void @write8(i32 4294710059, i8 0)       ; PC11 red: GPDO = 0, on
  call void @write8(i32 4294710060, i8 0)       ; PC12 green: GPDO = 0, on
  call void @write8(i32 4294710061, i8 0)       ; PC13 blue: GPDO = 0, on

  ; MSCR: SSS = 0 (GPIO), OBE = 1 (output), IBE = 0 (no input)
  call void @rmw32(i32 4294705900, i32 524303, i32 33554432)   ; PC11: clear 0x0008000F, set 0x02000000
  call void @rmw32(i32 4294705904, i32 524303, i32 33554432)   ; PC12
  call void @rmw32(i32 4294705908, i32 524303, i32 33554432)   ; PC13
  ret void
}

; --------------------------------------------------------------------------
; PIT_0: one channel for each LED
; --------------------------------------------------------------------------

; The load value of a channel is its period in clocks, less one. A channel
; counts from the load value down to 0, so one period is load + 1 clocks.
;   1000 ms: 40 000 000 clocks -> 39 999 999 (0x026259FF)
;    500 ms: 20 000 000 clocks -> 19 999 999 (0x01312CFF)
;    250 ms: 10 000 000 clocks ->  9 999 999 (0x0098967F)
define internal void @pit_init() {
entry:
  ; Enable the module: MCR.MDIS = 0
  call void @rmw32(i32 4294459392, i32 2, i32 0)

  ; The load values
  call void @write32(i32 4294459648, i32 39999999)   ; red: channel 0
  call void @write32(i32 4294459664, i32 19999999)   ; green: channel 1
  call void @write32(i32 4294459680, i32 9999999)    ; blue: channel 2

  ; Start the channels: TCTRL.TEN = 1. No interrupt (TIE stays 0).
  call void @rmw32(i32 4294459656, i32 0, i32 1)
  call void @rmw32(i32 4294459672, i32 0, i32 1)
  call void @rmw32(i32 4294459688, i32 0, i32 1)
  ret void
}

; If the channel's flag is set, clears it and toggles the LED. The flag is
; TFLG.TIF (bit 0), cleared by writing 1 to it.
define internal void @blink_when_expired(i32 %tflg, i32 %gpdo) alwaysinline {
entry:
  %flags = call i32 @read32(i32 %tflg)
  %tif = and i32 %flags, 1
  %expired = icmp ne i32 %tif, 0
  br i1 %expired, label %toggle, label %done

toggle:
  call void @write32(i32 %tflg, i32 1)           ; clear TIF
  %led = call i8 @read8(i32 %gpdo)
  %changed = xor i8 %led, 1                       ; change the LED
  call void @write8(i32 %gpdo, i8 %changed)
  br label %done

done:
  ret void
}

; --------------------------------------------------------------------------
; main: called by the startup code
; --------------------------------------------------------------------------

define i32 @main() {
entry:
  call void @peripheral_clock_gating()   ; takes effect at the mode transition below
  call void @system_160mhz()
  call void @led_pins_init()
  call void @pit_init()
  br label %loop

loop:
  call void @blink_when_expired(i32 4294459660, i32 4294710059)  ; red:   PIT 0 (TFLG 0xFFF8410C), PC11
  call void @blink_when_expired(i32 4294459676, i32 4294710060)  ; green: PIT 1 (TFLG 0xFFF8411C), PC12
  call void @blink_when_expired(i32 4294459692, i32 4294710061)  ; blue:  PIT 2 (TFLG 0xFFF8412C), PC13
  br label %loop
}
