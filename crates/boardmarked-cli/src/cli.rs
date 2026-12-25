use std::path::PathBuf;

use clap::{Args, Parser, Subcommand};

/// Controls the boardmarked animated wallpaper
///
/// Settings live only in ~/.config/boardmarked/config.toml. Every change applies at once, without a restart.
#[derive(Parser)]
#[command(name = "boardmarked", version, max_term_width = 100, arg_required_else_help = true)]
pub struct Cli {
    #[command(subcommand)]
    pub command: Command,
}

#[derive(Subcommand)]
pub enum Command {
    /// Show what runs on each monitor, and errors
    Status(Json),
    /// List the scenes
    List(Json),
    /// Show a scene and its parameters
    Show {
        scene: String,
        #[command(flatten)]
        json: Json,
    },
    /// Show a scene, or several in turn
    Use {
        /// Scene ids, a scene directory, or "all"
        #[arg(required = true, value_name = "SCENE")]
        scenes: Vec<String>,
        /// Only on this monitor
        #[arg(long, value_name = "NAME")]
        output: Option<String>,
    },
    /// Change a setting
    ///
    /// Keys are written as in the config file: fps, every, pause, outputs.DP-1.fps, scenes.orbits.speed,
    /// scenes.orbits.params.color
    Set { key: String, value: String },
    /// Show a setting that applies, or the whole config file
    Get {
        key: Option<String>,
        #[command(flatten)]
        json: Json,
    },
    /// Remove a setting, so that its default applies
    Unset { key: String },
    /// Change to the next scene
    Next(Output),
    /// Change to the previous scene
    Previous(Output),
    /// Stop drawing until `resume`
    Pause,
    /// Start drawing again
    Resume,
    /// Make a new scene from a small example
    New { id: String },
    /// Compile a scene and measure its cost
    Check {
        scene: String,
        /// Screen size, for example 2560x1440 [default: the first monitor]
        #[arg(long, value_name = "WxH", value_parser = size)]
        size: Option<(u32, u32)>,
        #[command(flatten)]
        json: Json,
    },
    /// Draw one frame of a scene into a PNG file
    Preview {
        scene: String,
        /// [default: SCENE.png]
        #[arg(short, value_name = "FILE.png")]
        output: Option<PathBuf>,
        #[arg(long, value_name = "WxH", default_value = "1280x720", value_parser = size)]
        size: (u32, u32),
        /// Animation time
        #[arg(long, value_name = "SECONDS", default_value_t = 5.0)]
        at: f64,
        /// Try a parameter without saving it; can be repeated
        #[arg(long, value_name = "NAME=VALUE", value_parser = param)]
        param: Vec<(String, String)>,
    },
    /// Make a scene from a Shadertoy shader
    ///
    /// SOURCE is a file with GLSL or with the JSON of Shadertoy, "-" for stdin, or a Shadertoy link. A link uses the
    /// Shadertoy.com API and needs an API key, in $SHADERTOY_KEY or ~/.local/share/boardmarked/shadertoy-key. Without a key, install the bookmark once (--bookmarklet); then a click
    /// on a shader page and `boardmarked import --clipboard --use` are enough.
    Import(Import),
    /// Serve the Model Context Protocol on stdin and stdout, for AI agents
    Mcp,
}

#[derive(Args)]
pub struct Json {
    /// Print JSON
    #[arg(long)]
    pub json: bool,
}

#[derive(Args)]
pub struct Output {
    /// Only on this monitor
    #[arg(long, value_name = "NAME")]
    pub output: Option<String>,
}

#[derive(Args)]
pub struct Import {
    #[arg(required_unless_present_any = ["clipboard", "bookmarklet"])]
    pub source: Option<String>,
    /// Take the shader from the clipboard
    #[arg(long, conflicts_with = "source")]
    pub clipboard: bool,
    /// Print the address of a bookmark that copies a shader from its Shadertoy page
    #[arg(long, conflicts_with_all = ["source", "clipboard"])]
    pub bookmarklet: bool,
    /// Name of the scene, for GLSL code that has none
    #[arg(long)]
    pub name: Option<String>,
    /// Import a shader of Shadertoy again and overwrite the changes in its scene
    #[arg(long)]
    pub replace: bool,
    /// Show the scene at once
    #[arg(long = "use")]
    pub show: bool,
    #[command(flatten)]
    pub json: Json,
}

fn size(text: &str) -> Result<(u32, u32), String> {
    let (width, height) = text.split_once('x').ok_or("write it as 1920x1080")?;
    let side = |text: &str| text.parse().ok().filter(|side| (1..=16384).contains(side));
    side(width).zip(side(height)).ok_or_else(|| "each side can be 1 to 16384".into())
}

fn param(text: &str) -> Result<(String, String), String> {
    let (name, value) = text.split_once('=').ok_or("write it as name=value")?;
    Ok((name.into(), value.into()))
}
