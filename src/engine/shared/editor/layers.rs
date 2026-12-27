use super::{input, output};

fn shift(data: &mut [u8], width: usize, stride: usize, direction: i32, by: usize) {
    let row = width * stride;
    if row == 0 || by == 0 {
        return;
    }
    let distance = if direction < 2 {
        by.min(width) * stride
    } else {
        by.min(data.len() / row) * row
    };
    let segment = if direction < 2 { row } else { data.len() };
    if segment == 0 {
        return;
    }
    for line in data.chunks_exact_mut(segment) {
        if direction == 0 || direction == 2 {
            line.copy_within(distance.., 0);
            line[segment - distance..].fill(0);
        } else {
            line.copy_within(..segment - distance, distance);
            line[..distance].fill(0);
        }
    }
}

// SAFETY: the editor supplies a contiguous array of width*height initialized
// records of stride bytes. Resize has a separate, uninitialized destination.
#[no_mangle]
unsafe extern "C" fn xc_shift(
    data: *mut u8,
    width: usize,
    height: usize,
    stride: usize,
    direction: i32,
    by: usize,
) {
    shift(
        unsafe { output(data, width * height * stride) },
        width,
        stride,
        direction,
        by,
    );
}
#[no_mangle]
unsafe extern "C" fn xc_resize(
    src: *const u8,
    w: usize,
    h: usize,
    dst: *mut u8,
    nw: usize,
    nh: usize,
    stride: usize,
) {
    if nw == 0 || nh == 0 {
        return;
    }
    unsafe {
        dst.write_bytes(0, nw * nh * stride);
    }
    if w == 0 || h == 0 {
        return;
    }
    let src = unsafe { input(src, w * h * stride) };
    let dst = unsafe { output(dst, nw * nh * stride) };
    let take = w.min(nw) * stride;
    for (from, to) in src
        .chunks_exact(w * stride)
        .zip(dst.chunks_exact_mut(nw * stride))
    {
        to[..take].copy_from_slice(&from[..take]);
    }
}

// op: reflect horizontally, reflect vertically or rotate clockwise.
// rotation policy by tile ID: 0 clear flags, 1 rotate, 2 retain flags.
fn transform<const N: usize>(
    grid: &mut [[u8; N]],
    width: usize,
    height: usize,
    op: u8,
    policy: &[u8],
    speedup: bool,
) {
    if width == 0 || height == 0 {
        return;
    }
    match op {
        0 => {
            for row in grid.chunks_exact_mut(width) {
                row.reverse()
            }
        }
        1 => {
            for y in 0..height / 2 {
                let (top, bottom) = grid.split_at_mut((height - 1 - y) * width);
                top[y * width..(y + 1) * width].swap_with_slice(&mut bottom[..width]);
            }
        }
        2 => {
            let old = grid.to_vec();
            for (x, row) in grid.chunks_exact_mut(height).enumerate() {
                for (y, tile) in row.iter_mut().rev().enumerate() {
                    *tile = old[y * width + x];
                }
            }
        }
        _ => return,
    }
    if !policy.is_empty() {
        for t in grid {
            let rotated = t[1] & 8 != 0;
            match policy[t[0] as usize] {
                0 => t[1] = 0,
                1 => {
                    t[1] ^= if op == 2 {
                        if rotated {
                            11
                        } else {
                            8
                        }
                    } else if (op == 0) ^ rotated {
                        1
                    } else {
                        2
                    }
                }
                _ => {}
            }
        }
    } else if speedup && N == 6 {
        for t in grid {
            let angle = i16::from_ne_bytes([t[4], t[5]]) as i32;
            let value = match op {
                0 => 180 - angle,
                1 => -angle,
                _ => angle + 90,
            };
            t[4..6].copy_from_slice(&(value.rem_euclid(360) as i16).to_ne_bytes());
        }
    }
}

// SAFETY: record sizes and flag offsets are checked at the C++ boundary.
// A non-null policy points to a table of 256 entries.
#[no_mangle]
unsafe extern "C" fn xc_transform_grid(
    data: *mut u8,
    w: usize,
    h: usize,
    stride: usize,
    op: u8,
    rotation: *const u8,
    speedup: bool,
) {
    let policy = if rotation.is_null() {
        &[][..]
    } else {
        unsafe { input(rotation, 256) }
    };
    match stride {
        2 => transform::<2>(
            unsafe { output(data.cast(), w * h) },
            w,
            h,
            op,
            policy,
            speedup,
        ),
        4 => transform::<4>(
            unsafe { output(data.cast(), w * h) },
            w,
            h,
            op,
            policy,
            speedup,
        ),
        6 => transform::<6>(
            unsafe { output(data.cast(), w * h) },
            w,
            h,
            op,
            policy,
            speedup,
        ),
        _ => {}
    }
}
#[test]
fn rectangular_grid() {
    let mut a = [1, 2, 3, 4, 5, 6];
    shift(&mut a, 3, 1, 1, 1);
    assert_eq!(a, [0, 1, 2, 0, 4, 5]);
    shift(&mut a, 3, 1, 2, 1);
    assert_eq!(a, [0, 4, 5, 0, 0, 0]);
    let mut b = [[1, 0], [2, 0], [3, 0], [4, 0], [5, 0], [6, 0]];
    transform(&mut b, 3, 2, 2, &[1; 256], false);
    assert_eq!(b.map(|v| v[0]), [4, 1, 5, 2, 6, 3]);
    transform(&mut b, 2, 3, 0, &[1; 256], false);
    assert_eq!(b[0], [1, 10]);
}
