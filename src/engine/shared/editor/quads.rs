use super::{input, output, Context};

#[repr(C)]
#[derive(Clone, Copy, Debug, PartialEq)]
pub(super) struct Quad {
    pub(super) points: [[i32; 2]; 5],
    pub(super) colors: [[i32; 4]; 4],
    pub(super) uv: [[i32; 2]; 4],
    pub(super) env: [i32; 4],
}

fn scan(
    pixels: &[[u8; 4]],
    width: usize,
    step: usize,
    optimize: bool,
    mut emit: impl FnMut(usize, usize, usize, usize, [u8; 4]),
) {
    let cols = width.div_ceil(step);
    let rows = (pixels.len() / width).div_ceil(step);
    let mut used = vec![false; if optimize { cols * rows } else { 0 }];
    let pixel = |x: usize, y: usize| pixels[(y * width + x) * step];
    for y in 0..rows {
        for x in 0..cols {
            if optimize && used[y * cols + x] {
                continue;
            }
            let color = pixel(x, y);
            if color[3] == 0 {
                continue;
            }
            if !optimize {
                emit(x, y, 1, 1, color);
                continue;
            }
            // Match DDNet's column-first rectangle growth. At partial right
            // edges only mark sampled cells, never wrap into the next row.
            let mut end = x;
            let mut bottom = rows;
            while end < cols && !used[y * cols + end] && pixel(end, y) == color {
                let mut row = y + 1;
                while row < bottom && !used[row * cols + end] && pixel(end, row) == color {
                    row += 1;
                }
                bottom = row;
                end += 1;
            }
            for row in y..bottom {
                used[row * cols + x..row * cols + end].fill(true);
            }
            emit(x, y, end - x, bottom - y, color);
        }
    }
}

// SAFETY: pixels points to width*height RGBA pixels. emit copies each batch
// before returning and never mutates the input image.
#[no_mangle]
unsafe extern "C" fn xc_quad_art(
    pixels: *const [u8; 4],
    width: usize,
    height: usize,
    step: usize,
    scale: i32,
    optimize: bool,
    center: bool,
    ctx: Context,
    emit: extern "C" fn(Context, *const Quad, usize),
) {
    if width == 0 || height == 0 || step == 0 {
        return;
    }
    let pixels = unsafe { input(pixels, width * height) };
    let mut batch = Vec::with_capacity(256);
    scan(pixels, width, step, optimize, |x, y, w, h, color| {
        let fixed = |v: usize| (v as i64 * scale as i64 * 1024) as i32;
        let (l, r, t, b) = (fixed(x), fixed(x + w), fixed(y), fixed(y + h));
        let pivot = if center {
            [-1024; 2]
        } else {
            [l.wrapping_add(fixed(w) / 2), t.wrapping_add(fixed(h) / 2)]
        };
        batch.push(Quad {
            points: [[l, t], [r, t], [l, b], [r, b], pivot],
            colors: [color.map(i32::from); 4],
            uv: [[0, 0], [1024, 0], [0, 1024], [1024, 1024]],
            env: [-1, 0, -1, 0],
        });
        if batch.len() == 256 {
            emit(ctx, batch.as_ptr(), batch.len());
            batch.clear();
        }
    });
    if !batch.is_empty() {
        emit(ctx, batch.as_ptr(), batch.len());
    }
}

// SAFETY: quads is the exclusive initialized CQuad array for this layer.
#[no_mangle]
unsafe extern "C" fn xc_transform_quads(
    quads: *mut Quad,
    count: usize,
    op: u8,
    sin: f32,
    cos: f32,
) {
    let quads = unsafe { output(quads, count) };
    if op < 2 {
        let axis = op as usize;
        let mut min = i32::MAX;
        let mut max = i32::MIN;
        for q in quads.iter() {
            for p in &q.points[..4] {
                min = min.min(p[axis]);
                max = max.max(p[axis]);
            }
        }
        for q in quads {
            for p in &mut q.points {
                p[axis] = max.wrapping_sub(p[axis].wrapping_sub(min));
            }
        }
    } else {
        let mut center = [0f32; 2];
        for q in quads.iter() {
            for p in q.points {
                for i in 0..2 {
                    center[i] = center[i].max(p[i] as f32 * 0.5);
                }
            }
        }
        for q in quads {
            for p in &mut q.points {
                let x = p[0] as f32 - center[0];
                let y = p[1] as f32 - center[1];
                *p = [
                    (x * cos - y * sin + center[0]).round() as i32,
                    (x * sin + y * cos + center[1]).round() as i32,
                ];
            }
        }
    }
}

#[test]
fn odd_edges_and_alpha() {
    let mut pixels = [[1, 2, 3, 255]; 15];
    pixels[10][3] = 0;
    pixels[14][3] = 128;
    let mut found = Vec::new();
    scan(&pixels, 5, 2, true, |x, y, w, h, c| {
        found.push((x, y, w, h, c[3]))
    });
    assert_eq!(
        found,
        [(0, 0, 3, 1, 255), (1, 1, 1, 1, 255), (2, 1, 1, 1, 128)]
    );
}
