//! Pixel operations for the Exora editor. No map objects or graphics handles cross the ABI.
use std::collections::HashMap;
use std::mem::MaybeUninit;
use std::slice;

type Pixel = [u8; 4];

// Tile zero is empty in every group. A global one-based color index can be
// split into a layer and a local tile number without scanning other layers.
fn palette(pixels: &[Pixel], colors: &mut [Pixel], indices: Option<&mut [u16]>) -> usize {
    let mut lookup = HashMap::new();
    for &pixel in pixels {
        if pixel[3] != 0 && lookup.insert(pixel, 0u16).is_none() {
            if lookup.len() > colors.len() {
                return colors.len() + 1;
            }
            colors[lookup.len() - 1] = pixel;
        }
    }
    let count = lookup.len();
    if let Some(out) = indices {
        let used = &mut colors[..count];
        used.sort_unstable();
        for (i, color) in used.iter().enumerate() {
            lookup.insert(*color, (i + 1) as u16);
        }
        for (index, pixel) in out.iter_mut().zip(pixels) {
            *index = if pixel[3] == 0 { 0 } else { lookup[pixel] };
        }
    }
    count
}

// SAFETY: the C++ caller provides disjoint buffers of len, capacity and len
// elements respectively. A null indices pointer requests only the count.
#[no_mangle]
unsafe extern "C" fn xc_tile_palette(
    pixels: *const Pixel,
    len: usize,
    colors: *mut Pixel,
    capacity: usize,
    indices: *mut u16,
) -> usize {
    let input = unsafe { slice::from_raw_parts(pixels, len) };
    let palette_out = unsafe { slice::from_raw_parts_mut(colors, capacity) };
    let indices_out = if indices.is_null() {
        None
    } else {
        Some(unsafe { slice::from_raw_parts_mut(indices, len) })
    };
    palette(input, palette_out, indices_out)
}

fn scale2x(src: &[Pixel], width: usize, dst: &mut [MaybeUninit<Pixel>]) {
    let height = src.len() / width;
    for y in 0..height {
        let row = y * width;
        let above = y.saturating_sub(1) * width;
        let below = (y + 1).min(height - 1) * width;
        for x in 0..width {
            let p = src[row + x];
            let a = src[above + x];
            let b = src[row + (x + 1).min(width - 1)];
            let c = src[row + x.saturating_sub(1)];
            let d = src[below + x];
            let edge = a != d && b != c;
            let top = row * 4 + x * 2;
            let bottom = top + width * 2;
            dst[top].write(if edge && c == a { a } else { p });
            dst[top + 1].write(if edge && a == b { b } else { p });
            dst[bottom].write(if edge && d == c { c } else { p });
            dst[bottom + 1].write(if edge && b == d { d } else { p });
        }
    }
}

// SAFETY: the caller checks the dimensions and supplies non-overlapping
// RGBA buffers with width*height and 4*width*height pixels.
#[no_mangle]
unsafe extern "C" fn xc_scale2x(
    src: *const Pixel,
    width: usize,
    height: usize,
    dst: *mut MaybeUninit<Pixel>,
) {
    let len = width * height;
    let input = unsafe { slice::from_raw_parts(src, len) };
    let output = unsafe { slice::from_raw_parts_mut(dst, len * 4) };
    scale2x(input, width, output);
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn sort_skip_transparent_and_preserve_alpha() {
        let pixels = [[2, 0, 0, 1], [1, 0, 0, 0], [1, 0, 0, 3], [2, 0, 0, 1]];
        let mut colors = [[0; 4]; 2];
        let mut indices = [0; 4];
        assert_eq!(palette(&pixels, &mut colors, Some(&mut indices)), 2);
        assert_eq!(colors, [pixels[2], pixels[0]]);
        assert_eq!(indices, [2, 0, 1, 2]);
        assert_eq!(palette(&pixels, &mut colors[..1], None), 2);
    }

    #[test]
    fn layer_boundary() {
        let pixels: Vec<_> = (0..=255).rev().map(|x| [x, 0, 0, 255]).collect();
        let mut indices = [0; 256];
        assert_eq!(
            palette(&pixels, &mut [[0; 4]; 256], Some(&mut indices)),
            256
        );
        assert_eq!(&indices[..2], &[256, 255]);
    }

    #[test]
    fn sharp_edges_and_single_pixel() {
        let p = [0, 0, 0, 255];
        let q = [255; 4];
        let mut out = [MaybeUninit::new(p); 36];
        scale2x(&[p, q, p, q, p, p, p, p, p], 3, &mut out);
        assert_eq!(
            [14, 15, 20, 21].map(|i| unsafe { out[i].assume_init() }),
            [q, p, p, p]
        );
        scale2x(&[q], 1, &mut out[..4]);
        assert_eq!(
            [0, 1, 2, 3].map(|i| unsafe { out[i].assume_init() }),
            [q; 4]
        );
    }
}
