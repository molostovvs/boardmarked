use std::path::PathBuf;

use boardmarked::image::Part;
use clap::{Args, Parser, Subcommand, ValueEnum};
use schemars::JsonSchema;
use serde::Deserialize;

#[derive(Parser)]
#[command(name = "boardmarked", version, max_term_width = 100, arg_required_else_help = true)]
#[command(
    about = "Controls the boardmarked animated wallpaper",
    long_about = "Controls the boardmarked animated wallpaper\n\
    \n\
    Settings live only in ~/.config/boardmarked/config.toml. Every change applies at once, without a restart."
)]
pub struct Cli {
    #[command(subcommand)]
    pub command: Command,
}

#[derive(Subcommand)]
pub enum Command {
    #[command(about = "Show what runs on each monitor, and errors")]
    Status(Json),
    #[command(about = "List the scenes")]
    List(Json),
    #[command(about = "Show a scene and its parameters")]
    Show {
        #[arg(help = "A scene id, or the path of a scene directory")]
        scene: String,
        #[command(flatten)]
        json: Json,
    },
    #[command(about = "Show a scene, or several in turn")]
    Use {
        #[arg(help = "Scene ids, a scene directory, or \"all\"")]
        #[arg(required = true, value_name = "SCENE")]
        scenes: Vec<String>,
        #[arg(help = "Only on this monitor")]
        #[arg(long, value_name = "NAME")]
        output: Option<String>,
    },
    #[command(
        about = "Change a setting",
        long_about = "Change a setting\n\
        \n\
        Keys are written as in the config file: fps, every, pause, theme, outputs.DP-1.fps, scenes.orbits.speed, \
        scenes.orbits.params.color, scenes.orbits.light_params.color"
    )]
    Set {
        #[arg(help = "For example fps, or scenes.orbits.params.color")]
        key: String,
        #[arg(help = "A number, true, false or a text")]
        #[arg(allow_negative_numbers = true)]
        value: String,
    },
    #[command(about = "Show a setting that applies, or the whole config file")]
    Get {
        #[arg(help = "A key as in `set`; without one the whole file")]
        key: Option<String>,
        #[command(flatten)]
        json: Json,
    },
    #[command(about = "Remove a setting, so that its default applies")]
    Unset {
        #[arg(help = "A key as in `set`")]
        key: String,
    },
    #[command(about = "Change to the next scene")]
    Next(Output),
    #[command(about = "Change to the previous scene")]
    Previous(Output),
    #[command(about = "Stop drawing until `resume`")]
    Pause,
    #[command(about = "Start drawing again")]
    Resume,
    #[command(about = "Make a new scene from a small example, or from the files of another scene")]
    New {
        #[arg(help = "Name of its directory: lowercase letters, digits and -")]
        id: String,
        #[arg(help = "Start with a copy of this scene")]
        #[arg(long, value_name = "SCENE")]
        from: Option<String>,
    },
    #[command(about = "Compile a scene and measure its cost")]
    Check {
        #[arg(help = "A scene id, or the path of a scene directory")]
        scene: String,
        #[arg(
            help = "Screen size, for example 2560x1440 [default: the first monitor, or 2560x1440 while boardmarked does not run]"
        )]
        #[arg(long, value_name = "WxH", value_parser = size)]
        size: Option<(u32, u32)>,
        #[arg(help = "Animation time to measure [default: 10, or a moment that costs clearly more]")]
        #[arg(long, value_name = "SECONDS")]
        at: Option<f64>,
        #[arg(help = "Give the frames the time step of this speed, 0 to 16, and look for jumps with it")]
        #[arg(long, default_value = "1")]
        speed: f64,
        #[arg(help = "Measure with this value of a parameter; can be repeated")]
        #[arg(long, value_name = "NAME=VALUE", value_parser = param)]
        param: Vec<(String, String)>,
        #[command(flatten)]
        theme: InTheme,
        #[command(flatten)]
        json: Json,
    },
    #[command(about = "Draw a scene into a PNG file")]
    Preview {
        #[arg(help = "A scene id, or the path of a scene directory")]
        scene: String,
        #[arg(help = "[default: SCENE.png]")]
        #[arg(short, value_name = "FILE.png")]
        output: Option<PathBuf>,
        #[arg(help = "Screen size [default: as `check`; 1280 wide if the file has several pictures]")]
        #[arg(long, value_name = "WxH", value_parser = size)]
        size: Option<(u32, u32)>,
        #[arg(help = "Keep only this part of each picture, in pixels of the whole screen")]
        #[arg(long, value_name = "WxH+LEFT+TOP")]
        crop: Option<Part>,
        #[arg(help = "Animation time; can be repeated, each one is a row of the file")]
        #[arg(long, value_name = "SECONDS", default_value = "5")]
        at: Vec<f64>,
        #[arg(help = "Give the frames the time step of this speed, 0 to 16. Some scenes blur fast motion")]
        #[arg(long, default_value = "1")]
        speed: f64,
        #[arg(help = "Draw this scene, too, on the right")]
        #[arg(long, value_name = "SCENE")]
        compare: Option<String>,
        #[arg(help = "Try a parameter without saving it; can be repeated")]
        #[arg(long, value_name = "NAME=VALUE", value_parser = param)]
        param: Vec<(String, String)>,
        #[command(flatten)]
        theme: InTheme,
    },
    #[command(about = "Print how to build a scene or port a shader, for people and AI agents")]
    Guide,
    #[command(about = "Serve the Model Context Protocol on stdin and stdout, for AI agents")]
    Mcp,
}

#[derive(Args)]
pub struct InTheme {
    #[arg(help = "Draw this theme [default: the one of the wallpaper, or dark while boardmarked does not run]")]
    #[arg(long, hide_possible_values = true, value_name = "dark|light")]
    pub theme: Option<Theme>,
}

#[derive(Debug, Clone, Copy, ValueEnum, Deserialize, JsonSchema)]
#[serde(rename_all = "lowercase")]
pub enum Theme {
    Dark,
    Light,
}

impl From<Theme> for boardmarked::Theme {
    fn from(theme: Theme) -> Self {
        match theme {
            Theme::Dark => boardmarked::Theme::Dark,
            Theme::Light => boardmarked::Theme::Light,
        }
    }
}

#[derive(Args)]
pub struct Json {
    #[arg(help = "Print JSON")]
    #[arg(long)]
    pub json: bool,
}

#[derive(Args)]
pub struct Output {
    #[arg(help = "Only on this monitor")]
    #[arg(long, value_name = "NAME")]
    pub output: Option<String>,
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
