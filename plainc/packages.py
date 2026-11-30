"""Packages: use "https://example.com/geometry.eng".

The compiler never goes to the network. "plain get program.eng" downloads every file the program uses
by address (and what those files use) into plain-packages/ next to the program and writes the SHA-256
of each into plain.lock. Compiling checks every downloaded file against plain.lock, so a program
builds the same way everywhere. compiler-rs/src/packages.rs does the same."""

import hashlib
import json
import os

from .errors import EngError

FOLDER = "plain-packages"
LOCK = "plain.lock"
LOCAL = ("http://127.0.0.1:", "http://localhost:", "http://127.0.0.1/", "http://localhost/")


def is_address(target):
    return target.startswith("https://") or target.startswith(LOCAL)


def joined(base_url, target):
    """A file next to base_url: "https://x.org/lib/a.eng" + "b.eng" -> "https://x.org/lib/b.eng"."""
    return base_url[:base_url.rfind("/") + 1] + target


def check_address(url, line, file):
    rest = url.split("://", 1)[1]
    parts = rest.split("/")
    if (len(parts) < 2 or not url.endswith(".eng") or any(p in ("", ".", "..") for p in parts[1:])
            or any(ch in url for ch in "?#\\ ") or not parts[0]):
        raise EngError(f'"{url}" is not the address of a Plain file. Write it like: '
                       f'use "https://example.com/lib/geometry.eng".', line, file)


def cached(root, url):
    """Where a downloaded file lives: plain-packages/<host>/<path>."""
    rest = url.split("://", 1)[1].replace(":", "_")
    return os.path.join(root, FOLDER, *rest.split("/"))


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def read_lock(root):
    try:
        with open(os.path.join(root, LOCK), encoding="utf-8") as f:
            return json.load(f).get("packages", {})
    except (OSError, ValueError):
        return {}


def write_lock(root, packages):
    text = json.dumps({"edition": "2026", "packages": dict(sorted(packages.items()))}, indent=2, ensure_ascii=False) + "\n"
    with open(os.path.join(root, LOCK), "w", encoding="utf-8") as f:
        f.write(text)


def open_package(root, main, url, line, file):
    """The text of a downloaded file, checked against plain.lock."""
    check_address(url, line, file)
    path = cached(root, url)
    want = read_lock(root).get(url)
    name = os.path.basename(main)
    try:
        with open(path, "rb") as f:
            data = f.read()
    except OSError:
        data = None
    if data is None or want is None:
        raise EngError(f'The package "{url}" is not downloaded yet. Run: plain get {name}', line, file)
    if sha256(data) != want:
        raise EngError(f'The package "{url}" is not the one recorded in plain.lock. If the change is expected, '
                       f'run: plain get {name}', line, file)
    return path, data.decode("utf-8")


def get(main, fetch, lx):
    """Download everything main uses by address. fetch(url) -> bytes. Gives the number of packages."""
    from .parser import use_target
    from .syntax import split_sentences
    root = os.path.dirname(os.path.abspath(main))
    found, done = {}, set()

    def visit(src, where, url):
        for s in split_sentences(src, where):
            target = use_target(s, lx)
            if target is None:
                continue
            if is_address(target) or url:
                address = target if is_address(target) else joined(url, target)
                check_address(address, s.line, s.file)
                if address in found:
                    continue
                try:
                    data = fetch(address)
                except OSError as e:
                    raise EngError(f'I couldn\'t download "{address}": {e}.', s.line, s.file)
                found[address] = sha256(data)
                path = cached(root, address)
                os.makedirs(os.path.dirname(path), exist_ok=True)
                with open(path, "wb") as f:
                    f.write(data)
                visit(data.decode("utf-8"), path, address)
            else:
                path = os.path.join(os.path.dirname(where), target)
                key = os.path.abspath(path)
                if key in done:
                    continue
                done.add(key)
                try:
                    with open(path, encoding="utf-8") as f:
                        visit(f.read(), path, None)
                except OSError:
                    raise EngError(f'I can\'t find the file "{target}".', s.line, s.file)

    done.add(os.path.abspath(main))
    with open(main, encoding="utf-8") as f:
        visit(f.read(), main, None)
    write_lock(root, found)
    return len(found)


def download(url):
    import urllib.request
    with urllib.request.urlopen(urllib.request.Request(url, headers={"User-Agent": "plain-get"}), timeout=30) as r:
        return r.read()
