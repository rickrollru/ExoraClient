//! Exora map editor kernels. C++ owns map objects, callbacks and their lifetimes.
//! All borrowed buffers are valid for one synchronous call only.
mod automap;
mod brush;
mod coop;
mod history;
mod layers;
mod quads;
mod render;

use std::ffi::c_void;
type Tile = [u8; 4];
type Context = *mut c_void;

// C++ vectors may return null for an empty range. Never create a Rust slice
// from that pointer. Nonempty ranges must be initialized and correctly sized.
unsafe fn input<'a, T>(ptr: *const T, len: usize) -> &'a [T] {
    if len == 0 {
        &[]
    } else {
        unsafe { std::slice::from_raw_parts(ptr, len) }
    }
}
unsafe fn output<'a, T>(ptr: *mut T, len: usize) -> &'a mut [T] {
    if len == 0 {
        &mut []
    } else {
        unsafe { std::slice::from_raw_parts_mut(ptr, len) }
    }
}
