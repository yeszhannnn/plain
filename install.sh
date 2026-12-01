#!/bin/sh
# Install plain, the Plain compiler:  curl -fsSL https://raw.githubusercontent.com/yeszhannnn/plain/main/install.sh | sh
# It downloads the newest release for this computer (Linux or macOS, x86_64 or arm64), checks its SHA-256,
# puts plain in ~/.local/bin (or PLAIN_INSTALL_DIR), and says what else building programs needs.
# PLAIN_VERSION=v0.2.0 picks a release; PLAIN_DOWNLOAD is another place with the same files (a mirror).
set -eu

REPO="yeszhannnn/plain"
DIR="${PLAIN_INSTALL_DIR:-$HOME/.local/bin}"

case "$(uname -s)" in
  Linux) os=linux ;;
  Darwin) os=macos ;;
  *) echo "plain has builds for Linux and macOS. On Windows use WSL." >&2; exit 1 ;;
esac
case "$(uname -m)" in
  x86_64 | amd64) arch=x86_64 ;;
  arm64 | aarch64) arch=aarch64 ;;
  *) echo "There is no build of plain for $(uname -m); build it with: cargo install --path compiler-rs" >&2; exit 1 ;;
esac

if [ -n "${PLAIN_VERSION:-}" ]; then
  version="$PLAIN_VERSION"
else
  version=$(curl -fsSL "https://api.github.com/repos/$REPO/releases/latest" | sed -n 's/.*"tag_name": *"\([^"]*\)".*/\1/p' | head -n 1)
fi
if [ -z "$version" ]; then
  echo "I couldn't find a release of plain. Build it from the source: cargo install --path compiler-rs" >&2
  exit 1
fi

name="plain-$version-$arch-$os"
url="${PLAIN_DOWNLOAD:-https://github.com/$REPO/releases/download}/$version/$name.tar.gz"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
echo "Downloading $name"
curl -fsSL "$url" -o "$work/$name.tar.gz"
curl -fsSL "$url.sha256" -o "$work/$name.tar.gz.sha256"
(cd "$work" && if command -v sha256sum >/dev/null; then sha256sum -c "$name.tar.gz.sha256"; else shasum -a 256 -c "$name.tar.gz.sha256"; fi) >/dev/null || {
  echo "The download does not match its SHA-256, so it was not installed." >&2
  exit 1
}
tar xzf "$work/$name.tar.gz" -C "$work"
mkdir -p "$DIR"
cp "$work/$name/plain" "$DIR/plain"
chmod +x "$DIR/plain"
echo "Installed $("$DIR/plain" --version) in $DIR"

case ":$PATH:" in
  *":$DIR:"*) ;;
  *) echo "Add $DIR to PATH, for example: echo 'export PATH=\"$DIR:\$PATH\"' >> ~/.profile" ;;
esac

missing=""
command -v clang >/dev/null || missing="$missing clang"
if [ "$os" = linux ]; then
  [ -e /usr/include/gc.h ] || [ -e /usr/include/gc/gc.h ] || missing="$missing libgc"
  [ -n "$missing" ] && echo "To build programs plain also needs:$missing. On Ubuntu or Debian:
  sudo apt install clang lld libgc-dev libcurl4-openssl-dev libsqlite3-dev"
else
  prefix=$(brew --prefix 2>/dev/null || echo /opt/homebrew)
  [ -e "$prefix/include/gc.h" ] || missing="$missing bdw-gc"
  [ -n "$missing" ] && echo "To build programs plain also needs:$missing.
  xcode-select --install; brew install bdw-gc"
  echo "On macOS, let clang find the GC: export CPATH=\"$prefix/include\" LIBRARY_PATH=\"$prefix/lib\""
fi
echo 'Try it: echo '\''say "Hello" five times.'\'' > hello.eng && plain run hello.eng'
