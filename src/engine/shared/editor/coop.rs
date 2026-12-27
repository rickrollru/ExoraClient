use super::{input, output, Context};

#[repr(C)]
struct Grid {
    tiles: *mut u8,
    extra: *mut u8,
    old_tiles: *mut u8,
    old_extra: *mut u8,
    cells: usize,
    stride: usize,
}

// The wire format is little endian. Runs must stop at row boundaries.
#[no_mangle]
unsafe extern "C" fn xc_diff(
    grid: *const Grid,
    width: usize,
    group: i32,
    layer: i32,
    ctx: Context,
    append: extern "C" fn(Context, *const u8, usize),
) -> bool {
    let g = unsafe { &*grid };
    let n = g.cells;
    let s = g.stride;
    if width == 0 || n % width != 0 || n > u32::MAX as usize || s > u16::MAX as usize - 4 {
        return false;
    }
    let (tiles, extra, old, old_extra) = unsafe {
        (
            input(g.tiles, n * 4),
            input(g.extra, n * s),
            output(g.old_tiles, n * 4),
            output(g.old_extra, n * s),
        )
    };
    let mut data = Vec::new();
    let mut runs = 0u32;
    for base in (0..n).step_by(width) {
        let end = base + width;
        let a = base * 4..end * 4;
        let b = base * s..end * s;
        if tiles[a.clone()] == old[a] && extra[b.clone()] == old_extra[b] {
            continue;
        }
        let mut i = base;
        while i < end {
            let same = |j: usize| {
                tiles[j * 4..j * 4 + 4] == old[j * 4..j * 4 + 4]
                    && extra[j * s..j * s + s] == old_extra[j * s..j * s + s]
            };
            if same(i) {
                i += 1;
                continue;
            }
            let start = i;
            i += 1;
            while i < end && !same(i) {
                i += 1;
            }
            if runs == 0 {
                for v in [group as u16, layer as u16, (4 + s) as u16] {
                    data.extend(v.to_le_bytes());
                }
                data.extend(0u32.to_le_bytes());
            }
            runs += 1;
            data.extend((start as u32).to_le_bytes());
            data.extend(((i - start) as u32).to_le_bytes());
            let a = start * 4..i * 4;
            let b = start * s..i * s;
            old[a.clone()].copy_from_slice(&tiles[a.clone()]);
            old_extra[b.clone()].copy_from_slice(&extra[b]);
            if s == 0 {
                data.extend_from_slice(&tiles[a]);
            } else {
                for j in start..i {
                    data.extend_from_slice(&tiles[j * 4..j * 4 + 4]);
                    data.extend_from_slice(&extra[j * s..j * s + s]);
                }
            }
        }
    }
    if runs == 0 {
        return false;
    }
    data[6..10].copy_from_slice(&runs.to_le_bytes());
    append(ctx, data.as_ptr(), data.len());
    true
}

#[no_mangle]
unsafe extern "C" fn xc_apply_run(
    grid: *const Grid,
    start: usize,
    count: usize,
    ptr: *const u8,
    size: usize,
) -> bool {
    let g = unsafe { &*grid };
    let s = g.stride;
    if count == 0
        || start > g.cells
        || count > g.cells - start
        || s > u16::MAX as usize - 4
        || count.checked_mul(4 + s) != Some(size)
        || ptr.is_null()
    {
        return false;
    }
    let data = unsafe { input(ptr, size) };
    let (tiles, extra) = unsafe { (output(g.tiles, 4 * g.cells), output(g.extra, s * g.cells)) };
    let a = start * 4..(start + count) * 4;
    let b = start * s..(start + count) * s;
    if s == 0 {
        tiles[a.clone()].copy_from_slice(data);
    } else {
        for (j, cell) in (start..).zip(data.chunks_exact(4 + s)) {
            tiles[j * 4..j * 4 + 4].copy_from_slice(&cell[..4]);
            extra[j * s..j * s + s].copy_from_slice(&cell[4..]);
        }
    }
    if !g.old_tiles.is_null() {
        (unsafe { output(g.old_tiles, 4 * g.cells) })[a.clone()].copy_from_slice(&tiles[a]);
        (unsafe { output(g.old_extra, s * g.cells) })[b.clone()].copy_from_slice(&extra[b]);
    }
    true
}

#[test]
fn split_rows_and_round_trip() {
    extern "C" fn append(p: Context, data: *const u8, n: usize) {
        unsafe {
            (*p.cast::<Vec<u8>>()).extend_from_slice(input(data, n));
        }
    }
    let mut bytes = Vec::<u8>::new();
    let mut tiles = [0; 16];
    let mut old = [0; 16];
    let mut extra = [0; 8];
    let mut prev = [0; 8];
    tiles[4] = 23;
    extra[4] = 66;
    let grid = Grid {
        tiles: tiles.as_mut_ptr(),
        extra: extra.as_mut_ptr(),
        old_tiles: old.as_mut_ptr(),
        old_extra: prev.as_mut_ptr(),
        cells: 4,
        stride: 2,
    };
    let ctx = std::ptr::addr_of_mut!(bytes).cast();
    unsafe {
        assert!(xc_diff(&grid, 2, 4, 5, ctx, append));
        assert!(!xc_diff(&grid, 2, 4, 5, ctx, append));
        assert_eq!(&bytes[..10], &[4, 0, 5, 0, 6, 0, 2, 0, 0, 0]);
        assert_eq!(bytes.len(), 38);
        tiles.fill(0);
        extra.fill(0);
        let target = Grid {
            tiles: tiles.as_mut_ptr(),
            extra: extra.as_mut_ptr(),
            old_tiles: std::ptr::null_mut(),
            old_extra: std::ptr::null_mut(),
            ..grid
        };
        for run in bytes[10..].chunks_exact(14) {
            assert!(xc_apply_run(
                &target,
                run[0] as usize,
                1,
                run[8..].as_ptr(),
                6
            ));
        }
        assert!(!xc_apply_run(&target, 4, 1, bytes.as_ptr(), 6));
        assert!(!xc_apply_run(&target, 0, 1, bytes.as_ptr(), 5));
    }
    assert_eq!(tiles, old);
    assert_eq!(extra, prev);
}
