//! The trash of the desktop: <https://specifications.freedesktop.org/trash-spec/>. File managers can restore from it.

use std::fmt::Write as _;
use std::fs::{self, DirBuilder, File};
use std::io::{self, ErrorKind, Write as _};
use std::os::unix::ffi::OsStrExt;
use std::os::unix::fs::DirBuilderExt;
use std::path::Path;
use std::process::Command;

pub fn put(dir: &Path, trash: &Path) -> io::Result<()> {
    let (files, notes) = (trash.join("files"), trash.join("info"));
    for dir in [&files, &notes] {
        DirBuilder::new().recursive(true).mode(0o700).create(dir)?;
    }
    let name = dir.file_name().unwrap_or_default().to_string_lossy();
    // The specification asks for local time, which the standard library does not know.
    let date = Command::new("date").arg("+%Y-%m-%dT%H:%M:%S").output()?.stdout;
    let note = format!("[Trash Info]\nPath={}\nDeletionDate={}\n", escape(dir), String::from_utf8_lossy(&date).trim());
    let mut number = 1;
    loop {
        let unique = if number == 1 { name.to_string() } else { format!("{name}.{number}") };
        number += 1;
        let path = notes.join(format!("{unique}.trashinfo"));
        // Creating the note reserves the name, also from other programs.
        let mut file = match File::create_new(&path) {
            Err(error) if error.kind() == ErrorKind::AlreadyExists => continue,
            file => file?,
        };
        if files.join(&unique).symlink_metadata().is_ok() {
            fs::remove_file(&path)?;
            continue;
        }
        let moved = file.write_all(note.as_bytes()).and_then(|()| fs::rename(dir, files.join(&unique)));
        if moved.is_err() {
            let _ = fs::remove_file(&path);
        }
        return moved;
    }
}

fn escape(path: &Path) -> String {
    let mut text = String::new();
    for &byte in path.as_os_str().as_bytes() {
        match byte {
            b'/' | b'-' | b'_' | b'.' | b'~' => text.push(byte.into()),
            _ if byte.is_ascii_alphanumeric() => text.push(byte.into()),
            _ => write!(text, "%{byte:02X}").expect("a String takes everything"),
        }
    }
    text
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn a_scene_can_be_restored_from_the_trash() {
        let root = std::env::temp_dir().join(format!("boardmarked-trash-{}", std::process::id()));
        let (dir, trash) = (root.join("my scenes/rain"), root.join("Trash"));
        for content in ["first", "second"] {
            fs::create_dir_all(&dir).unwrap();
            fs::write(dir.join("scene.toml"), content).unwrap();
            put(&dir, &trash).unwrap();
            assert!(!dir.exists());
        }
        assert_eq!(fs::read_to_string(trash.join("files/rain/scene.toml")).unwrap(), "first");
        assert_eq!(fs::read_to_string(trash.join("files/rain.2/scene.toml")).unwrap(), "second");
        let note = fs::read_to_string(trash.join("info/rain.2.trashinfo")).unwrap();
        let lines: Vec<_> = note.lines().collect();
        assert_eq!(lines[0], "[Trash Info]");
        assert!(lines[1].starts_with("Path=/") && lines[1].ends_with("/my%20scenes/rain"), "{note}");
        assert_eq!(lines[2].len(), "DeletionDate=2026-12-26T01:02:03".len(), "{note}");

        assert!(put(&dir, &trash).is_err(), "it is not there any more");
        assert_eq!(fs::read_dir(trash.join("info")).unwrap().count(), 2);
        fs::remove_dir_all(root).unwrap();
    }
}
