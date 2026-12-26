use std::io::{BufRead, BufReader, ErrorKind, Read, Write};
use std::os::unix::net::UnixStream;
use std::time::Duration;

use serde::{Deserialize, Serialize};

use crate::error::{Error, Result, err};
use crate::{Dirs, Theme};

#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
pub struct Status {
    pub version: String,
    pub pid: u32,
    pub config: String,
    pub error: Option<String>,
    pub theme: Theme,
    pub outputs: Vec<Output>,
}

#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
pub struct Output {
    pub name: String,
    pub width: u32,
    pub height: u32,
    pub refresh: f64,
    pub scene: Option<String>,
    pub state: String,
    pub fps: Option<f64>,
    pub scale: Option<f64>,
    pub gpu_ms: Option<f64>,
    pub gpu_ms_p50: Option<f64>,
    pub gpu_ms_p95: Option<f64>,
    pub gpu_ms_max: Option<f64>,
    pub error: Option<String>,
}

const TIMEOUT: Duration = Duration::from_secs(5);

fn connect(dirs: &Dirs) -> Result<UnixStream> {
    UnixStream::connect(&dirs.socket).map_err(|error| match error.kind() {
        ErrorKind::NotFound | ErrorKind::ConnectionRefused => Error::NotRunning,
        _ => Error::new(format!("cannot connect to {}: {error}", dirs.socket.display())),
    })
}

pub fn request(dirs: &Dirs, line: &str) -> Result<Status> {
    let mut stream = connect(dirs)?;
    let mut answer = String::new();
    let exchange = (|| {
        stream.set_read_timeout(Some(TIMEOUT))?;
        stream.set_write_timeout(Some(TIMEOUT))?;
        stream.write_all(format!("{line}\n").as_bytes())?;
        stream.read_to_string(&mut answer)
    })();
    if let Err(error) = exchange {
        return match error.kind() {
            ErrorKind::WouldBlock | ErrorKind::TimedOut => err!("the daemon does not answer; look at its log"),
            _ => err!("the connection to the daemon broke: {error}"),
        };
    }
    read_answer(&answer)
}

pub fn watch(dirs: &Dirs) -> Result<impl Iterator<Item = Result<Status>>> {
    let mut stream = connect(dirs)?;
    stream.write_all(b"watch\n").map_err(|_| Error::NotRunning)?;
    Ok(BufReader::new(stream).lines().map_while(|line| Some(read_answer(&line.ok()?))))
}

fn read_answer(answer: &str) -> Result<Status> {
    #[derive(Deserialize)]
    struct Refusal {
        error: String,
    }
    serde_json::from_str(answer).or_else(|error| match serde_json::from_str::<Refusal>(answer) {
        Ok(refusal) => err!("{}", refusal.error),
        Err(_) => err!("cannot read the answer of the daemon ({error}); do both programs have the same version?"),
    })
}
