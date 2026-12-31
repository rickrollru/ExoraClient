//! Editor rendering. A layer owns one cache. The engine copies upload and
//! draw data synchronously, and owns the graphics handles until release.
//! No map pointer or callback context is retained between frames.
use super::{input, quads::Quad, Context, Tile};
use std::collections::HashMap;
use std::ffi::c_void;
use std::rc::Rc;

const SIDE: usize = 32;
const PAGE: usize = 256;
#[repr(C)]
#[derive(Clone, Copy, Default)]
struct Rect {
    left: f32,
    top: f32,
    right: f32,
    bottom: f32,
}
impl Rect {
    fn outside(self, view: Rect, offset: [f32; 2]) -> bool {
        self.right + offset[0] < view.left
            || self.left + offset[0] > view.right
            || self.bottom + offset[1] < view.top
            || self.top + offset[1] > view.bottom
    }
    fn union(self, b: Self) -> Self {
        Self {
            left: self.left.min(b.left),
            right: self.right.max(b.right),
            top: self.top.min(b.top),
            bottom: self.bottom.max(b.bottom),
        }
    }
}
#[repr(C)]
#[derive(Clone, Copy, Default)]
struct Info {
    color: [f32; 4],
    offset: [f32; 2],
    rotation: f32,
}
type Release = extern "C" fn(Context, i32);
#[repr(C)]
struct Frame {
    ctx: Context,
    view: Rect,
    upload: extern "C" fn(Context, *const c_void, usize, usize) -> i32,
    release: Release,
    tiles: extern "C" fn(Context, i32, usize, usize),
    quads: extern "C" fn(Context, i32, usize, usize, *const Info),
    eval: extern "C" fn(Context, i32, i32, bool, *mut f32),
}
#[derive(Default)]
struct Mesh {
    chunks: HashMap<(usize, usize), Chunk>,
    // The visible list contains handles only, never pointers into the map.
    view: Option<([usize; 6], u64)>,
    draws: Vec<(i32, usize, usize)>,
    pages: Vec<Page>,
}
#[derive(Default)]
struct Chunk {
    revision: u64,
    snapshot: Vec<Tile>,
    width: usize,
    buffer: Option<Rc<i32>>,
    first: usize,
    count: usize,
}
#[repr(C)]
struct TileVertex {
    pos: [f32; 2],
    tex: [u8; 4],
}
const CORNERS: [[u8; 2]; 4] = [[0, 0], [1, 0], [1, 1], [0, 1]];
fn tile_vertices(out: &mut Vec<TileVertex>, x: usize, y: usize, t: Tile) {
    let rotate = (t[1] >> 3) & 1;
    for (i, [dx, dy]) in CORNERS.into_iter().enumerate() {
        let [u, v] = CORNERS[(i + 4 - rotate as usize) % 4];
        out.push(TileVertex {
            pos: [
                ((x + dx as usize) * 32) as f32,
                ((y + dy as usize) * 32) as f32,
            ],
            tex: [u ^ (t[1] & 1), v ^ ((t[1] >> 1) & 1), t[0], rotate],
        });
    }
}
fn release(buffer: &mut Option<i32>, ctx: Context, drop_buffer: Release) {
    if let Some(id) = buffer.take() {
        drop_buffer(ctx, id);
    }
}
impl Frame {
    fn upload<T>(&self, vertices: &[T]) -> Option<i32> {
        if vertices.is_empty() {
            return None;
        }
        let id = (self.upload)(
            self.ctx,
            vertices.as_ptr().cast(),
            std::mem::size_of_val(vertices),
            std::mem::size_of::<T>(),
        );
        (id >= 0).then_some(id)
    }
}

impl Chunk {
    fn detach(&mut self, ctx: Context, drop_buffer: Release) {
        if let Some(buffer) = self.buffer.take() {
            if let Ok(id) = Rc::try_unwrap(buffer) {
                drop_buffer(ctx, id);
            }
        }
    }
}

// Only new/changed chunks share an upload. Each keeps an independent index
// range, so editing one chunk never invalidates its neighbors.
#[derive(Default)]
struct TileBatch {
    vertices: Vec<TileVertex>,
    keys: Vec<(usize, usize)>,
}
impl TileBatch {
    fn flush(&mut self, mesh: &mut Mesh, f: &Frame) {
        if self.keys.is_empty() {
            return;
        }
        let buffer = f.upload(&self.vertices).map(Rc::new);
        for key in self.keys.drain(..) {
            let c = mesh.chunks.get_mut(&key).expect("pending chunk");
            c.buffer = buffer.clone();
            if buffer.is_none() {
                c.snapshot.clear();
                c.revision = 0;
                mesh.view = None;
            }
        }
        self.vertices.clear();
    }
}
fn draw_tiles(mesh: &mut Mesh, f: &Frame, tiles: &[Tile], w: usize, h: usize, revision: u64) {
    let left = (f.view.left / 32.0) as usize / SIDE;
    let top = (f.view.top / 32.0) as usize / SIDE;
    let right = ((f.view.right / 32.0).ceil() as usize)
        .min(w)
        .div_ceil(SIDE);
    let bottom = ((f.view.bottom / 32.0).ceil() as usize)
        .min(h)
        .div_ceil(SIDE);
    let key = ([left, top, right, bottom, w, h], revision);
    // Revision zero is reserved for layers with untracked raw tile writes.
    if revision != 0 && mesh.view == Some(key) {
        for &(id, first, count) in &mesh.draws {
            (f.tiles)(f.ctx, id, first, count);
        }
        return;
    }
    mesh.view = Some(key);
    mesh.draws.clear();
    // Keep one ring for short camera movements, including reversals at a seam.
    mesh.chunks.retain(|&(x, y), c| {
        let keep = x + 1 >= left && x <= right && y + 1 >= top && y <= bottom;
        if !keep {
            c.detach(f.ctx, f.release);
        }
        keep
    });
    let mut batch = TileBatch::default();
    for cy in top..bottom {
        for cx in left..right {
            let (x, y) = (cx * SIDE, cy * SIDE);
            let (cw, ch) = ((w - x).min(SIDE), (h - y).min(SIDE));
            let c = mesh.chunks.entry((cx, cy)).or_default();
            // An edit may have happened while this chunk was just off-screen.
            if revision != 0 && c.revision == revision {
                continue;
            }
            c.revision = revision;
            let row = |j: usize| {
                let i = (y + j) * w + x;
                &tiles[i..i + cw]
            };
            // Tracked empty chunks need only a revision, not a 4 KiB copy.
            // Recheck on edits, including deletion of the last occupied tile.
            if revision != 0 && (0..ch).all(|j| row(j).iter().all(|t| t[0] == 0)) {
                c.detach(f.ctx, f.release);
                c.snapshot = Vec::new();
                c.count = 0;
                continue;
            }
            // Compare only visible rows, even during a drag before OnModify, undo,
            // or a remote edit. A timestamp alone can miss edits in the same frame.
            if c.width != cw
                || c.snapshot.len() != cw * ch
                || (0..ch).any(|j| row(j) != &c.snapshot[j * cw..(j + 1) * cw])
            {
                c.detach(f.ctx, f.release);
                c.width = cw;
                c.snapshot.clear();
                c.first = batch.vertices.len() / 4;
                for j in 0..ch {
                    c.snapshot.extend_from_slice(row(j));
                    for (i, &t) in row(j).iter().enumerate() {
                        if t[0] != 0 {
                            tile_vertices(&mut batch.vertices, x + i, y + j, t);
                        }
                    }
                }
                c.count = batch.vertices.len() / 4 - c.first;
                if c.count != 0 {
                    batch.keys.push((cx, cy));
                    if batch.keys.len() >= 16 || batch.vertices.len() >= 4 * 4096 {
                        batch.flush(mesh, f);
                    }
                }
            }
        }
    }
    batch.flush(mesh, f);
    for cy in top..bottom {
        for cx in left..right {
            let c = &mesh.chunks[&(cx, cy)];
            let Some(id) = c.buffer.as_deref() else {
                continue;
            };
            if let Some((prev, start, count)) = mesh.draws.last_mut() {
                if prev == id && *start + *count == c.first {
                    *count += c.count;
                    continue;
                }
            }
            mesh.draws.push((*id, c.first, c.count));
        }
    }
    for &(id, first, count) in &mesh.draws {
        (f.tiles)(f.ctx, id, first, count);
    }
}

#[repr(C)]
struct Vertex {
    point: [f32; 2],
    center: [f32; 2],
    color: [u8; 4],
}
#[repr(C)]
struct Textured {
    vertex: Vertex,
    uv: [f32; 2],
}
fn point(p: [i32; 2]) -> [f32; 2] {
    p.map(|n| n as f32 / 1024.)
}
fn vertices(quads: &[Quad], f: &Frame, textured: bool) -> Option<i32> {
    let mut solid = Vec::new();
    let mut uv = Vec::new();
    for q in quads {
        for i in [0, 1, 3, 2] {
            let vertex = Vertex {
                point: point(q.points[i]),
                center: point(q.points[4]),
                color: q.colors[i].map(|x| x as u8),
            };
            if textured {
                uv.push(Textured {
                    vertex,
                    uv: point(q.uv[i]),
                });
            } else {
                solid.push(vertex);
            }
        }
    }
    if textured {
        f.upload(&uv)
    } else {
        f.upload(&solid)
    }
}
fn bounds(q: &Quad, rotation: f32) -> Rect {
    let [cx, cy] = point(q.points[4]);
    let (s, c) = if rotation == 0.0 {
        (0., 1.)
    } else {
        rotation.sin_cos()
    };
    let mut r = Rect {
        left: f32::INFINITY,
        top: f32::INFINITY,
        right: f32::NEG_INFINITY,
        bottom: f32::NEG_INFINITY,
    };
    for &p in &q.points[..4] {
        let [mut x, mut y] = point(p);
        if rotation != 0.0 {
            (x, y) = (
                cx + (x - cx) * c - (y - cy) * s,
                cy + (x - cx) * s + (y - cy) * c,
            );
        }
        r = r.union(Rect {
            left: x,
            top: y,
            right: x,
            bottom: y,
        });
    }
    r
}
#[derive(Default)]
struct Page {
    snapshot: Vec<Quad>,
    hidden_frames: u8,
    buffer: Option<i32>,
    textured: bool,
    // Groups stay in painter order. Common translations allow rejecting a
    // whole range, without touching its per-quad color animations.
    groups: Vec<Group>,
    boxes: Vec<Rect>,
}
struct Group {
    start: usize,
    end: usize,
    position: [i32; 2],
    rect: Rect,
}
impl Page {
    fn rebuild(&mut self, src: &[Quad], textured: bool, f: &Frame) {
        release(&mut self.buffer, f.ctx, f.release);
        self.textured = textured;
        self.snapshot.clear();
        self.snapshot.extend_from_slice(src);
        self.groups.clear();
        self.boxes.clear();
        for (i, q) in src.iter().enumerate() {
            let rect = bounds(q, 0.);
            self.boxes.push(rect);
            let position = [q.env[0], q.env[1]];
            if let Some(last) = self.groups.last_mut() {
                if last.position == position && i - last.start < 32 {
                    last.end = i + 1;
                    last.rect = last.rect.union(rect);
                    continue;
                }
            }
            self.groups.push(Group {
                start: i,
                end: i + 1,
                position,
                rect,
            });
        }
    }
}
// Reuse evaluations across pages but never across time steps.
#[derive(Default)]
struct Animations {
    values: HashMap<([i32; 2], bool), [f32; 4]>,
}
impl Animations {
    fn get(&mut self, f: &Frame, key: [i32; 2], color: bool) -> [f32; 4] {
        let mut value = if color { [1.; 4] } else { [0.; 4] };
        if key[0] < 0 {
            return value;
        }
        *self.values.entry((key, color)).or_insert_with(|| {
            (f.eval)(f.ctx, key[0], key[1], color, value.as_mut_ptr());
            value
        })
    }
}
fn draw_quads(mesh: &mut Mesh, f: &Frame, quads: &[Quad], textured: bool) {
    let count = quads.len().div_ceil(PAGE);
    while mesh.pages.len() > count {
        if let Some(mut page) = mesh.pages.pop() {
            release(&mut page.buffer, f.ctx, f.release);
        }
    }
    mesh.pages.resize_with(count, Default::default);
    let mut anim = Animations::default();
    let mut info = [Info::default(); PAGE];
    for (page, src) in mesh.pages.iter_mut().zip(quads.chunks(PAGE)) {
        if page.textured != textured || page.snapshot != src {
            page.rebuild(src, textured, f);
        }
        let mut first = PAGE;
        let mut last = 0;
        for group in &page.groups {
            let [x, y, degrees, _] = anim.get(f, group.position, false);
            let offset = [x, y];
            let rotation = degrees.to_radians();
            if rotation == 0. && group.rect.outside(f.view, offset) {
                continue;
            }
            for i in group.start..group.end {
                let q = &src[i];
                let rect = if rotation == 0. {
                    page.boxes[i]
                } else {
                    bounds(q, rotation)
                };
                if rect.outside(f.view, offset) {
                    continue;
                }
                let color = anim.get(f, [q.env[2], q.env[3]], true);
                if color[3] <= 0. {
                    continue;
                }
                // Preserve order and avoid one draw per isolated object. Gaps are
                // transparent and restricted to a single backend-sized batch.
                if first != PAGE && i > last {
                    info[last..i].fill(Info::default());
                }
                info[i] = Info {
                    color,
                    offset,
                    rotation,
                };
                first = first.min(i);
                last = i + 1;
            }
        }
        if first >= last {
            // Keep short pans cheap without keeping every GPU page ever visited.
            page.hidden_frames = page.hidden_frames.saturating_add(1);
            if page.hidden_frames == 60 {
                release(&mut page.buffer, f.ctx, f.release);
            }
            continue;
        }
        page.hidden_frames = 0;
        if page.buffer.is_none() {
            page.buffer = vertices(src, f, textured);
        }
        if let Some(id) = page.buffer {
            (f.quads)(f.ctx, id, first, last - first, info[first..last].as_ptr());
        }
    }
}

#[no_mangle]
extern "C" fn xc_mesh_new() -> *mut Mesh {
    Box::into_raw(Box::default())
}
#[no_mangle]
unsafe extern "C" fn xc_mesh_free(ptr: *mut Mesh, ctx: Context, drop_buffer: Release) {
    let mut m = unsafe { Box::from_raw(ptr) };
    for c in m.chunks.values_mut() {
        c.detach(ctx, drop_buffer);
    }
    for p in &mut m.pages {
        release(&mut p.buffer, ctx, drop_buffer);
    }
}
#[no_mangle]
unsafe extern "C" fn xc_mesh_tiles(
    ptr: *mut Mesh,
    frame: *const Frame,
    tiles: *const Tile,
    w: usize,
    h: usize,
    revision: u64,
) {
    unsafe {
        draw_tiles(&mut *ptr, &*frame, input(tiles, w * h), w, h, revision);
    }
}
#[no_mangle]
unsafe extern "C" fn xc_mesh_quads(
    ptr: *mut Mesh,
    frame: *const Frame,
    quads: *const Quad,
    count: usize,
    textured: bool,
) {
    unsafe {
        draw_quads(&mut *ptr, &*frame, input(quads, count), textured);
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[derive(Default)]
    struct Log {
        uploads: Vec<(usize, usize)>,
        released: Vec<i32>,
        tiles: usize,
        ranges: Vec<(i32, usize, usize)>,
        quads: Vec<(i32, usize, usize)>,
        evals: usize,
        move_x: f32,
    }
    extern "C" fn upload(ctx: Context, _: *const c_void, n: usize, stride: usize) -> i32 {
        let log = unsafe { &mut *ctx.cast::<Log>() };
        log.uploads.push((n, stride));
        log.uploads.len() as i32
    }
    extern "C" fn drop_buffer(ctx: Context, id: i32) {
        unsafe { (*ctx.cast::<Log>()).released.push(id) }
    }
    extern "C" fn tiles(ctx: Context, id: i32, first: usize, n: usize) {
        unsafe {
            (*ctx.cast::<Log>()).ranges.push((id, first, n));
        }
        unsafe {
            (*ctx.cast::<Log>()).tiles += n;
        }
    }
    extern "C" fn quads(ctx: Context, id: i32, first: usize, n: usize, _: *const Info) {
        unsafe {
            (*ctx.cast::<Log>()).quads.push((id, first, n));
        }
    }
    extern "C" fn eval(ctx: Context, index: i32, _: i32, color: bool, out: *mut f32) {
        let log = unsafe { &mut *ctx.cast::<Log>() };
        log.evals += 1;
        if !color {
            unsafe {
                *out = log.move_x;
                if index == 1 {
                    *out.add(2) = 90.;
                }
            }
        }
    }
    fn frame(log: &mut Log) -> Frame {
        Frame {
            ctx: std::ptr::from_mut(log).cast(),
            view: Rect {
                left: 0.,
                top: 0.,
                right: 1025.,
                bottom: 32.,
            },
            upload,
            release: drop_buffer,
            tiles,
            quads,
            eval,
        }
    }
    #[test]
    fn atlas_orientation_and_vertex_layout() {
        assert_eq!(std::mem::size_of::<Vertex>(), 20);
        assert_eq!(std::mem::size_of::<Textured>(), 28);
        assert_eq!(std::mem::size_of::<TileVertex>(), 12);
        let mut v = vec![];
        for flags in [0, 1, 2, 3, 8, 9, 10, 11] {
            v.clear();
            tile_vertices(&mut v, 3, 4, [255, flags, 0, 0]);
            let mut expected = CORNERS;
            for uv in &mut expected {
                if flags & 1 != 0 {
                    uv[0] = 1 - uv[0];
                }
                if flags & 2 != 0 {
                    uv[1] = 1 - uv[1];
                }
            }
            if flags & 8 != 0 {
                expected.rotate_right(1);
            }
            for (j, p) in v.iter().enumerate() {
                assert_eq!(p.tex, [expected[j][0], expected[j][1], 255, flags >> 3]);
                assert_eq!(
                    p.pos,
                    [
                        96. + 32. * CORNERS[j][0] as f32,
                        128. + 32. * CORNERS[j][1] as f32
                    ]
                );
            }
        }
    }
    #[test]
    fn revisions_cover_shared_ranges_and_offscreen_edits() {
        let mut log = Log::default();
        let mut f = frame(&mut log);
        let mesh = xc_mesh_new();
        let mut src = vec![[1u8, 0, 0, 0]; 96];
        let draw = |f: &Frame, src: &[Tile], revision| unsafe {
            xc_mesh_tiles(mesh, f, src.as_ptr(), 96, 1, revision)
        };
        f.view.right = 3072.;
        draw(&f, &src, 1);
        draw(&f, &src, 1);
        assert_eq!(log.ranges, [(1, 0, 96), (1, 0, 96)]);
        assert_eq!(log.uploads.len(), 1);
        // Move the first chunk off screen, edit it and one visible chunk.
        f.view.left = 1024.;
        src[0][0] = 0;
        src[32][0] = 0;
        draw(&f, &src, 2);
        assert_eq!(&log.ranges[2..], [(2, 0, 31), (1, 64, 32)]);
        assert!(log.released.is_empty());
        // The same revision now covers a previously hidden chunk.
        f.view.left = 0.;
        draw(&f, &src, 2);
        assert_eq!(&log.ranges[4..], [(3, 0, 31), (2, 0, 31), (1, 64, 32)]);
        src[0][0] = 1;
        src[32][0] = 1;
        draw(&f, &src, 3);
        assert_eq!(&log.ranges[7..], [(4, 0, 64), (1, 64, 32)]);
        draw(&f, &src, 3);
        assert_eq!(log.uploads.len(), 4);
        unsafe {
            xc_mesh_free(mesh, f.ctx, drop_buffer);
        }
        log.released.sort();
        assert_eq!(log.released, [1, 2, 3, 4]);
    }

    #[test]
    fn edit_undo_and_pan() {
        let mut log = Log::default();
        let mut f = frame(&mut log);
        let mesh = xc_mesh_new();
        let mut src = vec![[0u8; 4]; 129 * 33];
        for i in [31, 32, 128, 129 * 32] {
            src[i][0] = 1;
        }
        let draw =
            |f: &Frame, src: &[Tile]| unsafe { xc_mesh_tiles(mesh, f, src.as_ptr(), 129, 33, 0) };
        draw(&f, &src);
        draw(&f, &src);
        assert_eq!(log.tiles, 4);
        assert_eq!(log.uploads.len(), 1);
        assert_eq!(log.ranges, [(1, 0, 2), (1, 0, 2)]);
        src[31][1] = 2;
        draw(&f, &src);
        assert_eq!(log.uploads.len(), 2);
        assert_eq!(&log.ranges[2..], [(2, 0, 1), (1, 1, 1)]);
        assert!(log.released.is_empty());
        src[31][1] = 0;
        draw(&f, &src);
        assert_eq!(log.uploads.len(), 3);
        f.view.left = 4096.;
        f.view.right = 4128.;
        draw(&f, &src);
        assert_eq!(log.uploads.len(), 4);
        assert_eq!(log.released.len(), 3);
        src[128][0] = 0;
        draw(&f, &src);
        assert_eq!(log.released.len(), 4);
        unsafe {
            xc_mesh_free(mesh, f.ctx, drop_buffer);
        }
        log.released.sort();
        assert_eq!(log.released, [1, 2, 3, 4]);
    }
    fn quad() -> Quad {
        Quad {
            points: [[0; 2]; 5],
            uv: [[0; 2]; 4],
            colors: [[255; 4]; 4],
            env: [0, 0, 2, 0],
        }
    }
    #[test]
    fn animation_and_page_invalidation() {
        let mut log = Log::default();
        let f = frame(&mut log);
        let mut src = vec![quad(); PAGE + 4];
        let mesh = xc_mesh_new();
        let draw = |src: &[Quad], uv: bool| unsafe {
            xc_mesh_quads(mesh, &f, src.as_ptr(), src.len(), uv)
        };
        log.move_x = -10.;
        draw(&src, true);
        assert_eq!(log.evals, 1);
        assert!(log.uploads.is_empty());
        log.move_x = 10.;
        draw(&src, true);
        assert_eq!(log.evals, 3);
        assert_eq!(log.quads, [(1, 0, PAGE), (2, 0, 4)]);
        src[PAGE].colors[0][0] = 45;
        draw(&src, true);
        assert_eq!(log.released, [2]);
        assert_eq!(log.uploads.len(), 3);
        draw(&src[..PAGE], false);
        assert_eq!(log.uploads.last(), Some(&(20 * 4 * PAGE, 20)));
        unsafe {
            xc_mesh_free(mesh, f.ctx, drop_buffer);
        }
        log.released.sort();
        assert_eq!(log.released, [1, 2, 3, 4]);
    }
    #[test]
    fn release_invisible_pages_and_reload() {
        let mut log = Log::default();
        let mut f = frame(&mut log);
        let mesh = xc_mesh_new();
        let q = quad();
        let draw = |f: &Frame| unsafe { xc_mesh_quads(mesh, f, &q, 1, false) };
        draw(&f);
        f.view.left = 100.;
        for _ in 0..60 {
            draw(&f);
        }
        assert_eq!(log.released, [1]);
        f.view.left = 0.;
        draw(&f);
        assert_eq!(log.uploads.len(), 2);
        unsafe {
            xc_mesh_free(mesh, f.ctx, drop_buffer);
        }
        assert_eq!(log.released, [1, 2]);
    }

    #[test]
    fn empty_chunk_tracks_edits_without_a_snapshot() {
        let mut mesh = Mesh::default();
        let mut log = Log::default();
        let f = frame(&mut log);
        for (revision, index) in [(1, 0), (2, 5), (3, 0), (4, 7)] {
            draw_tiles(&mut mesh, &f, &[[index, 0, 0, 0]], 1, 1, revision);
            if index == 0 {
                assert!(mesh.draws.is_empty());
                assert_eq!(mesh.chunks[&(0, 0)].snapshot.capacity(), 0);
            }
        }
        assert_eq!(log.tiles, 2);
        assert_eq!(log.released, [1]);
    }

    #[test]
    fn rotated_into_view() {
        let mut log = Log::default();
        let f = frame(&mut log);
        let mut q = quad();
        q.env[0] = 1;
        q.points[..4].fill([10240, -10240]);
        let mut mesh = Mesh::default();
        draw_quads(&mut mesh, &f, &[q], true);
        assert_eq!(log.quads, [(1, 0, 1)]);
    }
}
