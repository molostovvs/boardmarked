use std::collections::HashMap;
use std::fs;
use std::hash::{DefaultHasher, Hash, Hasher};
use std::path::{Path, PathBuf};

use crate::pictures;

pub fn file() -> PathBuf {
    pictures::cache_dir().join("gpu-ms")
}

pub fn graphics_cards() -> String {
    let entries = fs::read_dir("/sys/class/drm").into_iter().flatten().flatten();
    let is_a_card = |name: &str| name.starts_with("card") && !name.contains('-');
    let cards = entries.filter(|entry| is_a_card(&entry.file_name().to_string_lossy()));
    let mut models: Vec<_> = cards.filter_map(|card| fs::read(card.path().join("device/uevent")).ok()).collect();
    models.sort();
    let mut hasher = DefaultHasher::new();
    models.hash(&mut hasher);
    format!("{:016x}", hasher.finish())
}

pub fn read(file: &Path, cards: &str) -> HashMap<String, f64> {
    let text = fs::read_to_string(file).unwrap_or_default();
    let mut lines = text.lines();
    if lines.next() != Some(cards) {
        return HashMap::new();
    }
    lines
        .filter_map(|line| line.split_once(' ').and_then(|(scene, ms)| Some((scene.into(), ms.parse().ok()?))))
        .collect()
}

pub fn write(file: &Path, cards: &str, costs: &HashMap<String, f64>) {
    let lines: String = costs.iter().map(|(scene, ms)| format!("{scene} {ms}\n")).collect();
    pictures::try_to_cache(file, format!("{cards}\n{lines}").as_bytes());
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn times_from_another_graphics_card_are_forgotten() {
        let file = std::env::temp_dir().join(format!("boardmarked-costs-{}", std::process::id()));
        let costs = HashMap::from([("rain".to_owned(), 0.31), ("/home/me/my-scene".to_owned(), 2.0)]);
        write(&file, "old card", &costs);
        assert_eq!(read(&file, "new card"), HashMap::new());
        fs::write(&file, "rain 0.31\n").unwrap();
        assert_eq!(read(&file, "old card"), HashMap::new(), "a file of version 0.1");
        fs::remove_file(&file).unwrap();
    }

    #[test]
    fn times_from_the_same_graphics_card_stay() {
        let file = std::env::temp_dir().join(format!("boardmarked-costs-same-{}", std::process::id()));
        let costs = HashMap::from([("rain".to_owned(), 0.31), ("/home/me/my-scene".to_owned(), 2.0)]);
        write(&file, &graphics_cards(), &costs);
        assert_eq!(read(&file, &graphics_cards()), costs);
        fs::remove_file(&file).unwrap();
    }
}
