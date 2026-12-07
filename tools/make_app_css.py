"""Put runtime/app.css, without comments and spaces, into runtime/web.c as the C string APP_CSS.

plainc/values.py reads runtime/app.css itself, with the same minify_css, so the interpreter and native programs
draw a screen byte for byte the same. Run this after changing runtime/app.css; a test checks it was run.
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, ROOT)
from plainc.values import APP_CSS  # noqa: E402

WEB_C = os.path.join(ROOT, "runtime", "web.c")
BLOCK = re.compile(r"static const char APP_CSS\[\] =\n.*?;\n", re.S)


def c_block(css):
    lines = []
    for i in range(0, len(css), 110):
        chunk = css[i:i + 110].replace("\\", "\\\\").replace('"', '\\"')
        lines.append(f'    "{chunk}"')
    return "static const char APP_CSS[] =\n" + "\n".join(lines) + ";\n"


def main():
    with open(WEB_C, encoding="utf-8") as f:
        text = f.read()
    new = BLOCK.sub(lambda m: c_block(APP_CSS), text, count=1)
    if "--check" in sys.argv:
        sys.exit(0 if new == text else "runtime/web.c is out of date: run python3 tools/make_app_css.py")
    with open(WEB_C, "w", encoding="utf-8") as f:
        f.write(new)


if __name__ == "__main__":
    main()
