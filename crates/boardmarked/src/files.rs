use std::fs;
use std::io::{self, Read, Write};
use std::path::{Path, PathBuf};

use crate::error::{Error, Result, err};

const MAX_LINKS: usize = 40;
pub const MOST_BYTES_OF_A_SHADER: u64 = 4 << 20;
const MOST_DIRECTORIES: usize = 100;

pub fn write(path: &Path, content: &[u8]) -> Result<()> {
    write_if(path, content, || Ok(()))
}

pub(crate) fn write_if(path: &Path, content: &[u8], still_right: impl FnOnce() -> Result<()>) -> Result<()> {
    let target = follow_links(path)?;
    let failed = |error: std::io::Error| Error::new(format!("cannot write {}: {error}", target.display()));
    let (Some(dir), Some(name)) = (target.parent(), target.file_name()) else {
        return err!("cannot write {}: not a file path", target.display());
    };
    fs::create_dir_all(dir).map_err(failed)?;
    let temporary = dir.join(format!(".{}.{}", name.to_string_lossy(), std::process::id()));
    let written = (|| {
        let mut file = fs::File::create(&temporary)?;
        file.write_all(content)?;
        if let Ok(old) = fs::metadata(&target) {
            file.set_permissions(old.permissions())?;
        }
        file.sync_all()
    })();
    let renamed = written
        .map_err(failed)
        .and_then(|()| still_right())
        .and_then(|()| fs::rename(&temporary, &target).map_err(failed));
    renamed.inspect_err(|_| {
        let _ = fs::remove_file(&temporary);
    })
}

pub fn read_text(path: &Path, most_bytes: u64) -> io::Result<String> {
    let refuse = |why: &str| Err(io::Error::new(io::ErrorKind::InvalidData, why));
    if !fs::metadata(path)?.is_file() {
        return refuse("not a regular file");
    }
    let mut text = String::new();
    fs::File::open(path)?.take(most_bytes + 1).read_to_string(&mut text)?;
    let too_large = format!("the file is larger than {} MiB", most_bytes >> 20);
    if text.len() as u64 > most_bytes { refuse(&too_large) } else { Ok(text) }
}

#[derive(Debug, Default)]
pub struct Tree {
    pub directories: Vec<PathBuf>,
    pub files: Vec<PathBuf>,
}

pub fn visible_tree(root: &Path) -> Tree {
    let mut tree = Tree { directories: vec![root.to_path_buf()], files: Vec::new() };
    let mut next = 0;
    while let Some(directory) = tree.directories.get(next).cloned() {
        next += 1;
        for entry in fs::read_dir(directory).into_iter().flatten().flatten() {
            if entry.file_name().as_encoded_bytes().starts_with(b".") {
                continue;
            }
            match entry.file_type() {
                Ok(kind) if kind.is_dir() => {
                    if tree.directories.len() < MOST_DIRECTORIES {
                        tree.directories.push(entry.path());
                    }
                }
                _ => tree.files.push(entry.path()),
            }
        }
    }
    tree.files.sort();
    tree
}

pub fn is_inside(file: &Path, directory: &Path) -> bool {
    match (file.canonicalize(), directory.canonicalize()) {
        (Ok(file), Ok(directory)) => file.starts_with(directory),
        _ => false,
    }
}

fn follow_links(path: &Path) -> Result<PathBuf> {
    let mut path = path.to_path_buf();
    for _ in 0..MAX_LINKS {
        match fs::read_link(&path) {
            Ok(link) => path = path.parent().unwrap_or(Path::new("/")).join(link),
            Err(_) => return Ok(path),
        }
    }
    err!("{} is a loop of links", path.display())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn the_last_check_comes_when_only_the_rename_is_left() {
        let dir = std::env::temp_dir().join(format!("boardmarked-files-{}", std::process::id()));
        let path = dir.join("config.toml");
        write(&path, b"old").unwrap();
        let refused = write_if(&path, b"new", || {
            let temporary = dir.join(format!(".config.toml.{}", std::process::id()));
            assert_eq!(fs::read(temporary).unwrap(), b"new");
            err!("changed")
        });
        assert_eq!(refused, err!("changed"));
        assert_eq!(fs::read(&path).unwrap(), b"old");
        assert_eq!(fs::read_dir(&dir).unwrap().count(), 1);
        fs::remove_dir_all(dir).unwrap();
    }
}
