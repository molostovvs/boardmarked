use std::fs;
use std::io::Write;
use std::path::{Path, PathBuf};

use crate::error::{Error, Result, err};

const MAX_LINKS: usize = 40;

pub fn write(path: &Path, content: &[u8]) -> Result<()> {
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
        file.sync_all()?;
        fs::rename(&temporary, &target)
    })();
    written.map_err(|error| {
        let _ = fs::remove_file(&temporary);
        failed(error)
    })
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
