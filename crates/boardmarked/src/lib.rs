//! The files and the socket of boardmarked, for every program that is not the daemon.
//!
//! The formats are described in `docs/config.md`, `docs/scenes.md` and `docs/ipc.md`.

pub mod config;
mod dirs;
mod error;
pub mod files;
mod image;
pub mod ipc;
pub mod render;
pub mod scenes;
pub mod shadertoy;

pub use config::Config;
pub use dirs::Dirs;
pub use error::{Error, Result};
pub use scenes::Scene;
pub use toml_edit::{Array, Value};
