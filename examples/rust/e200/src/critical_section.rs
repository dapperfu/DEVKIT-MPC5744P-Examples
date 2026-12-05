//! `critical-section` implementation for a single e200 core.

use critical_section::{set_impl, Impl, RawRestoreState};

use crate::interrupt;

struct SingleCoreCriticalSection;
set_impl!(SingleCoreCriticalSection);

unsafe impl Impl for SingleCoreCriticalSection {
    unsafe fn acquire() -> RawRestoreState {
        let was_enabled = interrupt::is_enabled();
        interrupt::disable();
        was_enabled
    }

    unsafe fn release(was_enabled: RawRestoreState) {
        // Only re-enable if interrupts were enabled before the section.
        if was_enabled {
            unsafe { interrupt::enable() }
        }
    }
}
