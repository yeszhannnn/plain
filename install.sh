#!/bin/sh
# Install plain with one command (Linux or macOS):
#
#   curl -fsSL https://raw.githubusercontent.com/yeszhannnn/plain/main/install.sh | sh
#
# It downloads the newest release for this computer, checks its SHA-256, unpacks it into ~/.plain and puts the
# plain command in ~/.local/bin, adding that folder to PATH if it isn't there. A release carries its own C
# compiler and garbage collector, so nothing else needs installing. To remove plain: rm -rf ~/.plain ~/.local/bin/plain
#
# PLAIN_VERSION=v0.3.0 picks a release; PLAIN_HOME and PLAIN_INSTALL_DIR pick the two folders;
# PLAIN_NO_MODIFY_PATH=1 leaves PATH alone; PLAIN_DOWNLOAD is another place with the same files (a mirror).
set -eu

REPO="yeszhannnn/plain"
HOME_DIR="${PLAIN_HOME:-$HOME/.plain}"
BIN="${PLAIN_INSTALL_DIR:-$HOME/.local/bin}"

case "$(uname -s)" in
  Linux) os=linux ;;
  Darwin) os=macos ;;
  *) echo "plain has builds for Linux and macOS. On Windows use WSL." >&2; exit 1 ;;
esac
case "$(uname -m)" in
  x86_64 | amd64) arch=x86_64 ;;
  arm64 | aarch64) arch=aarch64 ;;
  *) echo "There is no build of plain for $(uname -m); build it from the source: cargo install --path compiler-rs" >&2; exit 1 ;;
esac
# A terminal running under Rosetta on an Apple silicon Mac still gets the build for Apple silicon
if [ "$os" = macos ] && [ "$arch" = x86_64 ] && [ "$(sysctl -n sysctl.proc_translated 2>/dev/null || true)" = 1 ]; then
  arch=aarch64
fi

if [ -n "${PLAIN_VERSION:-}" ]; then
  version="$PLAIN_VERSION"
else
  version=$(curl -fsSL "https://api.github.com/repos/$REPO/releases/latest" 2>/dev/null | sed -n 's/.*"tag_name": *"\([^"]*\)".*/\1/p' | head -n 1)
  # The API answers 60 requests an hour for each address; past that, the release page's own address says it
  [ -n "$version" ] || version=$(curl -fsSLI -o /dev/null -w '%{url_effective}' "https://github.com/$REPO/releases/latest" | sed -n 's|.*/releases/tag/||p')
fi
if [ -z "$version" ]; then
  echo "I couldn't find a release of plain. Build it from the source: cargo install --path compiler-rs" >&2
  exit 1
fi

name="plain-$version-$arch-$os"
url="${PLAIN_DOWNLOAD:-https://github.com/$REPO/releases/download}/$version/$name.tar.gz"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
echo "Downloading plain $version for $arch $os"
curl -fSL --progress-bar "$url" -o "$work/$name.tar.gz" || {
  echo "Release $version has no build for $arch $os." >&2
  exit 1
}
curl -fsSL "$url.sha256" -o "$work/$name.tar.gz.sha256"
(cd "$work" && if command -v sha256sum >/dev/null; then sha256sum -c "$name.tar.gz.sha256"; else shasum -a 256 -c "$name.tar.gz.sha256"; fi) >/dev/null || {
  echo "The download does not match its SHA-256, so it was not installed." >&2
  exit 1
}
tar xzf "$work/$name.tar.gz" -C "$work"
mkdir -p "$BIN"

if [ -x "$work/$name/bin/plain" ]; then
  # plain with its own C compiler and GC: the folder replaces the one installed before, all at once
  rm -rf "$HOME_DIR.new"
  mkdir -p "$(dirname "$HOME_DIR")"
  mv "$work/$name" "$HOME_DIR.new"
  rm -rf "$HOME_DIR"
  mv "$HOME_DIR.new" "$HOME_DIR"
  ln -sf "$HOME_DIR/bin/plain" "$BIN/plain"
  own_compiler=yes
else
  # releases before v0.3.0 hold only the plain command
  rm -f "$BIN/plain"
  cp "$work/$name/plain" "$BIN/plain"
  chmod +x "$BIN/plain"
  own_compiler=no
fi
echo "Installed $("$BIN/plain" --version) in $BIN"

case ":$PATH:" in
  *":$BIN:"*) path_ready=yes ;;
  *) path_ready=no ;;
esac
if [ "$path_ready" = no ] && [ -z "${PLAIN_NO_MODIFY_PATH:-}" ]; then
  line="export PATH=\"$BIN:\$PATH\""
  case "${SHELL:-}" in
    */zsh) rc="${ZDOTDIR:-$HOME}/.zshrc" ;;
    */bash) if [ "$os" = macos ]; then rc="$HOME/.bash_profile"; else rc="$HOME/.bashrc"; fi ;;
    */fish) rc="$HOME/.config/fish/config.fish"; line="fish_add_path \"$BIN\"" ;;
    *) rc="$HOME/.profile" ;;
  esac
  mkdir -p "$(dirname "$rc")"
  if ! grep -qsF "$line" "$rc"; then
    printf '\n# plain\n%s\n' "$line" >> "$rc"
    echo "Added $BIN to PATH in $rc"
  fi
fi

if [ "$own_compiler" = yes ]; then
  # The first build prepares Zig's C library for this computer (once, a few seconds); do it now
  echo "Getting the C compiler ready"
  printf 'say "Plain is ready.".\n' > "$work/ready.eng"
  if "$BIN/plain" build "$work/ready.eng" -o "$work/ready" >/dev/null && "$work/ready"; then
    :
  else
    echo "Building a first program failed. Please report it: https://github.com/$REPO/issues" >&2
    exit 1
  fi
else
  echo "This release needs clang and the Boehm GC to build programs (on Ubuntu or Debian: sudo apt install clang libgc-dev)."
fi

[ "$path_ready" = yes ] || echo "Open a new terminal (or run: export PATH=\"$BIN:\$PATH\") to use plain."
echo 'Try it: echo '\''say "Hello" five times.'\'' > hello.eng && plain run hello.eng'
