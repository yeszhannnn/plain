"""engc.py lsp: a small Language Server for editors (stdio, Content-Length framing).

It checks the program on every change and shows the problem at its line; hovering over a sentence shows
how the compiler read it (as in "engc.py explain")."""

import json
import os
import sys
from urllib.parse import unquote, urlparse

from .errors import EngError


def read_message(inp):
    length = None
    while True:
        line = inp.readline()
        if not line:
            return None
        line = line.decode("ascii", "replace").strip()
        if not line:
            break
        name, _, value = line.partition(":")
        if name.lower() == "content-length":
            length = int(value)
    if length is None:
        return None
    return json.loads(inp.read(length).decode("utf-8"))


def write_message(out, msg):
    body = json.dumps(msg, ensure_ascii=False).encode("utf-8")
    out.write(f"Content-Length: {len(body)}\r\n\r\n".encode("ascii") + body)
    out.flush()


def path_of(uri):
    u = urlparse(uri)
    return unquote(u.path) if u.scheme == "file" else uri


class Server:
    def __init__(self, out):
        self.out = out
        self.docs = {}

    def compile(self, uri):
        import engc
        return engc.compile_source(self.docs[uri], path_of(uri))

    def diagnose(self, uri):
        found = []
        try:
            self.compile(uri)
        except EngError as e:
            lines = self.docs[uri].split("\n")
            if e.file and os.path.abspath(e.file) != os.path.abspath(path_of(uri)):
                where = f"{os.path.basename(e.file)}, line {e.line}: " if e.line else f"{os.path.basename(e.file)}: "
                line, msg = 0, where + e.message
            else:
                line, msg = max((e.line or 1) - 1, 0), e.message
            end = len(lines[line]) if line < len(lines) else 0
            found.append({"range": {"start": {"line": line, "character": 0}, "end": {"line": line, "character": end}},
                          "severity": 1, "source": "plain", "message": msg})
        except RecursionError:
            pass
        self.notify("textDocument/publishDiagnostics", {"uri": uri, "diagnostics": found})

    def hover(self, uri, line):
        from .explain import explain
        try:
            program = self.compile(uri)
        except EngError:
            return None
        rows, here = [], True
        for r in explain(program.prog, program.types, program.file).split("\n"):
            if " | " not in r:
                here = r[:-1] == os.path.basename(program.file)      # the heading of a file
            elif here and r.split(" | ", 1)[0].strip() == str(line + 1):
                rows.append(r.split(" | ", 1)[1])
        if not rows:
            return None
        return {"contents": {"kind": "markdown", "value": "Read as:\n```\n" + "\n".join(rows) + "\n```"}}

    def notify(self, method, params):
        write_message(self.out, {"jsonrpc": "2.0", "method": method, "params": params})

    def handle(self, msg):
        method, params, mid = msg.get("method"), msg.get("params") or {}, msg.get("id")
        result = None
        if method == "initialize":
            result = {"capabilities": {"textDocumentSync": 1, "hoverProvider": True},
                      "serverInfo": {"name": "plain"}}
        elif method in ("textDocument/didOpen", "textDocument/didChange"):
            doc = params["textDocument"]
            text = doc["text"] if method == "textDocument/didOpen" else params["contentChanges"][-1]["text"]
            self.docs[doc["uri"]] = text
            self.diagnose(doc["uri"])
        elif method == "textDocument/didClose":
            uri = params["textDocument"]["uri"]
            self.docs.pop(uri, None)
            self.notify("textDocument/publishDiagnostics", {"uri": uri, "diagnostics": []})
        elif method == "textDocument/hover":
            uri = params["textDocument"]["uri"]
            if uri in self.docs:
                result = self.hover(uri, params["position"]["line"])
        elif method == "exit":
            return False
        if mid is not None and method is not None:
            write_message(self.out, {"jsonrpc": "2.0", "id": mid, "result": result})
        return True


def serve(inp=None, out=None):
    inp = inp or sys.stdin.buffer
    server = Server(out or sys.stdout.buffer)
    while True:
        msg = read_message(inp)
        if msg is None or not server.handle(msg):
            return
