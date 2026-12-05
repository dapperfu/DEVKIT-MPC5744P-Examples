//! XCP server (slave) for classic CAN: calibration and dynamic DAQ.
//!
//! Rust version of the server the C applications take from the xcp-tooling
//! project (`xcp/xcp_core.c` in `examples/applications/*`), in the
//! configuration of `Buttons_Pot_CAN_MPC5744P` (`include/xcp_cfg.h`): one
//! packet per CAN frame (`MAX_CTO` = `MAX_DTO` = 8), a DAQ timestamp of four
//! bytes in the first ODT of a list, no lock. The command set, the responses
//! and the error codes are those of the C server. Multi-byte protocol fields
//! are in the target's byte order (Motorola here), as XCP specifies and
//! CONNECT announces.
//!
//! The server owns no hardware. A [`Port`] sends its packets, gives the DAQ
//! timestamp and says which memory the master may read and write;
//! [`Server::command`] takes each command packet that arrived and
//! [`Server::event`] samples the running DAQ lists of an event channel. Both
//! must run in the same context (the main loop), as there is no lock.
//!
//! Differences from the C server:
//!
//! - There is no `xcp_symbols` linker section: the event channels are given
//!   to [`Server::new`].
//! - A DAQ list that was selected, changed to hold more than fits a packet
//!   and then started with START_STOP_SYNCH overruns the packet buffer in C.
//!   Here the packet ends with the last entry that fits.

/// Largest command or response packet: one classic CAN frame.
pub const MAX_CTO: usize = 8;
/// Largest DAQ packet: one classic CAN frame.
pub const MAX_DTO: usize = 8;
/// Size of the timestamp in the first ODT of a DAQ list.
const TS_SIZE: usize = 4;
/// Largest ODT entry: what fits beside the PID and the timestamp.
const MAX_ENTRY_SIZE: u8 = (MAX_DTO - 1 - TS_SIZE) as u8;
/// ASAM unit code of the timestamp: 3 = 1 us.
const TIMESTAMP_UNIT: u8 = 3;
/// Timestamp ticks per unit.
const TIMESTAMP_TICKS: u16 = 1;

// Command codes (ASAM MCD-1 XCP, the numbers of pyxcp's Command enum).
const CC_CONNECT: u8 = 0xFF;
const CC_DISCONNECT: u8 = 0xFE;
const CC_GET_STATUS: u8 = 0xFD;
const CC_SYNCH: u8 = 0xFC;
const CC_GET_COMM_MODE_INFO: u8 = 0xFB;
const CC_GET_ID: u8 = 0xFA;
const CC_SET_REQUEST: u8 = 0xF9;
const CC_GET_SEED: u8 = 0xF8;
const CC_UNLOCK: u8 = 0xF7;
const CC_SET_MTA: u8 = 0xF6;
const CC_UPLOAD: u8 = 0xF5;
const CC_SHORT_UPLOAD: u8 = 0xF4;
const CC_BUILD_CHECKSUM: u8 = 0xF3;
const CC_TRANSPORT_LAYER_CMD: u8 = 0xF2;
const CC_USER_CMD: u8 = 0xF1;
const CC_DOWNLOAD: u8 = 0xF0;
const CC_DOWNLOAD_NEXT: u8 = 0xEF;
const CC_DOWNLOAD_MAX: u8 = 0xEE;
const CC_SHORT_DOWNLOAD: u8 = 0xED;
const CC_MODIFY_BITS: u8 = 0xEC;
const CC_SET_CAL_PAGE: u8 = 0xEB;
const CC_GET_CAL_PAGE: u8 = 0xEA;
const CC_GET_PAG_PROCESSOR_INFO: u8 = 0xE9;
const CC_GET_SEGMENT_INFO: u8 = 0xE8;
const CC_GET_PAGE_INFO: u8 = 0xE7;
const CC_SET_SEGMENT_MODE: u8 = 0xE6;
const CC_GET_SEGMENT_MODE: u8 = 0xE5;
const CC_COPY_CAL_PAGE: u8 = 0xE4;
const CC_CLEAR_DAQ_LIST: u8 = 0xE3;
const CC_SET_DAQ_PTR: u8 = 0xE2;
const CC_WRITE_DAQ: u8 = 0xE1;
const CC_SET_DAQ_LIST_MODE: u8 = 0xE0;
const CC_GET_DAQ_LIST_MODE: u8 = 0xDF;
const CC_START_STOP_DAQ_LIST: u8 = 0xDE;
const CC_START_STOP_SYNCH: u8 = 0xDD;
const CC_GET_DAQ_CLOCK: u8 = 0xDC;
const CC_READ_DAQ: u8 = 0xDB;
const CC_GET_DAQ_PROCESSOR_INFO: u8 = 0xDA;
const CC_GET_DAQ_RESOLUTION_INFO: u8 = 0xD9;
const CC_GET_DAQ_LIST_INFO: u8 = 0xD8;
const CC_GET_DAQ_EVENT_INFO: u8 = 0xD7;
const CC_FREE_DAQ: u8 = 0xD6;
const CC_ALLOC_DAQ: u8 = 0xD5;
const CC_ALLOC_ODT: u8 = 0xD4;
const CC_ALLOC_ODT_ENTRY: u8 = 0xD3;
const CC_PROGRAM_START: u8 = 0xD2;
const CC_PROGRAM_VERIFY: u8 = 0xC8;
const CC_WRITE_DAQ_MULTIPLE: u8 = 0xC7;
const CC_TIME_CORRELATION_PROPERTIES: u8 = 0xC6;

const PID_RES: u8 = 0xFF;
const PID_ERR: u8 = 0xFE;

const ERR_CMD_SYNCH: u8 = 0x00;
const ERR_CMD_UNKNOWN: u8 = 0x20;
const ERR_CMD_SYNTAX: u8 = 0x21;
const ERR_OUT_OF_RANGE: u8 = 0x22;
const ERR_WRITE_PROTECTED: u8 = 0x23;
const ERR_ACCESS_DENIED: u8 = 0x24;
const ERR_PAGE_NOT_VALID: u8 = 0x26;
const ERR_MODE_NOT_VALID: u8 = 0x27;
const ERR_SEQUENCE: u8 = 0x29;
const ERR_DAQ_CONFIG: u8 = 0x2A;
const ERR_MEMORY_OVERFLOW: u8 = 0x30;
const ERR_RESOURCE_TEMPORARY_NOT_ACCESSIBLE: u8 = 0x33;

// DAQ list mode bits (SET_DAQ_LIST_MODE, GET_DAQ_LIST_MODE).
const DAQ_MODE_SELECTED: u8 = 0x01;
const DAQ_MODE_DIRECTION: u8 = 0x02;
const DAQ_MODE_TIMESTAMP: u8 = 0x10;
const DAQ_MODE_PID_OFF: u8 = 0x20;
const DAQ_MODE_RUNNING: u8 = 0x40;

const RESOURCE_CAL_PAG: u8 = 0x01;
const RESOURCE_DAQ: u8 = 0x04;

/// An event channel, as GET_DAQ_EVENT_INFO describes it.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Event {
    /// The name the master shows.
    pub name: &'static str,
    /// Cycle time in `unit`, 0 for a sporadic event.
    pub cycle: u8,
    /// ASAM unit code of `cycle`: 6 = 1 ms.
    pub unit: u8,
}

/// What the server needs from the program around it.
pub trait Port {
    /// Sends one response or DAQ packet of up to [`MAX_DTO`] bytes. The
    /// server does not learn whether it was sent.
    fn send(&mut self, packet: &[u8]);

    /// The DAQ timestamp, in microseconds.
    fn timestamp(&mut self) -> u32;

    /// Whether the master may read `len` bytes at `addr`. The server reads
    /// whatever this allows, so only memory that is safe to read byte by
    /// byte may be allowed.
    fn read_allowed(&self, addr: u32, len: u32) -> bool;

    /// Whether the master may write `len` bytes at `addr`. The server writes
    /// whatever this allows.
    fn write_allowed(&self, addr: u32, len: u32) -> bool;
}

#[derive(Clone, Copy)]
struct Entry {
    addr: u32,
    size: u8,
}

#[derive(Clone, Copy)]
struct Odt {
    first_entry: u16,
    n_entries: u8,
}

#[derive(Clone, Copy)]
struct Daq {
    event: u16,
    first_odt: u8,
    n_odt: u8,
    /// `DAQ_MODE_*`
    mode: u8,
    prescaler: u8,
    ps_count: u8,
}

const NO_DAQ: Daq = Daq { event: 0, first_odt: 0, n_odt: 0, mode: 0, prescaler: 0, ps_count: 0 };

/// The XCP server, with a pool of `DAQ` DAQ lists, `ODT` ODTs (all lists
/// together, at most 252) and `ENTRY` ODT entries (all ODTs together) for the
/// master to allocate.
pub struct Server<const DAQ: usize, const ODT: usize, const ENTRY: usize> {
    station_id: &'static str,
    events: &'static [Event],

    connected: bool,
    /// SET_REQUEST bits reported by GET_STATUS.
    session: u8,
    /// Number of running DAQ lists.
    running: u8,
    /// Memory transfer address.
    mta: u32,

    n_daq: u16,
    n_odt: u16,
    n_entry: u16,
    /// SET_DAQ_PTR cursor.
    wr_entry: u16,
    wr_end: u16,

    daq: [Daq; DAQ],
    odt: [Odt; ODT],
    entry: [Entry; ENTRY],
}

fn get16(p: &[u8]) -> u16 {
    u16::from_ne_bytes([p[0], p[1]])
}

fn get32(p: &[u8]) -> u32 {
    u32::from_ne_bytes([p[0], p[1], p[2], p[3]])
}

fn put16(p: &mut [u8], v: u16) {
    p[..2].copy_from_slice(&v.to_ne_bytes());
}

fn put32(p: &mut [u8], v: u32) {
    p[..4].copy_from_slice(&v.to_ne_bytes());
}

/// An error response when the command packet is shorter than `n` bytes.
fn need(c: &[u8], n: usize) -> Result<(), u8> {
    if c.len() < n { Err(ERR_CMD_SYNTAX) } else { Ok(()) }
}

/// Copies memory at `addr` into `out`.
///
/// # Safety
///
/// The port must have allowed reading `out.len()` bytes at `addr`.
unsafe fn read_mem(addr: u32, out: &mut [u8]) {
    for (i, b) in out.iter_mut().enumerate() {
        // SAFETY: inside the range the port allowed. Volatile, as the bytes
        // are another part of the program's variables.
        *b = unsafe { (addr.wrapping_add(i as u32) as usize as *const u8).read_volatile() };
    }
}

/// Copies `data` to memory at `addr`.
///
/// # Safety
///
/// The port must have allowed writing `data.len()` bytes at `addr`.
unsafe fn write_mem(addr: u32, data: &[u8]) {
    for (i, &b) in data.iter().enumerate() {
        // SAFETY: inside the range the port allowed.
        unsafe { (addr.wrapping_add(i as u32) as usize as *mut u8).write_volatile(b) };
    }
}

impl<const DAQ: usize, const ODT: usize, const ENTRY: usize> Server<DAQ, ODT, ENTRY> {
    /// A server that is not connected. `station_id` is what GET_ID returns
    /// (the A2L file's name without path); `events` are the event channels,
    /// numbered in this order. Without any, one unnamed channel is reported.
    pub const fn new(station_id: &'static str, events: &'static [Event]) -> Self {
        // The absolute ODT number is the PID, and 0xFC..0xFF are taken.
        assert!(ODT <= 252 && DAQ <= 0xFFFF && ENTRY <= 0xFFFF && events.len() <= 255);
        Self {
            station_id,
            events,
            connected: false,
            session: 0,
            running: 0,
            mta: 0,
            n_daq: 0,
            n_odt: 0,
            n_entry: 0,
            wr_entry: 0,
            wr_end: 0,
            daq: [NO_DAQ; DAQ],
            odt: [Odt { first_entry: 0, n_entries: 0 }; ODT],
            entry: [Entry { addr: 0, size: 0 }; ENTRY],
        }
    }

    /// The number of the event channel with this name, or 0 if there is
    /// none (`xcp_event_by_name()`).
    pub fn event_by_name(&self, name: &str) -> u16 {
        self.events.iter().position(|e| e.name == name).unwrap_or(0) as u16
    }

    /// Whether a master is connected.
    pub fn is_connected(&self) -> bool {
        self.connected
    }

    /// The number of running DAQ lists.
    pub fn daq_running(&self) -> u8 {
        self.running
    }

    /// The master is gone: stops the DAQ lists and ends the session
    /// (`xcp_disconnect()`).
    pub fn disconnect(&mut self) {
        self.daq_stop_all();
        self.connected = false;
    }

    fn event_count(&self) -> u16 {
        if self.events.is_empty() { 1 } else { self.events.len() as u16 }
    }

    fn daq_free(&mut self) {
        self.running = 0;
        self.n_daq = 0;
        self.n_odt = 0;
        self.n_entry = 0;
        self.wr_entry = 0;
        self.wr_end = 0;
    }

    fn daq_stop_all(&mut self) {
        for d in &mut self.daq[..self.n_daq as usize] {
            d.mode &= !(DAQ_MODE_RUNNING | DAQ_MODE_SELECTED);
        }
        self.running = 0;
    }

    /// A list can be started when each of its ODTs fits into one packet.
    fn daq_valid(&self, d: usize) -> bool {
        let d = &self.daq[d];
        for o in 0..d.n_odt as usize {
            let odt = &self.odt[d.first_odt as usize + o];
            let mut len = 1;
            if o == 0 && d.mode & DAQ_MODE_TIMESTAMP != 0 {
                len += TS_SIZE;
            }
            for e in 0..odt.n_entries as usize {
                len += self.entry[odt.first_entry as usize + e].size as usize;
            }
            if len > MAX_DTO {
                return false;
            }
        }
        true
    }

    fn daq_start(&mut self, d: usize) {
        let d = &mut self.daq[d];
        if d.mode & DAQ_MODE_RUNNING == 0 {
            d.mode |= DAQ_MODE_RUNNING;
            d.ps_count = 0;
            self.running += 1;
        }
    }

    fn daq_stop(&mut self, d: usize) {
        let d = &mut self.daq[d];
        if d.mode & DAQ_MODE_RUNNING != 0 {
            d.mode &= !DAQ_MODE_RUNNING;
            self.running -= 1;
        }
    }

    /// Samples and sends the running DAQ lists of event channel `event`
    /// (`xcp_event()`).
    pub fn event(&mut self, port: &mut impl Port, event: u16) {
        if self.running == 0 {
            return;
        }
        let ts = port.timestamp();
        for i in 0..self.n_daq as usize {
            let d = &mut self.daq[i];
            if d.mode & DAQ_MODE_RUNNING == 0 || d.event != event {
                continue;
            }
            d.ps_count = d.ps_count.wrapping_add(1);
            if d.ps_count < d.prescaler {
                continue;
            }
            d.ps_count = 0;
            let d = *d;
            for o in 0..d.n_odt as usize {
                let odt = self.odt[d.first_odt as usize + o];
                let mut pkt = [0u8; MAX_DTO];
                let mut len = 1;
                pkt[0] = (d.first_odt as usize + o) as u8;
                if o == 0 && d.mode & DAQ_MODE_TIMESTAMP != 0 {
                    put32(&mut pkt[len..], ts);
                    len += TS_SIZE;
                }
                for e in 0..odt.n_entries as usize {
                    let en = self.entry[odt.first_entry as usize + e];
                    let end = len + en.size as usize;
                    if end > MAX_DTO {
                        break;
                    }
                    // SAFETY: WRITE_DAQ stored only what the port allowed.
                    unsafe { read_mem(en.addr, &mut pkt[len..end]) };
                    len = end;
                }
                port.send(&pkt[..len]);
            }
        }
    }

    /// Runs one command packet from the master and sends the response
    /// (`xcp_command()`). Only CONNECT is answered while not connected.
    pub fn command(&mut self, port: &mut impl Port, c: &[u8]) {
        if c.is_empty() {
            return;
        }
        let mut r = [0u8; MAX_CTO];
        let result = if c[0] == CC_CONNECT {
            self.connect(c, &mut r)
        } else if !self.connected {
            // Not connected: stay silent, as the standard requires.
            return;
        } else {
            self.connected_command(port, c, &mut r)
        };
        match result {
            Ok(len) => {
                r[0] = PID_RES;
                port.send(&r[..len]);
            }
            Err(err) => {
                r[0] = PID_ERR;
                r[1] = err;
                port.send(&r[..2]);
            }
        }
    }

    fn connect(&mut self, c: &[u8], r: &mut [u8; MAX_CTO]) -> Result<usize, u8> {
        need(c, 2)?;
        self.daq_stop_all();
        self.daq_free();
        self.connected = true;
        self.mta = 0;
        r[1] = RESOURCE_CAL_PAG | RESOURCE_DAQ;
        r[2] = cfg!(target_endian = "big") as u8; // bit 0 byte order, AG = BYTE
        r[3] = MAX_CTO as u8;
        put16(&mut r[4..], MAX_DTO as u16);
        r[6] = 1; // protocol layer version
        r[7] = 1; // transport layer version
        Ok(8)
    }

    /// Stores one ODT entry at the SET_DAQ_PTR cursor (WRITE_DAQ and each
    /// element of WRITE_DAQ_MULTIPLE).
    fn write_daq(&mut self, port: &impl Port, size: u8, addr: u32) -> Result<(), u8> {
        if self.wr_entry >= self.wr_end {
            return Err(ERR_SEQUENCE);
        }
        if self.running != 0 {
            return Err(ERR_DAQ_CONFIG);
        }
        if size > MAX_ENTRY_SIZE {
            return Err(ERR_OUT_OF_RANGE);
        }
        if !port.read_allowed(addr, size as u32) {
            return Err(ERR_ACCESS_DENIED);
        }
        self.entry[self.wr_entry as usize] = Entry { addr, size };
        self.wr_entry += 1;
        Ok(())
    }

    /// The DAQ list number of a command, checked against the allocated lists.
    fn daq_number(&self, c: &[u8]) -> Result<usize, u8> {
        let d = get16(&c[2..]);
        if d >= self.n_daq { Err(ERR_OUT_OF_RANGE) } else { Ok(d as usize) }
    }

    /// Every command but CONNECT. `Ok` is the length of the response in `r`,
    /// `Err` the error code.
    fn connected_command(&mut self, port: &mut impl Port, c: &[u8], r: &mut [u8; MAX_CTO]) -> Result<usize, u8> {
        match c[0] {
            CC_DISCONNECT => {
                self.daq_stop_all();
                self.connected = false;
                Ok(1)
            }

            CC_GET_STATUS => {
                r[1] = (if self.running != 0 { 0x40 } else { 0x00 }) | self.session;
                // r[2]: nothing protected
                Ok(6)
            }

            CC_SYNCH => Err(ERR_CMD_SYNCH),

            CC_GET_COMM_MODE_INFO => {
                r[7] = 0x10; // driver version 1.0
                Ok(8)
            }

            CC_GET_ID => {
                need(c, 2)?;
                if c[1] <= 1 {
                    // 0: ASCII id, 1: A2L name without path. UPLOAD reads it.
                    self.mta = self.station_id.as_ptr() as u32;
                    put32(&mut r[4..], self.station_id.len() as u32);
                }
                Ok(8)
            }

            CC_SET_MTA => {
                need(c, 8)?;
                self.mta = get32(&c[4..]);
                Ok(1)
            }

            CC_UPLOAD | CC_SHORT_UPLOAD => {
                need(c, if c[0] == CC_UPLOAD { 2 } else { 8 })?;
                let n = c[1] as usize;
                if n > MAX_CTO - 1 {
                    return Err(ERR_OUT_OF_RANGE);
                }
                if c[0] == CC_SHORT_UPLOAD {
                    self.mta = get32(&c[4..]);
                }
                if !port.read_allowed(self.mta, n as u32) {
                    return Err(ERR_ACCESS_DENIED);
                }
                // SAFETY: the port allowed the read.
                unsafe { read_mem(self.mta, &mut r[1..1 + n]) };
                self.mta = self.mta.wrapping_add(n as u32);
                Ok(1 + n)
            }

            CC_BUILD_CHECKSUM => {
                need(c, 8)?;
                let n = get32(&c[4..]);
                if !port.read_allowed(self.mta, n) {
                    return Err(ERR_ACCESS_DENIED);
                }
                let mut sum: u32 = 0;
                for _ in 0..n {
                    let mut b = [0u8];
                    // SAFETY: the port allowed the read.
                    unsafe { read_mem(self.mta, &mut b) };
                    sum = sum.wrapping_add(b[0] as u32);
                    self.mta = self.mta.wrapping_add(1);
                }
                r[1] = 0x01; // XCP_ADD_11
                put32(&mut r[4..], sum & 0xFF);
                Ok(8)
            }

            CC_DOWNLOAD | CC_SHORT_DOWNLOAD => {
                let header = if c[0] == CC_DOWNLOAD { 2 } else { 8 };
                need(c, header)?;
                let n = c[1] as usize;
                if n > MAX_CTO - header {
                    return Err(ERR_OUT_OF_RANGE);
                }
                need(c, header + n)?;
                if c[0] == CC_SHORT_DOWNLOAD {
                    self.mta = get32(&c[4..]);
                }
                if !port.write_allowed(self.mta, n as u32) {
                    return Err(ERR_WRITE_PROTECTED);
                }
                // SAFETY: the port allowed the write.
                unsafe { write_mem(self.mta, &c[header..header + n]) };
                self.mta = self.mta.wrapping_add(n as u32);
                Ok(1)
            }

            CC_SET_CAL_PAGE => {
                // A single page: segment 0, page 0.
                need(c, 4)?;
                if c[2] != 0 || c[3] != 0 {
                    return Err(ERR_OUT_OF_RANGE);
                }
                Ok(1)
            }

            CC_GET_CAL_PAGE => Ok(4),

            // ---- DAQ ----
            CC_FREE_DAQ => {
                self.daq_free();
                Ok(1)
            }

            CC_ALLOC_DAQ => {
                need(c, 4)?;
                let n = get16(&c[2..]);
                if self.n_daq != 0 || self.n_odt != 0 {
                    return Err(ERR_SEQUENCE);
                }
                if n as usize > DAQ {
                    return Err(ERR_MEMORY_OVERFLOW);
                }
                for d in &mut self.daq[..n as usize] {
                    *d = Daq { prescaler: 1, ..NO_DAQ };
                }
                self.n_daq = n;
                Ok(1)
            }

            CC_ALLOC_ODT => {
                need(c, 5)?;
                let d = self.daq_number(c)?;
                let n = c[4];
                if self.daq[d].n_odt != 0 || self.n_entry != 0 {
                    return Err(ERR_SEQUENCE);
                }
                if self.n_odt as usize + n as usize > ODT {
                    return Err(ERR_MEMORY_OVERFLOW);
                }
                self.daq[d].first_odt = self.n_odt as u8;
                self.daq[d].n_odt = n;
                for o in &mut self.odt[self.n_odt as usize..][..n as usize] {
                    *o = Odt { first_entry: 0, n_entries: 0 };
                }
                self.n_odt += n as u16;
                Ok(1)
            }

            CC_ALLOC_ODT_ENTRY => {
                need(c, 6)?;
                let d = self.daq_number(c)?;
                let n = c[5];
                if c[4] >= self.daq[d].n_odt {
                    return Err(ERR_OUT_OF_RANGE);
                }
                let o = self.daq[d].first_odt as usize + c[4] as usize;
                if self.odt[o].n_entries != 0 {
                    return Err(ERR_SEQUENCE);
                }
                if self.n_entry as usize + n as usize > ENTRY {
                    return Err(ERR_MEMORY_OVERFLOW);
                }
                self.odt[o] = Odt { first_entry: self.n_entry, n_entries: n };
                for e in &mut self.entry[self.n_entry as usize..][..n as usize] {
                    *e = Entry { addr: 0, size: 0 };
                }
                self.n_entry += n as u16;
                Ok(1)
            }

            CC_SET_DAQ_PTR => {
                need(c, 6)?;
                let d = self.daq_number(c)?;
                if c[4] >= self.daq[d].n_odt {
                    return Err(ERR_OUT_OF_RANGE);
                }
                let odt = self.odt[self.daq[d].first_odt as usize + c[4] as usize];
                if c[5] >= odt.n_entries {
                    return Err(ERR_OUT_OF_RANGE);
                }
                self.wr_entry = odt.first_entry + c[5] as u16;
                self.wr_end = odt.first_entry + odt.n_entries as u16;
                Ok(1)
            }

            CC_WRITE_DAQ => {
                need(c, 8)?;
                self.write_daq(port, c[2], get32(&c[4..]))?;
                Ok(1)
            }

            CC_SET_DAQ_LIST_MODE => {
                need(c, 8)?;
                let d = self.daq_number(c)?;
                if c[1] & (DAQ_MODE_DIRECTION | DAQ_MODE_PID_OFF) != 0 {
                    return Err(ERR_MODE_NOT_VALID); // no STIM, PID always present
                }
                let dq = &mut self.daq[d];
                if dq.mode & DAQ_MODE_RUNNING != 0 {
                    return Err(ERR_DAQ_CONFIG);
                }
                dq.mode = (dq.mode & DAQ_MODE_SELECTED) | (c[1] & DAQ_MODE_TIMESTAMP);
                dq.event = get16(&c[4..]);
                dq.prescaler = if c[6] != 0 { c[6] } else { 1 };
                Ok(1)
            }

            CC_GET_DAQ_LIST_MODE => {
                need(c, 4)?;
                let dq = self.daq[self.daq_number(c)?];
                r[1] = dq.mode;
                put16(&mut r[4..], dq.event);
                r[6] = dq.prescaler;
                Ok(8)
            }

            CC_START_STOP_DAQ_LIST => {
                need(c, 4)?;
                let d = self.daq_number(c)?;
                match c[1] {
                    0 => self.daq_stop(d),
                    1 | 2 => {
                        if !self.daq_valid(d) {
                            return Err(ERR_DAQ_CONFIG);
                        }
                        if c[1] == 1 {
                            self.daq_start(d);
                        } else {
                            self.daq[d].mode |= DAQ_MODE_SELECTED;
                        }
                    }
                    _ => return Err(ERR_MODE_NOT_VALID),
                }
                r[1] = self.daq[d].first_odt; // FIRST_PID
                Ok(2)
            }

            CC_START_STOP_SYNCH => {
                need(c, 2)?;
                match c[1] {
                    0 => self.daq_stop_all(),
                    1 | 2 => {
                        for d in 0..self.n_daq as usize {
                            if self.daq[d].mode & DAQ_MODE_SELECTED != 0 {
                                self.daq[d].mode &= !DAQ_MODE_SELECTED;
                                if c[1] == 1 {
                                    self.daq_start(d);
                                } else {
                                    self.daq_stop(d);
                                }
                            }
                        }
                    }
                    _ => return Err(ERR_MODE_NOT_VALID),
                }
                Ok(1)
            }

            CC_GET_DAQ_CLOCK => {
                put32(&mut r[4..], port.timestamp());
                Ok(8)
            }

            CC_GET_DAQ_PROCESSOR_INFO => {
                r[1] = 0x01 | 0x02 | 0x10; // dynamic configuration, prescaler, timestamp
                put16(&mut r[2..], self.n_daq); // MAX_DAQ: currently allocated
                put16(&mut r[4..], self.event_count());
                // r[6]: MIN_DAQ 0; r[7]: key, absolute ODT number
                Ok(8)
            }

            CC_GET_DAQ_RESOLUTION_INFO => {
                r[1] = 1;
                r[2] = MAX_ENTRY_SIZE;
                r[3] = 1;
                r[5] = 0x04 | (TIMESTAMP_UNIT << 4);
                put16(&mut r[6..], TIMESTAMP_TICKS);
                Ok(8)
            }

            CC_GET_DAQ_EVENT_INFO => {
                need(c, 4)?;
                let ev = get16(&c[2..]);
                if ev >= self.event_count() {
                    return Err(ERR_OUT_OF_RANGE);
                }
                r[1] = 0x04; // DAQ direction supported
                r[2] = 0xFF; // MAX_DAQ_LIST: no limit
                if let Some(e) = self.events.get(ev as usize) {
                    r[3] = e.name.len() as u8;
                    r[4] = e.cycle;
                    r[5] = e.unit;
                    self.mta = e.name.as_ptr() as u32; // UPLOAD reads the name
                }
                Ok(7)
            }

            CC_SET_REQUEST => {
                // Mode bits 0..2 are the store and clear requests.
                need(c, 4)?;
                self.session = c[1] & 0x07;
                Ok(1)
            }

            CC_GET_SEED => {
                // No resource is protected: the seed length is 0.
                need(c, 3)?;
                Ok(2)
            }

            CC_UNLOCK => {
                // Nothing is locked; the protection status stays 0.
                need(c, 2)?;
                Ok(2)
            }

            // No transport layer or user commands are defined.
            CC_TRANSPORT_LAYER_CMD | CC_USER_CMD => Err(ERR_OUT_OF_RANGE),

            // Block transfer is not announced in GET_COMM_MODE_INFO.
            CC_DOWNLOAD_NEXT | CC_DOWNLOAD_MAX => Err(ERR_SEQUENCE),

            CC_MODIFY_BITS => {
                need(c, 6)?;
                let s = c[1];
                if s > 31 {
                    return Err(ERR_OUT_OF_RANGE);
                }
                if !port.read_allowed(self.mta, 4) || !port.write_allowed(self.mta, 4) {
                    return Err(ERR_ACCESS_DENIED);
                }
                let and_mask = get16(&c[2..]) as u32;
                let xor_mask = get16(&c[4..]) as u32;
                let mut b = [0u8; 4];
                // SAFETY: the port allowed the read and the write.
                unsafe { read_mem(self.mta, &mut b) };
                let v = (u32::from_le_bytes(b) & !(and_mask << s)) ^ (xor_mask << s);
                unsafe { write_mem(self.mta, &v.to_le_bytes()) };
                Ok(1)
            }

            CC_GET_PAG_PROCESSOR_INFO => {
                r[1] = 1; // one segment, no freeze
                Ok(3)
            }

            CC_GET_SEGMENT_INFO => {
                need(c, 3)?;
                if c[2] != 0 {
                    return Err(ERR_OUT_OF_RANGE);
                }
                if c[1] == 0 {
                    r[2] = 1; // MAX_PAGES
                } else if c[1] > 2 {
                    return Err(ERR_OUT_OF_RANGE);
                }
                Ok(8)
            }

            CC_GET_PAGE_INFO => {
                need(c, 4)?;
                if c[2] != 0 || c[3] != 0 {
                    return Err(ERR_PAGE_NOT_VALID);
                }
                Ok(3)
            }

            CC_SET_SEGMENT_MODE => {
                need(c, 3)?;
                if c[1] != 0 || c[2] != 0 {
                    return Err(ERR_MODE_NOT_VALID);
                }
                Ok(1)
            }

            CC_GET_SEGMENT_MODE => {
                need(c, 3)?;
                if c[2] != 0 {
                    return Err(ERR_OUT_OF_RANGE);
                }
                Ok(2)
            }

            CC_COPY_CAL_PAGE => {
                need(c, 5)?;
                if c[1] != 0 || c[3] != 0 {
                    return Err(ERR_OUT_OF_RANGE);
                }
                if c[2] != 0 || c[4] != 0 {
                    return Err(ERR_PAGE_NOT_VALID);
                }
                Ok(1)
            }

            CC_CLEAR_DAQ_LIST => {
                need(c, 4)?;
                let d = self.daq_number(c)?;
                self.daq_stop(d);
                self.daq[d].mode = 0;
                let dq = self.daq[d];
                for o in 0..dq.n_odt as usize {
                    let odt = self.odt[dq.first_odt as usize + o];
                    for e in &mut self.entry[odt.first_entry as usize..][..odt.n_entries as usize] {
                        *e = Entry { addr: 0, size: 0 };
                    }
                }
                Ok(1)
            }

            CC_READ_DAQ => {
                if self.wr_entry >= self.wr_end {
                    return Err(ERR_SEQUENCE);
                }
                let en = self.entry[self.wr_entry as usize];
                r[1] = 0xFF;
                r[2] = en.size;
                put32(&mut r[4..], en.addr);
                self.wr_entry += 1;
                Ok(8)
            }

            // Dynamic DAQ only: there are no predefined lists.
            CC_GET_DAQ_LIST_INFO => Err(ERR_OUT_OF_RANGE),

            CC_WRITE_DAQ_MULTIPLE => {
                need(c, 2)?;
                let n = c[1] as usize;
                if n == 0 || 2 + n * 7 > c.len() {
                    return Err(ERR_OUT_OF_RANGE);
                }
                for e in c[2..2 + n * 7].chunks_exact(7) {
                    self.write_daq(port, e[1], get32(&e[3..]))?;
                }
                Ok(1)
            }

            CC_TIME_CORRELATION_PROPERTIES => {
                // One free-running clock: no grandmaster, no synchronisation.
                r[1] = 0x01;
                r[2] = 0x01;
                Ok(8)
            }

            // PROGRAM_START down to PROGRAM_VERIFY: the PGM resource is not
            // set in CONNECT, so these are unavailable rather than unknown.
            CC_PROGRAM_VERIFY..=CC_PROGRAM_START => Err(ERR_RESOURCE_TEMPORARY_NOT_ACCESSIBLE),

            _ => Err(ERR_CMD_UNKNOWN),
        }
    }
}
