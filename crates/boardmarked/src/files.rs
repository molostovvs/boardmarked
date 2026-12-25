//! Writing files so that no reader ever sees half of one.

use std::fs;
use std::io::Write;
use std::path::{Path, PathBuf};

use crate::error::{Error, Result, err};

/// Replaces the content of `path` in one step and creates its directory. A symlink stays: its target gets the content.
pub fn write(path: &Path, content: &[u8]) -> Result<()> {
    let target = follow(path)?;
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
        file.sync_all()?;
        fs::rename(&temporary, &target)
    })();
    written.map_err(|error| {
        let _ = fs::remove_file(&temporary);
        failed(error)
    })
}

/// Also follows a link to a file that does not exist yet, which `fs::canonicalize` cannot do.
fn follow(path: &Path) -> Result<PathBuf> {
    let mut path = path.to_path_buf();
    for _ in 0..40 {
        match fs::read_link(&path) {
            Ok(link) => path = path.parent().unwrap_or(Path::new("/")).join(link),
            Err(_) => return Ok(path),
        }
    }
    err!("{} is a loop of links", path.display())
}
