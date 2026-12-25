use std::env;
use std::path::PathBuf;

/// Where boardmarked keeps its files.
#[derive(Debug, Clone)]
pub struct Dirs {
    /// `config.toml`
    pub config: PathBuf,
    /// Scenes of the user and imports.
    pub user_scenes: PathBuf,
    /// Scenes that come with boardmarked.
    pub system_scenes: PathBuf,
    pub socket: PathBuf,
    /// The API key of the user. Not beside `config.toml`, because people publish their configuration.
    pub shadertoy_key: PathBuf,
}

impl Dirs {
    pub fn from_env() -> Self {
        let home = env::var_os("HOME").map(PathBuf::from).unwrap_or_default();
        // The XDG specification says that a relative path is invalid and must be ignored.
        let xdg = |name| env::var_os(name).map(PathBuf::from).filter(|path| path.is_absolute());
        let config = xdg("XDG_CONFIG_HOME").unwrap_or_else(|| home.join(".config"));
        let data = xdg("XDG_DATA_HOME").unwrap_or_else(|| home.join(".local/share"));
        let runtime = xdg("XDG_RUNTIME_DIR").unwrap_or_default();
        Dirs {
            config: config.join("boardmarked/config.toml"),
            user_scenes: data.join("boardmarked/scenes"),
            shadertoy_key: data.join("boardmarked/shadertoy-key"),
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
