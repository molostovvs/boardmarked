//! Writes the shell completions and the man page into a directory: `cargo run --example generate -- DIR`.
//! A package build runs it, so that the command itself does not carry the generators.

#[path = "src/cli.rs"]
mod cli;

use std::{env, fs, io, path::PathBuf};

use clap::CommandFactory;
use clap_complete::Shell;

fn main() -> io::Result<()> {
    let dir: PathBuf = env::args_os().nth(1).expect("usage: generate DIR").into();
    fs::create_dir_all(&dir)?;
    for shell in [Shell::Bash, Shell::Fish, Shell::Zsh] {
        clap_complete::generate_to(shell, &mut cli::Cli::command(), "boardmarked", &dir)?;
    }
    clap_mangen::generate_to(cli::Cli::command(), &dir)
}
