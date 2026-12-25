use std::env;
use std::path::PathBuf;

#[derive(Debug, Clone)]
pub struct Dirs {
    pub config: PathBuf,
    pub user_scenes: PathBuf,
    pub system_scenes: PathBuf,
    pub socket: PathBuf,
}

impl Dirs {
    pub fn from_env() -> Self {
        let home = env::var_os("HOME").map(PathBuf::from).unwrap_or_default();
        let absolute = |name| env::var_os(name).map(PathBuf::from).filter(|path| path.is_absolute());
        let config = absolute("XDG_CONFIG_HOME").unwrap_or_else(|| home.join(".config"));
        let data = absolute("XDG_DATA_HOME").unwrap_or_else(|| home.join(".local/share"));
        let runtime = absolute("XDG_RUNTIME_DIR").unwrap_or_default();
        Dirs {
            config: config.join("boardmarked/config.toml"),
            user_scenes: data.join("boardmarked/scenes"),
            system_scenes: system_data().join("scenes"),
            socket: runtime.join("boardmarked.sock"),
        }
    }
}

fn system_data() -> PathBuf {
    if let Some(data) = env::var_os("BOARDMARKED_DATA") {
        return data.into();
    }
    let installed = env::current_exe().ok().and_then(|exe| Some(exe.parent()?.parent()?.join("share/boardmarked")));
    installed.filter(|dir| dir.is_dir()).unwrap_or_else(|| "/usr/share/boardmarked".into())
}
