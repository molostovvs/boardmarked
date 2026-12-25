use std::fmt;
use std::ops::Range;
use std::path::Path;

pub type Result<T> = std::result::Result<T, Error>;

/// What is wrong and what to do about it, ready for the user.
#[derive(Debug, Clone, PartialEq)]
pub enum Error {
    /// No daemon listens on the socket.
    NotRunning,
    Message(String),
}

impl Error {
    pub fn new(message: impl Into<String>) -> Self {
        Error::Message(message.into())
    }
}

impl fmt::Display for Error {
    fn fmt(&self, f: &mut fmt::Formatter) -> fmt::Result {
        match self {
            Error::NotRunning => f.write_str("boardmarked is not running; start it with `boardmarkedd run`"),
            Error::Message(message) => f.write_str(message),
        }
    }
}

impl std::error::Error for Error {}

/// `config.toml, line 3: message`
pub(crate) fn toml_error(path: &Path, text: &str, message: &str, span: Option<Range<usize>>) -> Error {
    let line = span.and_then(|span| text.get(..span.start)).map(|before| before.matches('\n').count() + 1);
    let line = line.map(|line| format!(", line {line}")).unwrap_or_default();
    // The parser puts what it expected on a second line.
    Error::new(format!("{}{line}: {}", path.display(), message.replace('\n', ", ")))
}

/// `return err!("no scene {id}")`
macro_rules! err {
    ($($arg:tt)*) => { Err($crate::Error::Message(format!($($arg)*))) };
}
pub(crate) use err;
