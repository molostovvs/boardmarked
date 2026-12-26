#!/bin/sh
set -eu

version=@version@
sha256=@sha256@
archive=boardmarked-$version-x86_64-linux.tar.gz
url=${BOARDMARKED_RELEASES:-https://github.com/molostovvs/boardmarked/releases/download}/v$version/$archive

bin=$HOME/.local/bin
program=$HOME/.local/lib/boardmarked
data=${XDG_DATA_HOME:-$HOME/.local/share}
unit=$data/systemd/user/boardmarked.service
linked='share/icons/hicolor/scalable/apps/* share/man/man?/* share/bash-completion/completions/* share/fish/vendor_completions.d/*'
from_source='https://github.com/molostovvs/boardmarked#from-source'

fail() { echo "boardmarked: $*" >&2; exit 1; }

stop() {
    systemctl --user stop boardmarked 2>/dev/null || :
    ! pkill -x -u "$(id -u)" boardmarkedd 2>/dev/null || sleep 0.2
}

remove_links() {
    [ -d "$program" ] || return 0
    (cd "$program" && for file in $linked; do rm -f "$data/${file#share/}"; done)
    rm -f "$bin/boardmarked" "$bin/boardmarkedd" "$bin/boardmarked-gui" "$unit" "$data/applications/boardmarked.desktop" "$data/applications/boardmarkedd.desktop"
}

if [ "${1-}" = --uninstall ]; then
    systemctl --user disable boardmarked 2>/dev/null || :
    stop
    remove_links
    rm -rf "$program"
    systemctl --user daemon-reload 2>/dev/null || :
    echo "boardmarked is removed. Your settings in ${XDG_CONFIG_HOME:-$HOME/.config}/boardmarked and your scenes in $data/boardmarked are still there."
    exit
fi

[ "$(uname -sm)" = 'Linux x86_64' ] || fail "there is no ready program for $(uname -sm). Build it: $from_source"

mkdir -p "$bin" "$HOME/.local/lib" "$data/applications" "$data/systemd/user"
new=$(mktemp -d "$HOME/.local/lib/.boardmarked.XXXXXX")
trap 'rm -rf "$new"' EXIT
trap 'exit 1' HUP INT PIPE TERM
curl -fsSL "$url" -o "$new/$archive" || fail "cannot download $url"
(cd "$new" && echo "$sha256  $archive" | sha256sum -c - >/dev/null && tar -xzf "$archive") || fail "the download is damaged, try again"
for name in boardmarkedd boardmarked; do
    problem=$("$new/boardmarked/bin/$name" --version 2>&1 >/dev/null) || fail "$name does not start here: $problem
It needs glibc 2.39 or later, libwayland-client and the Vulkan loader (libvulkan.so.1). Otherwise build it: $from_source"
done

remove_links
rm -rf "$program"
mv "$new/boardmarked" "$program"
rm -rf "$new"
ln -s "$program/bin/boardmarked" "$program/bin/boardmarkedd" "$program/bin/boardmarked-gui" "$bin"
(cd "$program" && for file in $linked; do
    mkdir -p "$data/$(dirname "${file#share/}")"
    ln -s "$program/$file" "$data/${file#share/}"
done)
sed "s#/boardmarked/bin/#$bin/#" "$program/lib/systemd/user/boardmarked.service" > "$unit"
sed "s#^Exec=.*/#Exec=#; s#^Exec=#Exec=$bin/#" "$program/share/applications/boardmarked.desktop" > "$data/applications/boardmarked.desktop"
sed "s#^Exec=.*#Exec=$(realpath "$program")/bin/boardmarkedd#" "$program/share/applications/boardmarkedd.desktop" > "$data/applications/boardmarkedd.desktop"

run=boardmarked
[ "$(command -v boardmarked || :)" = "$bin/boardmarked" ] || run=$bin/boardmarked
if [ -z "${WAYLAND_DISPLAY-}" ]; then
    echo "boardmarked $version is installed. Here is no Wayland desktop, so start it there: systemctl --user enable --now boardmarked"
    exit
fi

starts_by_itself=false
stop
if systemctl --user daemon-reload 2>/dev/null; then
    systemctl --user show-environment | grep -q '^WAYLAND_DISPLAY=' || systemctl --user import-environment WAYLAND_DISPLAY
    systemctl --user reset-failed boardmarked 2>/dev/null || :
    systemctl --user start boardmarked || :
    log='journalctl --user -u boardmarked -n 5 -o cat --no-pager'
    ! systemctl --user is-active -q graphical-session.target || starts_by_itself=true
else
    "$bin/boardmarkedd" > "$program/log" 2>&1 < /dev/null &
    log="cat $program/log"
fi
status='' tries=50
while [ $tries -gt 0 ]; do
    status=$("$bin/boardmarked" status 2>/dev/null) || status=''
    case $status in '' | *'  -  '*) sleep 0.1 ;; *) break ;; esac
    tries=$((tries - 1))
done
[ -n "$status" ] || fail "it is installed, but does not run: $($log)"
systemctl --user enable -q boardmarked 2>/dev/null || :

echo "$status"
echo "boardmarked $version runs. Next:
  $run list         shows all scenes
  $run use rain     puts one on the desktop
  $run-gui          opens the window with all settings
  $run guide        tells an agent how to make a new scene"
$starts_by_itself || echo "To have it after the next login, let your compositor start $bin/boardmarkedd, for example with exec-once in Hyprland or exec in Sway."
others=$(pgrep -lx 'hyprpaper|swaybg|swww-daemon|awww-daemon|mpvpaper|wpaperd' 2>/dev/null | cut -d' ' -f2 | sort -u | tr '\n' ' ' || :)
[ -z "$others" ] || echo "Another wallpaper program runs too and may cover this one: ${others% }. Stop it, and take it out of your autostart."
