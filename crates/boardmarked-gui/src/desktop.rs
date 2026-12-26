use std::io::{self, BufRead, BufReader, Read, Write};
use std::os::unix::net::UnixStream;
use std::path::PathBuf;
use std::{env, iter};

use boardmarked::Theme;

const SESSION_BUS: Peer =
    Peer { name: "org.freedesktop.DBus", path: "/org/freedesktop/DBus", interface: "org.freedesktop.DBus" };
const SETTINGS: Peer = Peer {
    name: "org.freedesktop.portal.Desktop",
    path: "/org/freedesktop/portal/desktop",
    interface: "org.freedesktop.portal.Settings",
};
const CHANGES: &str = "type='signal',sender='org.freedesktop.portal.Desktop',interface='org.freedesktop.portal.Settings',member='SettingChanged',\
    arg0='org.freedesktop.appearance',arg1='color-scheme'";
const PREFERS_LIGHT: u32 = 2;

const LOGIN_AS_THE_USER_OF_THE_SOCKET: &[u8] = b"\0AUTH EXTERNAL\r\nDATA\r\nBEGIN\r\n";
const BYTE_ORDER: u8 = if cfg!(target_endian = "little") { b'l' } else { b'B' };
const METHOD_CALL: u8 = 1;
const ERROR: u8 = 3;
const PROTOCOL_VERSION: u8 = 1;
const PATH: u8 = 1;
const INTERFACE: u8 = 2;
const MEMBER: u8 = 3;
const DESTINATION: u8 = 6;
const SIGNATURE: u8 = 8;
const FIXED_HEADER_BYTES: usize = 16;
const MOST_BYTES_OF_AN_ANSWER: usize = 1 << 16;

struct Peer {
    name: &'static str,
    path: &'static str,
    interface: &'static str,
}

pub fn session_bus() -> io::Result<UnixStream> {
    let address = env::var("DBUS_SESSION_BUS_ADDRESS").unwrap_or_default();
    let named = address.split([';', ',']).find_map(|part| part.strip_prefix("unix:path=").map(PathBuf::from));
    let usual = || PathBuf::from(env::var_os("XDG_RUNTIME_DIR").unwrap_or_default()).join("bus");
    UnixStream::connect(named.unwrap_or_else(usual))
}

pub fn follow(mut bus: UnixStream, mut changed: impl FnMut(Theme)) -> io::Result<()> {
    bus.write_all(LOGIN_AS_THE_USER_OF_THE_SOCKET)?;
    bus.write_all(&call(1, &SESSION_BUS, "Hello", &[]))?;
    bus.write_all(&call(2, &SESSION_BUS, "AddMatch", &[CHANGES]))?;
    bus.write_all(&call(3, &SETTINGS, "Read", &["org.freedesktop.appearance", "color-scheme"]))?;
    let mut answers = BufReader::new(bus);
    let mut line = String::new();
    while !line.starts_with("OK") {
        line.clear();
        if answers.read_line(&mut line)? == 0 || line.starts_with("REJECTED") {
            return Err(io::ErrorKind::PermissionDenied.into());
        }
    }
    loop {
        let (kind, body) = read_message(&mut answers)?;
        match number_in_a_variant(&body) {
            Some(PREFERS_LIGHT) => changed(Theme::Light),
            Some(_) => changed(Theme::Dark),
            None if kind == ERROR => changed(Theme::Dark),
            None => {}
        }
    }
}

fn call(serial: u32, to: &Peer, member: &str, arguments: &[&str]) -> Vec<u8> {
    let mut body = Vec::new();
    arguments.iter().for_each(|argument| put_text(&mut body, argument));
    let mut fields = Vec::new();
    let texts = [(PATH, b'o', to.path), (INTERFACE, b's', to.interface), (MEMBER, b's', member)];
    for (field, kind, text) in texts.into_iter().chain([(DESTINATION, b's', to.name)]) {
        align(&mut fields, 8);
        fields.extend([field, 1, kind, 0]);
        put_text(&mut fields, text);
    }
    if !arguments.is_empty() {
        align(&mut fields, 8);
        fields.extend([SIGNATURE, 1, b'g', 0, arguments.len() as u8]);
        fields.extend(iter::repeat_n(b's', arguments.len()).chain([0]));
    }
    let mut message = vec![BYTE_ORDER, METHOD_CALL, 0, PROTOCOL_VERSION];
    for number in [body.len() as u32, serial, fields.len() as u32] {
        message.extend(number.to_ne_bytes());
    }
    message.extend(fields);
    align(&mut message, 8);
    message.extend(body);
    message
}

fn put_text(to: &mut Vec<u8>, text: &str) {
    align(to, 4);
    to.extend((text.len() as u32).to_ne_bytes());
    to.extend(text.bytes().chain([0]));
}

fn align(bytes: &mut Vec<u8>, to: usize) {
    bytes.resize(bytes.len().next_multiple_of(to), 0);
}

fn number_at(bytes: &[u8], at: usize) -> Option<u32> {
    Some(u32::from_ne_bytes(bytes.get(at..at + 4)?.try_into().ok()?))
}

fn read_message(from: &mut impl Read) -> io::Result<(u8, Vec<u8>)> {
    let mut header = [0; FIXED_HEADER_BYTES];
    from.read_exact(&mut header)?;
    let size = |at| number_at(&header, at).map_or(usize::MAX, |size| size as usize);
    let (body, fields) = (size(4), size(12));
    if header[0] != BYTE_ORDER || body.max(fields) > MOST_BYTES_OF_AN_ANSWER {
        return Err(io::ErrorKind::InvalidData.into());
    }
    let mut rest = vec![0; fields.next_multiple_of(8) + body];
    from.read_exact(&mut rest)?;
    Ok((header[1], rest.split_off(rest.len() - body)))
}

fn number_in_a_variant(body: &[u8]) -> Option<u32> {
    let signature = [1, b'u', 0];
    let end = body.windows(signature.len()).rposition(|bytes| bytes == signature)? + signature.len();
    number_at(body, end.next_multiple_of(4))
}

#[cfg(test)]
mod tests {
    use std::sync::mpsc;
    use std::thread;

    use super::*;

    fn message(kind: u8, body: &[u8]) -> Vec<u8> {
        let mut bytes = vec![BYTE_ORDER, kind, 0, PROTOCOL_VERSION];
        [body.len() as u32, 7, 5].iter().for_each(|number| bytes.extend(number.to_ne_bytes()));
        bytes.extend([8, 1, b'g', 0, 0, 0, 0, 0]);
        bytes.extend(body);
        bytes
    }

    fn body(before: &[&str], signature: &[u8], number: u32) -> Vec<u8> {
        let mut body = Vec::new();
        before.iter().for_each(|text| put_text(&mut body, text));
        body.extend(signature);
        align(&mut body, 4);
        body.extend(number.to_ne_bytes());
        body
    }

    #[test]
    fn the_answer_of_the_portal_and_its_changes_are_themes() {
        let (bus, mut portal) = UnixStream::pair().unwrap();
        let (sender, themes) = mpsc::channel();
        let follower = thread::spawn(move || follow(bus, |theme| sender.send(theme).unwrap()));
        portal.write_all(b"DATA\r\nOK 1234\r\n").unwrap();
        let (method_return, signal) = (2, 4);
        let changed = ["org.freedesktop.appearance", "color-scheme"];
        for (message, theme) in [
            (message(signal, &body(&[":1.42"], b"", 0)), None),
            (message(method_return, &body(&[], b"\x01v\0\x01u\0", 2)), Some(Theme::Light)),
            (message(signal, &body(&changed, b"\x01u\0", 1)), Some(Theme::Dark)),
            (message(signal, &body(&changed, b"\x01u\0", 2)), Some(Theme::Light)),
            (message(signal, &body(&changed, b"\x01u\0", 0)), Some(Theme::Dark)),
            (message(ERROR, &body(&["no such interface"], b"", 0)), Some(Theme::Dark)),
        ] {
            portal.write_all(&message).unwrap();
            if let Some(theme) = theme {
                assert_eq!(themes.recv().unwrap(), theme);
            }
        }
        drop(portal);
        assert!(follower.join().unwrap().is_err());
        assert!(themes.recv().is_err());
    }

    #[test]
    #[ignore = "asks the desktop that runs the test"]
    fn a_real_portal_understands_the_question() {
        let (sender, themes) = mpsc::channel();
        thread::spawn(move || follow(session_bus().unwrap(), |theme| sender.send(theme).unwrap()));
        println!("{:?}", themes.recv_timeout(std::time::Duration::from_secs(2)).unwrap());
    }
}
