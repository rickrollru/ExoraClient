use super::Context;
const AIR: u8 = 0;
const SOLID: u8 = 1;
const THROUGH_CUT: u8 = 5;
const FREEZE: u8 = 9;

#[no_mangle]
unsafe extern "C" fn xc_paint(
    ctx: Context,
    w: i32,
    h: i32,
    x0: i32,
    y0: i32,
    width: i32,
    height: i32,
    bw: i32,
    bh: i32,
    empty: bool,
    destructive: bool,
    gores: bool,
    read: extern "C" fn(Context, i32, i32, i32) -> u8,
    write: extern "C" fn(Context, i32, i32, i32, i32, i32),
) {
    if bw <= 0 || bh <= 0 || w <= 0 || h <= 0 {
        return;
    }
    let tile = |x, y| read(ctx, x, y, 0);
    let auto = |x, y| read(ctx, x, y, 1) != 0;
    let mut added = Vec::new();
    let mut erased = Vec::new();
    let mut carved = Vec::new();
    for y in y0.max(0)..y0.saturating_add(height).min(h) {
        let sy = (y - y0) % bh;
        for x in x0.max(0)..x0.saturating_add(width).min(w) {
            let sx = (x - x0) % bw;
            let previous = if gores || !destructive {
                tile(x, y)
            } else {
                AIR
            };
            if !destructive
                && (previous != AIR
                    || (!empty && read(ctx, sx, sy, 3) == THROUGH_CUT && read(ctx, x, y, 2) != AIR))
                && !(gores && auto(x, y))
            {
                continue;
            }
            write(ctx, x, y, sx, sy, i32::from(empty));
            if gores {
                let current = tile(x, y);
                if current == SOLID && previous != SOLID {
                    added.push((x, y));
                }
                if previous == SOLID && current != SOLID {
                    erased.push((x, y));
                }
                if previous != AIR && current == AIR {
                    carved.push((x, y));
                }
            }
        }
    }
    // Apply the three passes after the full stroke, keeping hand-painted freeze intact.
    let neighbors = |(x, y): (i32, i32)| {
        ((y - 1).max(0)..=(y + 1).min(h - 1))
            .flat_map(move |j| ((x - 1).max(0)..=(x + 1).min(w - 1)).map(move |i| (i, j)))
            .filter(move |&p| p != (x, y))
    };
    for (x, y) in added.into_iter().flat_map(neighbors) {
        if tile(x, y) == AIR {
            write(ctx, x, y, 0, 0, 3);
        }
    }
    for (x, y) in carved.into_iter().flat_map(neighbors) {
        if tile(x, y) == SOLID {
            write(ctx, x, y, 0, 0, 2);
        }
    }
    for (x, y) in erased.into_iter().flat_map(neighbors) {
        if tile(x, y) == FREEZE
            && auto(x, y)
            && !neighbors((x, y)).any(|(i, j)| tile(i, j) == SOLID)
        {
            write(ctx, x, y, 0, 0, 1);
        }
    }
}

#[test]
fn keep_manual_freeze() {
    type Board = [(u8, bool); 9];
    extern "C" fn read(p: Context, x: i32, y: i32, field: i32) -> u8 {
        let cell = unsafe { (*p.cast::<Board>())[(y * 3 + x) as usize] };
        if field == 1 {
            cell.1 as u8
        } else {
            cell.0
        }
    }
    extern "C" fn write(p: Context, x: i32, y: i32, _: i32, _: i32, kind: i32) {
        let tile = match kind {
            0 => SOLID,
            1 => AIR,
            _ => FREEZE,
        };
        unsafe {
            (*p.cast::<Board>())[(y * 3 + x) as usize] = (tile, kind == 3);
        }
    }
    let mut board: Board = [(AIR, false); 9];
    board[0] = (FREEZE, false);
    for empty in [false, true] {
        unsafe {
            xc_paint(
                std::ptr::addr_of_mut!(board).cast(),
                3,
                3,
                1,
                1,
                1,
                1,
                1,
                1,
                empty,
                true,
                true,
                read,
                write,
            );
        }
        assert_eq!(board[0], (FREEZE, false));
        assert_eq!(board[4].0, if empty { AIR } else { SOLID });
        assert_eq!(board[8], if empty { (AIR, false) } else { (FREEZE, true) });
    }
}
