use super::{input, output, Tile};

#[repr(C)]
struct Match {
    id: i32,
    flag: i32,
    test: i32,
}
#[repr(C)]
struct Condition {
    x: i32,
    y: i32,
    mode: i32,
    first: usize,
    count: usize,
}
#[repr(C)]
struct Modulo {
    x: i32,
    y: i32,
    dx: i32,
    dy: i32,
}
#[repr(C)]
struct Rule {
    id: i32,
    flag: i32,
    skip_empty: i32,
    skip_full: i32,
    probability: f32,
    first: usize,
    count: usize,
    first_mod: usize,
    num_mod: usize,
}

// Keep random tile selection identical to the preview in auto_map_hash.h.
// Based on triple32inc (https://github.com/skeeto/hash-prospector).
fn mix(n: u32) -> u32 {
    let mut v = n.wrapping_add(1);
    v = (v ^ (v >> 17)).wrapping_mul(0xed5ad4bb);
    v = (v ^ (v >> 11)).wrapping_mul(0xac4c1b51);
    v = (v ^ (v >> 15)).wrapping_mul(0x31848bab);
    v ^ (v >> 14)
}
fn location(seed: u32, run: u32, rule: u32, x: i32, y: i32) -> u32 {
    let v = [seed, run, rule, x as u32, y as u32]
        .into_iter()
        .fold(1u32, |h, i| h.wrapping_mul(31).wrapping_add(mix(i)));
    mix(v.wrapping_mul(31)) % 65536
}

#[no_mangle]
unsafe extern "C" fn xc_automap(
    tiles: *mut Tile,
    w: i32,
    h: i32,
    game: *const Tile,
    gw: i32,
    gh: i32,
    filter: i32,
    copy: bool,
    seed: u32,
    run: u32,
    ox: i32,
    oy: i32,
    rules: *const Rule,
    nr: usize,
    conditions: *const Condition,
    nc: usize,
    matches: *const Match,
    nm: usize,
    mods: *const Modulo,
    nd: usize,
    touched: *mut u8,
) {
    if w <= 0 || h <= 0 {
        return;
    }
    let len = w as usize * h as usize;
    let (dest, dirty, rules, conditions, matches, mods) = unsafe {
        (
            output(tiles, len),
            output(touched, len),
            input(rules, nr),
            input(conditions, nc),
            input(matches, nm),
            input(mods, nd),
        )
    };
    // A distinct game layer is already immutable for the duration of this run.
    // NoLayerCopy on the destination must observe earlier rules immediately.
    let snapshot = if copy && game.is_null() {
        Some(dest.to_vec())
    } else {
        None
    };
    let reference = if game.is_null() {
        None
    } else {
        Some(unsafe { input(game, gw as usize * gh as usize) })
    };
    for y in 0..h {
        for x in 0..w {
            let pos = y as usize * w as usize + x as usize;
            let px = x.wrapping_add(ox);
            let py = y.wrapping_add(oy);
            for (i, r) in rules.iter().enumerate() {
                let read = |a: i32, b: i32| {
                    let mut t = if let Some(source) = reference {
                        if a >= gw || b >= gh {
                            [0; 4]
                        } else {
                            source[b as usize * gw as usize + a as usize]
                        }
                    } else {
                        snapshot.as_deref().unwrap_or(dest)[b as usize * w as usize + a as usize]
                    };
                    if copy && filter > 0 && i32::from(t[0]) != filter {
                        t[0] = 0;
                    }
                    t
                };
                let empty = read(x, y)[0] == 0;
                if empty && filter >= 0 && dest[pos][0] != 0 {
                    dest[pos][0] = 0;
                    dest[pos][1] = r.flag as u8;
                    dirty[pos] = 1;
                    continue;
                }
                if (empty && r.skip_empty != 0) || (!empty && r.skip_full != 0) {
                    continue;
                }
                let pass = conditions[r.first..r.first + r.count].iter().all(|c| {
                    let a = x.wrapping_add(c.x);
                    let b = y.wrapping_add(c.y);
                    let (id, flags) = if (0..w).contains(&a) && (0..h).contains(&b) {
                        let t = read(a, b);
                        (i32::from(t[0]), i32::from(t[1] & 11))
                    } else {
                        (-1, 0)
                    };
                    let found = matches[c.first..c.first + c.count]
                        .iter()
                        .any(|m| m.id == id && (m.test == 0 || flags == m.flag));
                    match c.mode {
                        1 => found,
                        2 => !found,
                        _ => true,
                    }
                });
                if !pass {
                    continue;
                }
                if r.num_mod != 0
                    && !mods[r.first_mod..r.first_mod + r.num_mod].iter().any(|m| {
                        px.wrapping_add(m.dx).checked_rem(m.x) == Some(0)
                            && py.wrapping_add(m.dy).checked_rem(m.y) == Some(0)
                    })
                {
                    continue;
                }
                if r.probability >= 1.0
                    || (location(seed, run, i as u32, px, py) as f32) < 65536.0 * r.probability
                {
                    dest[pos][0] = r.id as u8;
                    dest[pos][1] = r.flag as u8;
                    dirty[pos] = 1;
                }
            }
        }
    }
}

#[test]
fn copied_and_live_neighbors() {
    let m = Match {
        id: 1,
        flag: 0,
        test: 1,
    };
    let c = Condition {
        x: -1,
        y: 0,
        mode: 1,
        first: 0,
        count: 1,
    };
    let r = Rule {
        id: 1,
        flag: 0,
        skip_empty: 0,
        skip_full: 0,
        probability: 1.0,
        first: 0,
        count: 1,
        first_mod: 0,
        num_mod: 0,
    };
    for copy in [true, false] {
        let mut tiles = [[0; 4]; 4];
        tiles[0][0] = 1;
        let mut dirty = [0; 4];
        unsafe {
            xc_automap(
                tiles.as_mut_ptr(),
                4,
                1,
                std::ptr::null(),
                0,
                0,
                -1,
                copy,
                123,
                0,
                0,
                0,
                &r,
                1,
                &c,
                1,
                &m,
                1,
                std::ptr::null(),
                0,
                dirty.as_mut_ptr(),
            );
        }
        assert_eq!(dirty, if copy { [0, 1, 0, 0] } else { [0, 1, 1, 1] });
    }
}
