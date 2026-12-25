/// Hue in degrees, saturation and value in percent. A gray keeps its hue here, which `#rrggbb` cannot.
#[derive(Debug, Clone, Copy, PartialEq)]
pub struct Hsv(pub [f64; 3]);

impl Hsv {
    pub const MAX: [f64; 3] = [359.0, 100.0, 100.0];
    pub const NAMES: [&str; 3] = ["Hue", "Saturation", "Brightness"];

    pub fn from_hex(text: &str) -> Option<Self> {
        let [r, g, b] = rgb(text)?.map(|c| f64::from(c) / 255.0);
        let max = r.max(g).max(b);
        let range = max - r.min(g).min(b);
        let hue = match range {
            0.0 => 0.0,
            _ if max == r => (g - b) / range,
            _ if max == g => (b - r) / range + 2.0,
            _ => (r - g) / range + 4.0,
        };
        let saturation = if max > 0.0 { range / max } else { 0.0 };
        Some(Hsv([(hue * 60.0).rem_euclid(360.0), saturation * 100.0, max * 100.0]))
    }

    pub fn to_hex(self) -> String {
        let [h, s, v] = [self.0[0] / 60.0, self.0[1] / 100.0, self.0[2] / 100.0];
        let channel = |n: f64| {
            let k = (n + h) % 6.0;
            ((v - v * s * k.min(4.0 - k).clamp(0.0, 1.0)) * 255.0).round() as u8
        };
        format!("#{:02x}{:02x}{:02x}", channel(5.0), channel(3.0), channel(1.0))
    }
}

pub fn rgb(text: &str) -> Option<[u8; 3]> {
    let hex = text.strip_prefix('#').filter(|hex| hex.len() == 6 && hex.bytes().all(|b| b.is_ascii_hexdigit()))?;
    let channel = |i: usize| u8::from_str_radix(&hex[i..i + 2], 16).ok();
    Some([channel(0)?, channel(2)?, channel(4)?])
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn colors_survive_the_way_through_hue_and_back() {
        for hex in ["#000000", "#ffffff", "#7aa2f7", "#ff0000", "#00ff01", "#0100ff", "#808080", "#d0b0b1"] {
            assert_eq!(Hsv::from_hex(hex).unwrap().to_hex(), hex);
        }
        assert_eq!(Hsv::from_hex("#7aa2f7").unwrap().0.map(f64::round), [221.0, 51.0, 97.0]);
        assert_eq!(Hsv::from_hex("#12345"), None);
    }
}
