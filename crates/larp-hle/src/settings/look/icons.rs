//! LinkoArts Online's icons (`LinkoArts-Online-дизайн\макеты\common.js`, `ICONS`): 24 × 24, a
//! 2 px line with round ends. Their SVG paths are read here into polylines (lines, arcs, curves,
//! circles and rounded boxes) and drawn with the canvas's lines.

use super::{Canvas, Rgb};

/// Each icon as the mockups give it: paths, then circles `(cx, cy, r)`, then boxes
/// `(x, y, w, h, r)`.
fn source(name: &str) -> (&'static [&'static str], &'static [(f32, f32, f32)], &'static [(f32, f32, f32, f32, f32)]) {
    match name {
        "car" => (&["M4 16.5V12l2.1-5.1A1.5 1.5 0 0 1 7.5 6h9a1.5 1.5 0 0 1 1.4.9L20 12v4.5", "M3 12h18v4.5H3z", "M6 16.5V19M18 16.5V19", "M6.5 14.2h1.5M16 14.2h1.5"], &[], &[]),
        "heli" => (&["M4 4.5h14", "M11 4.5V8", "M7 8h7.5a5 5 0 0 1 5 5v1.5H10A3 3 0 0 1 7 11.5z", "M14.5 8v3.5h5", "M10 14.5V18M16 14.5V18M7.5 18h11", "M7 10.5H2.5"], &[], &[]),
        "boat" => (&["M3 15l2 4h14l2-4z", "M12 15V4l6 9h-6", "M12 6.5L7 13h5"], &[], &[]),
        "pin" => (&["M12 21s-6.5-5.8-6.5-11a6.5 6.5 0 0 1 13 0c0 5.2-6.5 11-6.5 11z"], &[(12.0, 10.0, 2.4)], &[]),
        "map" => (&["M9 4.5L3.5 6.5v13L9 17.5l6 2 5.5-2v-13L15 6.5z", "M9 4.5v13M15 6.5v13"], &[], &[]),
        "user" => (&["M4.5 20.5c0-3.9 3.4-6.3 7.5-6.3s7.5 2.4 7.5 6.3"], &[(12.0, 8.0, 3.8)], &[]),
        "shirt" => (&["M8.5 3.5L4 6l1.8 4 2.2-1v11.5h8V9l2.2 1L20 6l-4.5-2.5c-.6 1.6-1.9 2.5-3.5 2.5s-2.9-.9-3.5-2.5z"], &[], &[]),
        "wallet" => (&["M4 7.5h15a1.5 1.5 0 0 1 1.5 1.5v9.5A1.5 1.5 0 0 1 19 20H5a1.5 1.5 0 0 1-1.5-1.5V6A2 2 0 0 1 5.5 4H16v3.5", "M16 13.8h1.5"], &[], &[]),
        "users" => (&["M3 19.5c0-3.4 2.7-5.6 6-5.6s6 2.2 6 5.6", "M15.5 5.3a3.3 3.3 0 0 1 0 6.4", "M17.5 14.2c2 .7 3.5 2.6 3.5 5.3"], &[(9.0, 8.5, 3.3)], &[]),
        "book" => (&["M5 4.5A1.5 1.5 0 0 1 6.5 3H19v15H6.5A1.5 1.5 0 0 0 5 19.5z", "M5 19.5A1.5 1.5 0 0 0 6.5 21H19v-3", "M9 7.5h6M9 11h4"], &[], &[]),
        "flag" => (&["M5.5 21V4", "M5.5 4.5h11l-2.2 4 2.2 4h-11"], &[], &[]),
        "sliders" => (&["M4 7h9M17 7h3M4 17h3M11 17h9"], &[(15.0, 7.0, 2.0), (9.0, 17.0, 2.0)], &[]),
        "shield" => (&["M12 3l7.5 2.8v5.7c0 4.6-3.2 7.9-7.5 9.5-4.3-1.6-7.5-4.9-7.5-9.5V5.8z", "M9 12l2.2 2.2L15.5 10"], &[], &[]),
        "logout" => (&["M14.5 4H18a1.5 1.5 0 0 1 1.5 1.5v13A1.5 1.5 0 0 1 18 20h-3.5", "M9.5 16.5L5 12l4.5-4.5", "M5 12h10.5"], &[], &[]),
        "search" => (&["M20 20l-4.6-4.6"], &[(10.8, 10.8, 6.3)], &[]),
        "repeat" => (&["M4.5 11.5V10a4 4 0 0 1 4-4H19", "M16 3l3 3-3 3", "M19.5 12.5V14a4 4 0 0 1-4 4H5", "M8 21l-3-3 3-3"], &[], &[]),
        "check" => (&["M5 12.5l4.5 4.5L19 7.5"], &[], &[]),
        "x" => (&["M6.5 6.5l11 11M17.5 6.5l-11 11"], &[], &[]),
        "alert" => (&["M10.7 4.3L2.9 18a1.5 1.5 0 0 0 1.3 2.2h15.6a1.5 1.5 0 0 0 1.3-2.2L13.3 4.3a1.5 1.5 0 0 0-2.6 0z", "M12 9.5v4.5M12 17.2h.01"], &[], &[]),
        "info" => (&["M12 11v5.5M12 7.8h.01"], &[(12.0, 12.0, 8.8)], &[]),
        "clock" => (&["M12 7.5V12l3 2"], &[(12.0, 12.0, 8.8)], &[]),
        "gem" => (&["M7 4h10l4 5-9 11.5L3 9z", "M3 9h18M10 4l2 16.5L14 4"], &[], &[]),
        "plane" => (&["M2.5 13.5l7.5-1.2L13.6 5c.4-.8 1.6-.9 2.1-.1.2.3.2.7.1 1l-1.9 6.2 5 .2 1.6-2.3h1.5l-.8 3.8.8 3.8H20.5L18.9 15.3l-5-.2 1.9 6.2c.3.9-.6 1.7-1.5 1.3-.3-.1-.5-.4-.6-.7l-3.6-7.3-7.6-1.1z"], &[], &[]),
        "anchor" => (&["M12 7.5v13M8 11h8M4.5 13.5a7.5 7.5 0 0 0 15 0"], &[(12.0, 5.5, 2.0)], &[]),
        "building" => (&["M4.5 20.5V5l8-2v17.5M12.5 8h7v12.5M3 20.5h18", "M8 7.5v.01M8 11v.01M8 14.5v.01M16 11.5v.01M16 15v.01"], &[], &[]),
        "card" => (&["M3.5 6.5A1.5 1.5 0 0 1 5 5h14a1.5 1.5 0 0 1 1.5 1.5v11A1.5 1.5 0 0 1 19 19H5a1.5 1.5 0 0 1-1.5-1.5z", "M13 10h4.5M13 13.5h3", "M5.8 16c.5-1.5 1.5-2.2 2.7-2.2s2.2.7 2.7 2.2"], &[(8.5, 10.2, 1.9)], &[]),
        "cross" => (&["M9.5 4h5v5.5H20v5h-5.5V20h-5v-5.5H4v-5h5.5z"], &[], &[]),
        "door" => (&["M14 3.5H6.5V20.5H14", "M14 3.5l4.5 1.5v14l-4.5 1.5z", "M11.5 12h.01"], &[], &[]),
        "chat" => (&["M4 5.5A1.5 1.5 0 0 1 5.5 4h13A1.5 1.5 0 0 1 20 5.5v9a1.5 1.5 0 0 1-1.5 1.5H9l-5 4z"], &[], &[]),
        "arrow" => (&["M5 12h14M13.5 6.5L19 12l-5.5 5.5"], &[], &[]),
        // LinkoArts (civil jobs): a rating's star, the mechanic's wrench.
        "star" => (&["M12 3.5l2.6 5.3 5.9.9-4.3 4.1 1 5.8L12 16.9l-5.2 2.7 1-5.8-4.3-4.1 5.9-.9z"], &[], &[]),
        "wrench" => (&["M14.7 6.3a1 1 0 0 0 0 1.4l1.6 1.6a1 1 0 0 0 1.4 0l3.8-3.8a6 6 0 0 1-7.9 7.9l-6.9 6.9a2.1 2.1 0 0 1-3-3l6.9-6.9a6 6 0 0 1 7.9-7.9z"], &[], &[]),
        // LinkoArts: the voice and the calls.
        "mic" => (&["M12 3.5a2.8 2.8 0 0 1 2.8 2.8v5a2.8 2.8 0 0 1-5.6 0v-5A2.8 2.8 0 0 1 12 3.5z", "M6 11a6 6 0 0 0 12 0", "M12 17v3.5"], &[], &[]),
        "phone" => (&["M5 4h3.5l1.5 4-2 1.5a11 11 0 0 0 6.5 6.5l1.5-2 4 1.5V19a1.5 1.5 0 0 1-1.5 1.5A15 15 0 0 1 3.5 5.5 1.5 1.5 0 0 1 5 4z"], &[], &[]),
        "volume" => (&["M4 9.5v5h3.5L12 18.5v-13L7.5 9.5z", "M15.5 9a4 4 0 0 1 0 6", "M18 6.5a8 8 0 0 1 0 11"], &[], &[]),
        _ => (&[], &[], &[]),
    }
}

/// The polylines of a path (in the 24 × 24 box).
pub(super) fn polylines(d: &str) -> Vec<Vec<(f32, f32)>> {
    // Tokens: commands and numbers (".5.5" is two numbers, "-1" starts one).
    let mut toks: Vec<Result<char, f32>> = Vec::new();
    let b = d.as_bytes();
    let mut i = 0;
    while i < b.len() {
        let c = b[i] as char;
        if c.is_ascii_alphabetic() {
            toks.push(Ok(c));
            i += 1;
        } else if c == '-' || c == '.' || c.is_ascii_digit() {
            let start = i;
            i += 1;
            let mut dot = c == '.';
            while i < b.len() {
                let n = b[i] as char;
                if n.is_ascii_digit() {
                    i += 1;
                } else if n == '.' && !dot {
                    dot = true;
                    i += 1;
                } else {
                    break;
                }
            }
            toks.push(Err(d[start..i].parse().unwrap_or(0.0)));
        } else {
            i += 1;
        }
    }
    let mut out: Vec<Vec<(f32, f32)>> = Vec::new();
    let (mut x, mut y, mut sx, mut sy) = (0.0f32, 0.0f32, 0.0f32, 0.0f32);
    let mut cmd = 'M';
    let mut k = 0;
    let num = |k: &mut usize| -> Option<f32> {
        match toks.get(*k) {
            Some(Err(v)) => {
                *k += 1;
                Some(*v)
            }
            _ => None,
        }
    };
    while k < toks.len() {
        if let Ok(c) = toks[k] {
            cmd = c;
            k += 1;
            if c == 'z' || c == 'Z' {
                if let Some(l) = out.last_mut() {
                    l.push((sx, sy));
                }
                x = sx;
                y = sy;
                continue;
            }
        }
        let rel = cmd.is_ascii_lowercase();
        let (ox, oy) = if rel { (x, y) } else { (0.0, 0.0) };
        match cmd.to_ascii_uppercase() {
            'M' => {
                let (Some(a), Some(b2)) = (num(&mut k), num(&mut k)) else { break };
                x = ox + a;
                y = oy + b2;
                sx = x;
                sy = y;
                out.push(vec![(x, y)]);
                // Numbers after a move are lines.
                cmd = if rel { 'l' } else { 'L' };
            }
            'L' => {
                let (Some(a), Some(b2)) = (num(&mut k), num(&mut k)) else { break };
                x = ox + a;
                y = oy + b2;
                push(&mut out, (x, y));
            }
            'H' => {
                let Some(a) = num(&mut k) else { break };
                x = ox + a;
                push(&mut out, (x, y));
            }
            'V' => {
                let Some(a) = num(&mut k) else { break };
                y = oy + a;
                push(&mut out, (x, y));
            }
            'C' | 'S' => {
                let three = cmd.eq_ignore_ascii_case(&'C');
                let (c1, c2, end) = if three {
                    let v: Vec<f32> = (0..6).filter_map(|_| num(&mut k)).collect();
                    if v.len() < 6 {
                        break;
                    }
                    ((ox + v[0], oy + v[1]), (ox + v[2], oy + v[3]), (ox + v[4], oy + v[5]))
                } else {
                    let v: Vec<f32> = (0..4).filter_map(|_| num(&mut k)).collect();
                    if v.len() < 4 {
                        break;
                    }
                    ((x, y), (ox + v[0], oy + v[1]), (ox + v[2], oy + v[3]))
                };
                for s in 1..=8 {
                    let t = s as f32 / 8.0;
                    let u = 1.0 - t;
                    let px = u * u * u * x + 3.0 * u * u * t * c1.0 + 3.0 * u * t * t * c2.0 + t * t * t * end.0;
                    let py = u * u * u * y + 3.0 * u * u * t * c1.1 + 3.0 * u * t * t * c2.1 + t * t * t * end.1;
                    push(&mut out, (px, py));
                }
                (x, y) = end;
            }
            'A' => {
                let v: Vec<f32> = (0..7).filter_map(|_| num(&mut k)).collect();
                if v.len() < 7 {
                    break;
                }
                let end = (ox + v[5], oy + v[6]);
                for p in arc((x, y), v[0], v[1], v[3] != 0.0, v[4] != 0.0, end) {
                    push(&mut out, p);
                }
                (x, y) = end;
            }
            _ => {
                k += 1;
            }
        }
    }
    out
}

fn push(out: &mut Vec<Vec<(f32, f32)>>, p: (f32, f32)) {
    match out.last_mut() {
        Some(l) => l.push(p),
        None => out.push(vec![p]),
    }
}

/// Points along an SVG arc (no rotation in these icons) from `a` to `b`.
fn arc(a: (f32, f32), rx: f32, ry: f32, large: bool, sweep: bool, b: (f32, f32)) -> Vec<(f32, f32)> {
    let (mut rx, mut ry) = (rx.abs(), ry.abs());
    if rx == 0.0 || ry == 0.0 || a == b {
        return vec![b];
    }
    let (dx, dy) = ((a.0 - b.0) / 2.0, (a.1 - b.1) / 2.0);
    let l = (dx * dx) / (rx * rx) + (dy * dy) / (ry * ry);
    if l > 1.0 {
        rx *= l.sqrt();
        ry *= l.sqrt();
    }
    let num = (rx * rx * ry * ry - rx * rx * dy * dy - ry * ry * dx * dx).max(0.0);
    let den = rx * rx * dy * dy + ry * ry * dx * dx;
    let mut f = if den > 0.0 { (num / den).sqrt() } else { 0.0 };
    if large == sweep {
        f = -f;
    }
    let (cxp, cyp) = (f * rx * dy / ry, -f * ry * dx / rx);
    let (cx, cy) = (cxp + (a.0 + b.0) / 2.0, cyp + (a.1 + b.1) / 2.0);
    let angle = |ux: f32, uy: f32| uy.atan2(ux);
    let t1 = angle((dx - cxp) / rx, (dy - cyp) / ry);
    let t2 = angle((-dx - cxp) / rx, (-dy - cyp) / ry);
    let mut dt = t2 - t1;
    if sweep && dt < 0.0 {
        dt += std::f32::consts::TAU;
    } else if !sweep && dt > 0.0 {
        dt -= std::f32::consts::TAU;
    }
    let steps = ((dt.abs() / 0.35).ceil() as usize).max(2);
    (1..=steps)
        .map(|s| {
            let t = t1 + dt * s as f32 / steps as f32;
            (cx + rx * t.cos(), cy + ry * t.sin())
        })
        .collect()
}

/// Draws icon `name` in a box `size` wide, its middle at `(x, y)`, in `rgb`. Nothing for an icon
/// it does not know.
pub(super) fn draw(c: &mut Canvas, name: &str, x: f32, y: f32, size: f32, rgb: Rgb) {
    let (paths, circles, boxes) = source(name);
    let k = size / 24.0;
    let at = |(px, py): (f32, f32)| (x + (px - 12.0) * k, y + (py - 12.0) * k);
    let t = (2.0 * k).max(1.2);
    for d in paths {
        for line in polylines(d) {
            if line.len() == 1 {
                c.disc(at(line[0]).0, at(line[0]).1, t / 2.0, rgb);
            }
            for w in line.windows(2) {
                c.line(at(w[0]), at(w[1]), t, rgb);
            }
        }
    }
    for &(cx, cy, r) in circles {
        let (cx, cy) = at((cx, cy));
        c.ring(cx, cy, r * k, t, rgb);
    }
    for &(bx, by, bw, bh, r) in boxes {
        let (x0, y0) = at((bx, by));
        c.round_outline(x0, y0, x0 + bw * k, y0 + bh * k, r * k, t, rgb, 1.0);
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn paths_become_lines() {
        let p = polylines("M3 12h18v4.5H3z");
        assert_eq!(p, vec![vec![(3.0, 12.0), (21.0, 12.0), (21.0, 16.5), (3.0, 16.5), (3.0, 12.0)]]);
        let two = polylines("M6 16.5V19M18 16.5V19");
        assert_eq!(two.len(), 2);
        // ".6 1.6-1.9" is three numbers.
        let curve = polylines("M0 0c-.6 1.6-1.9 2.5-3.5 2.5");
        assert!((curve[0].last().unwrap().0 + 3.5).abs() < 1e-4);
        // A half circle ends where it says.
        let a = polylines("M5.5 10a6.5 6.5 0 0 1 13 0");
        let end = *a[0].last().unwrap();
        assert!((end.0 - 18.5).abs() < 1e-3 && (end.1 - 10.0).abs() < 1e-3);
        assert!(a[0].iter().any(|p| p.1 < 4.0), "it bulges up: {:?}", a[0]);
    }

    #[test]
    fn every_icon_draws() {
        let mut c = Canvas::new(64, 64, false).unwrap();
        for name in ["car", "heli", "boat", "pin", "map", "shirt", "wallet", "users", "book", "flag", "sliders", "shield", "logout", "search", "repeat", "info", "plane", "anchor", "chat"] {
            draw(&mut c, name, 32.0, 32.0, 24.0, (255, 255, 255));
        }
        assert!(c.px().chunks_exact(4).any(|p| p[0] > 0));
        // The star and the wrench close where they began, inside the box.
        for name in ["star", "wrench"] {
            let (paths, _, _) = source(name);
            let lines = polylines(paths[0]);
            let (first, last) = (lines[0][0], *lines[0].last().unwrap());
            assert!((first.0 - last.0).abs() < 1e-3 && (first.1 - last.1).abs() < 1e-3, "{name}");
            assert!(lines[0].iter().all(|p| (0.0..=24.0).contains(&p.0) && (0.0..=24.0).contains(&p.1)), "{name}: {:?}", lines[0]);
        }
    }
}
