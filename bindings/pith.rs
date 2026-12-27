//! Pith from Rust, as one module. `make lib` builds the library to link with.
use std::ffi::CStr;
use std::os::raw::{c_char, c_int, c_void};

#[link(name = "pith")]
extern "C" {
    fn pith_pack(data: *const c_void, size: usize, smallest: c_int, out: *mut *mut u8, out_size: *mut usize) -> *const c_char;
    fn pith_unpack(data: *const c_void, size: usize, out: *mut *mut u8, out_size: *mut usize) -> *const c_char;
    fn pith_free_bytes(out: *mut u8);
}

/// Pack bytes. `smallest` is what -s does: a smaller result, about ten times slower.
pub fn pack(data: &[u8], smallest: bool) -> Result<Vec<u8>, String> {
    take(|out, size| unsafe { pith_pack(data.as_ptr().cast(), data.len(), c_int::from(smallest), out, size) })
}

/// The bytes that were packed, or why they cannot all be had.
pub fn unpack(data: &[u8]) -> Result<Vec<u8>, String> {
    take(|out, size| unsafe { pith_unpack(data.as_ptr().cast(), data.len(), out, size) })
}

fn take(call: impl FnOnce(*mut *mut u8, *mut usize) -> *const c_char) -> Result<Vec<u8>, String> {
    let mut out: *mut u8 = std::ptr::null_mut();
    let mut size: usize = 0;
    let why = call(&mut out, &mut size);
    // Without a reason, out is never null and holds size bytes.
    unsafe {
        if !why.is_null() {
            return Err(CStr::from_ptr(why).to_string_lossy().into_owned());
        }
        let bytes = std::slice::from_raw_parts(out, size).to_vec();
        pith_free_bytes(out);
        Ok(bytes)
    }
}
