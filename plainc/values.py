"""Rules shared by the interpreter and runtime/*.c, so both print exactly the same thing."""

import json
import re

NO_SPACE_BEFORE = ".,!?;:)]"
NO_SPACE_AFTER = "(["

# Upper -> lower case pairs: Latin, Latin-1, Cyrillic and the extra Kazakh letters.
# runtime/text.c has the same table.
_PAIRS = [(c, c + 32) for c in range(0x41, 0x5B)]
_PAIRS += [(c, c + 32) for c in range(0xC0, 0xDF) if c != 0xD7]
_PAIRS += [(c, c + 32) for c in range(0x410, 0x430)]
_PAIRS += [(c, c + 80) for c in range(0x400, 0x410)]
_PAIRS += [(0x492, 0x493), (0x49A, 0x49B), (0x4A2, 0x4A3), (0x4AE, 0x4AF), (0x4B0, 0x4B1), (0x4BA, 0x4BB),
           (0x4D8, 0x4D9), (0x4E8, 0x4E9)]
LOWER = {chr(u): chr(l) for u, l in _PAIRS}
UPPER = {chr(l): chr(u) for u, l in _PAIRS}

INT_RE = re.compile(r"[ \t\r\n]*([+-]?[0-9]{1,18})[ \t\r\n]*")
DEC_RE = re.compile(r"[ \t\r\n]*([+-]?[0-9]+(\.[0-9]+)?)[ \t\r\n]*")
SPACE = " \t\r\n"


def lower(s):
    return "".join(LOWER.get(c, c) for c in s)


def upper(s):
    return "".join(UPPER.get(c, c) for c in s)


def text_same(a, b):
    return lower(a.strip(SPACE)) == lower(b.strip(SPACE))


def join_parts(pieces):
    out = ""
    for s in pieces:
        if not s:
            continue
        if out and out[-1] not in SPACE and out[-1] not in NO_SPACE_AFTER and s[0] not in SPACE \
                and s[0] not in NO_SPACE_BEFORE:
            out += " "
        out += s
    return out


def fmt_float(x):
    s = f"{x:.12g}"
    if not any(c in s for c in ".eni"):
        s += ".0"
    return s


def wrap(n):
    """64-bit wrap-around, like the machine code."""
    return ((n + 2 ** 63) % 2 ** 64) - 2 ** 63


def english_list(items):
    if not items:
        return "nothing"
    if len(items) == 1:
        return items[0]
    return ", ".join(items[:-1]) + " and " + items[-1]


KINDS = {}   # kind name -> [(field key, field words, field type)], set by the interpreter
MAX_DEPTH = 3   # things inside things inside things are shortened to "book (...)"


class Obj:
    """A thing of a declared kind. Compared by identity, like objects in Java and Python."""
    __slots__ = ("kind", "fields")

    def __init__(self, kind, fields):
        self.kind = kind
        self.fields = fields


CURRENCY = {}   # "usd" -> {"name": "dollars", "digits": 2}, set by the interpreter


def money_text(cents, cur):
    """1999 cents of dollars -> 19.99 dollars"""
    d, name = cur["digits"], cur["name"]
    sign, a = ("-" if cents < 0 else ""), abs(cents)
    if d == 0:
        return f"{sign}{a} {name}"
    return f"{sign}{a // 10 ** d}.{a % 10 ** d:0{d}d} {name}"


def half_away(x):
    """Round half away from zero, like C's llround."""
    import math
    return int(math.copysign(math.floor(abs(x) + 0.5), x))


def ratio_text(f):
    """An exact number: 0.25 and 3 when it has an end, otherwise a fraction, 1/3 (runtime: pl_ratio_text)."""
    from fractions import Fraction
    f = Fraction(f)
    d, twos, fives = f.denominator, 0, 0
    while d % 2 == 0:
        d //= 2
        twos += 1
    while d % 5 == 0:
        d //= 5
        fives += 1
    if d != 1:
        return f"{f.numerator}/{f.denominator}"
    k = max(twos, fives)
    scaled = abs(f.numerator) * 10 ** k // f.denominator
    digits = str(scaled).rjust(k + 1, "0")
    text = digits if k == 0 else digits[:-k] + "." + digits[-k:]
    return ("-" if f.numerator < 0 else "") + text


def ratio_decimals(f, places):
    """"x with 2 decimals" for an exact number, rounded half away from zero (runtime: pl_ratio_decimals)."""
    places = min(max(places, 0), 18)
    n = f.numerator * 10 ** places
    q, r = abs(n) // f.denominator, abs(n) % f.denominator
    if r * 2 >= f.denominator and r:
        q += 1
    digits = str(q).rjust(places + 1, "0")
    text = digits if places == 0 else digits[:-places] + "." + digits[-places:]
    return ("-" if n < 0 and q else "") + text


def ratio_of_text(s):
    """"  -12.345 " exactly, or None (runtime: pl_ratio_from_text). Gives "too large" as the string "large"."""
    t = s.lstrip(" \t\r\n")
    neg = t.startswith("-")
    if t[:1] in "-+" and t:
        t = t[1:]
    n, d, digits, point, i = 0, 1, 0, False, 0
    while i < len(t):
        c = t[i]
        if "0" <= c <= "9":
            if n > 2 ** 100 or d > 2 ** 100:
                return "large"
            n = n * 10 + int(c)
            if point:
                d *= 10
            digits += 1
        elif c == "." and not point:
            point = True
        else:
            break
        i += 1
    if not digits or t[i:].strip(" \t\r\n"):
        return None
    from fractions import Fraction
    return Fraction(-n if neg else n, d)


def fmt(v, t, depth=0):
    """Text of a value for printing; t is the value's type (types.Con)."""
    name = t.name
    if name.startswith("Money:"):
        return money_text(v, CURRENCY[name[6:]])
    if name.startswith("Kind:"):
        if v is None:
            return "nothing"
        kind = v.kind             # the kind it really is: a dog kept as an animal prints as a dog
        if depth >= MAX_DEPTH:
            return f"{kind} (...)"
        return f"{kind} (" + ", ".join(f"{d}: {fmt(v.fields[k], ft, depth + 1)}" for k, d, ft in KINDS[kind]) + ")"
    if name == "Bool":
        return "true" if v else "false"
    if name == "Function":
        return "function"
    if name == "Job":
        return "background work"
    if name == "Ratio":
        return ratio_text(v)
    if name == "Float":
        return fmt_float(float(v))
    if name == "Int":
        return str(v)
    if name == "Text":
        return v
    if name == "List":
        return english_list([fmt(x, t.args[0], depth) for x in v])
    if not v:
        return "nothing"
    return ", ".join(f"{fmt(k, t.args[0], depth)}: {fmt(x, t.args[1], depth)}" for k, x in v.items())


def words_of(s):
    return [w for w in re.split(r"[ \t\r\n]+", s) if w]


def lines_of(s):
    lines = s.split("\n")
    if lines and lines[-1] == "":
        lines.pop()
    return [l[:-1] if l.endswith("\r") else l for l in lines]


# ── JSON: the same text as runtime/json.c ──

def to_data(v, t):
    """A value as plain data for JSON; fields use their key ("first_name")."""
    name = t.name
    if name.startswith("Kind:"):
        return None if v is None else {k: to_data(v.fields[k], ft) for k, _, ft in KINDS[v.kind]}
    if name == "List":
        return [to_data(x, t.args[0]) for x in v]
    if name == "Map":
        return {str(k): to_data(x, t.args[1]) for k, x in v.items()}
    if name == "Float":
        return float(v)
    if name in ("Function", "Job"):
        return None
    if name == "Ratio":
        return float(v.numerator) / float(v.denominator)
    if name.startswith("Money:"):
        return v / 10 ** CURRENCY[name[6:]]["digits"]
    return v


def json_text(v, t):
    return json.dumps(to_data(v, t), ensure_ascii=False, separators=(", ", ": "))


def fits(v, t):
    """Whether JSON data has the shape of type t (fields of a thing may be missing)."""
    name = t.name
    if v is None:
        return False
    if name.startswith("Kind:"):
        return isinstance(v, dict) and all(fits(v[k] if k in v else v[d], ft)
                                           for k, d, ft in KINDS[name[5:]] if k in v or d in v)
    if name == "List":
        return isinstance(v, list) and all(fits(x, t.args[0]) for x in v)
    if name == "Map":
        return isinstance(v, dict) and all(fits(x, t.args[1]) for x in v.values())
    number = isinstance(v, (int, float)) and not isinstance(v, bool)
    if name == "Int":
        return isinstance(v, int) and not isinstance(v, bool)
    if name in ("Float", "Ratio") or name.startswith("Money:"):
        return number
    if name == "Text":
        return isinstance(v, str)
    if name == "Bool":
        return isinstance(v, bool)
    return False


def from_data(v, t):
    """JSON data read into a type; anything missing or of the wrong kind becomes zero / empty."""
    name = t.name
    if name.startswith("Kind:"):
        if not isinstance(v, dict):
            return None
        fields = {}
        for k, d, ft in KINDS[name[5:]]:
            raw = v[k] if k in v else v.get(d)
            fields[k] = from_data(raw, ft)
        return Obj(name[5:], fields)
    if name == "List":
        return [from_data(x, t.args[0]) for x in v] if isinstance(v, list) else []
    if name == "Map":
        if not isinstance(v, dict):
            return {}
        out = {}
        for k, x in v.items():
            if t.args[0].name == "Int":
                m = INT_RE.fullmatch(k)
                if not m:
                    continue
                k = int(m.group(1))
            out[k] = from_data(x, t.args[1])
        return out
    if name in ("Function", "Job"):
        return None
    number = isinstance(v, (int, float)) and not isinstance(v, bool)
    if name == "Ratio":
        from fractions import Fraction
        text = f"{v:.12g}" if isinstance(v, float) and number else str(v if number else 0)
        got = ratio_of_text(text) if "e" not in text else None
        return Fraction(0) if got in (None, "large") else got
    if name.startswith("Money:"):
        return half_away(float(v) * 10 ** CURRENCY[name[6:]]["digits"]) if number else 0
    if name == "Float":
        return float(v) if number else 0.0
    if name == "Int":
        return int(v) if number else 0
    if name == "Bool":
        return v if isinstance(v, bool) else False
    return v if isinstance(v, str) else ""


# ── the web: the same rules as runtime/web.c ──

def html_escape(s):
    return s.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;").replace('"', "&quot;").replace("'", "&#39;")


def fill_template(text, values):
    """{{name}} in the text becomes the value of name, made safe for HTML; unknown names stay as they are."""
    out, i = [], 0
    while True:
        a = text.find("{{", i)
        b = text.find("}}", a + 2) if a >= 0 else -1
        if a < 0 or b < 0:
            out.append(text[i:])
            return "".join(out)
        name = text[a + 2:b]
        if name in values:
            out.append(text[i:a] + html_escape(values[name]))
        else:
            out.append(text[i:b + 2])
        i = b + 2


def url_decode(s, plus=True):
    raw = s.replace("+", " ") if plus else s
    out, i = bytearray(), 0
    data = raw.encode("utf-8")
    while i < len(data):
        c = data[i]
        if c == 0x25 and i + 2 < len(data) + 0 and all(chr(x) in "0123456789abcdefABCDEF" for x in data[i + 1:i + 3]) \
                and i + 2 < len(data):
            out.append(int(data[i + 1:i + 3], 16))
            i += 3
        else:
            out.append(c)
            i += 1
    return out.decode("utf-8", "replace")


def form_fields(text):
    fields = {}
    for part in text.split("&"):
        if not part:
            continue
        k, _, v = part.partition("=")
        fields[url_decode(k)] = url_decode(v)
    return fields


def path_match(pattern, path):
    """/notes/{id} against /notes/5: the values of the named parts, or None."""
    ps, xs = pattern.strip("/").split("/"), path.strip("/").split("/")
    if len(ps) != len(xs):
        return None
    got = {}
    for p, x in zip(ps, xs):
        if p.startswith("{") and p.endswith("}") and len(p) > 2:
            if not x:
                return None
            got[p[1:-1]] = url_decode(x, plus=False)
        elif p != x:
            return None
    return got


def content_type(body):
    s = body.lstrip(" \t\r\n")
    if s.startswith("<"):
        return "text/html; charset=utf-8"
    if s.startswith(("{", "[")):
        return "application/json"
    return "text/plain; charset=utf-8"


# ── pages: "a page titled ... with ...", built from parts; every text in them is escaped ──

PAGE_STYLE = (
    ":root{color-scheme:light dark;--fg:#1d1d1f;--bg:#fff;--soft:#f2f2f5;--accent:#2a5bd7}"
    "@media(prefers-color-scheme:dark){:root{--fg:#ececf0;--bg:#16161a;--soft:#25252b;--accent:#7aa2ff}}"
    "*{box-sizing:border-box}"
    "body{margin:0 auto;max-width:42rem;padding:1.25rem;font:1.05rem/1.55 system-ui,-apple-system,sans-serif;"
    "color:var(--fg);background:var(--bg)}"
    "h1{font-size:1.6rem;line-height:1.25;margin:.5rem 0 1rem}"
    "a{color:var(--accent)}"
    "form{display:grid;gap:.75rem;margin:1rem 0}"
    "label{display:grid;gap:.25rem;font-weight:600}"
    "input{font:inherit;padding:.6rem .7rem;border:1px solid #8888;border-radius:.5rem;background:var(--soft);"
    "color:inherit}"
    "button{font:inherit;font-weight:600;padding:.65rem 1rem;border:0;border-radius:.5rem;background:var(--accent);"
    "color:#fff;cursor:pointer}"
    "ul{padding-left:1.2rem}li{margin:.3rem 0}"
)


def ui_page(title, body):
    t = html_escape(title)
    return ('<!doctype html><html><head><meta charset="utf-8">'
            '<meta name="viewport" content="width=device-width, initial-scale=1">'
            f'<title>{t}</title><link rel="manifest" href="/manifest.webmanifest">'
            '<link rel="icon" href="/icon.svg"><meta name="theme-color" content="#2a5bd7">'
            f'<style>{PAGE_STYLE}</style></head><body>{body}</body></html>')


def ui_part(name, args):
    """The HTML of one part of a page (runtime: pl_ui_part)."""
    a = [html_escape(x) for x in args]
    if name == "ui_heading":
        return f"<h1>{a[0]}</h1>"
    if name == "ui_paragraph":
        return f"<p>{a[0]}</p>"
    if name == "ui_button":
        return f'<button type="submit">{a[0]}</button>'
    if name == "ui_field":
        return f'<label>{a[0]}<input name="{a[0]}" type="text"></label>'
    if name == "ui_password":
        return f'<label>{a[0]}<input name="{a[0]}" type="password"></label>'
    if name == "ui_link":
        return f'<a href="{a[1]}">{a[0]}</a>'
    if name == "ui_form":
        return f'<form method="post" action="{a[0]}">{args[1]}</form>'
    if name == "ui_list":
        return "<ul>" + "".join(f"<li>{x}</li>" for x in a) + "</ul>"
    raise ValueError(name)


def app_manifest(name):
    """What makes a site installable on a phone's home screen (runtime: web.c)."""
    return json.dumps({"name": name, "short_name": name, "start_url": "/", "display": "standalone",
                       "background_color": "#ffffff", "theme_color": "#2a5bd7",
                       "icons": [{"src": "/icon.svg", "sizes": "any", "type": "image/svg+xml"}]}, ensure_ascii=False)


def app_icon(name):
    first = name[:1] or "P"
    letter = html_escape(first.upper() if first.isascii() else first)
    return ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 100 100"><rect width="100" height="100" rx="22" '
            'fill="#2a5bd7"/><text x="50" y="68" font-size="56" text-anchor="middle" fill="#fff" '
            f'font-family="sans-serif">{letter}</text></svg>')


# ───────────── patterns (regular expressions) ─────────────
# The same grammar and the same messages as runtime/pattern.c: this is a copy of its compiler that counts the
# instructions it would make (so "too long" is decided the same way) and writes a Python regular expression with
# the same meaning, which does the matching.

PATTERN_MAX_CODE = 100000
PATTERN_MAX_COUNT = 1000


class PatternError(Exception):
    pass


def _alnum(c):
    return c is not None and (48 <= c <= 57 or 65 <= c <= 90 or 97 <= c <= 122)


_SHORT = {"d": [(48, 57)], "w": [(48, 57), (65, 90), (97, 122), (95, 95)], "s": [(32, 32), (9, 13)]}


def _escaped(e):
    return 10 if e == ord("n") else 9 if e == ord("t") else e


def _class_rx(neg, ranges):
    body = "".join(f"\\U{lo:08x}" + (f"-\\U{hi:08x}" if hi != lo else "") for lo, hi in ranges)
    return "[" + ("^" if neg else "") + body + "]"


class _PatternCompiler:
    def __init__(self, source):
        self.p = [ord(c) for c in source]
        self.i = 0
        self.len = 0

    def emit(self, k=1):
        if self.len + k > PATTERN_MAX_CODE:
            raise PatternError("the pattern is too long")
        self.len += k

    def peek(self):
        return self.p[self.i] if self.i < len(self.p) else None

    def cls(self):
        neg = False
        ranges = []
        if self.peek() == ord("^"):
            neg = True
            self.i += 1
        first = True
        while True:
            ch = self.peek()
            if ch is None:
                raise PatternError("a [ is not closed")
            if ch == ord("]") and not first:
                break
            first = False
            self.i += 1
            lo = ch
            if ch == ord("\\"):
                e = self.peek()
                if e is None:
                    raise PatternError("it ends with \\")
                self.i += 1
                if chr(e) in _SHORT:
                    ranges += _SHORT[chr(e)]
                    continue
                if chr(e) in "DWS":
                    raise PatternError("\\D, \\W and \\S can't be inside [ ]")
                if _alnum(e) and chr(e) not in "nt":
                    raise PatternError("it has an escape it does not know")
                lo = _escaped(e)
            hi = lo
            if self.peek() == ord("-") and self.i + 1 < len(self.p) and self.p[self.i + 1] != ord("]"):
                self.i += 1
                hi = self.peek()
                self.i += 1
                if hi == ord("\\"):
                    e = self.peek()
                    if e is None:
                        raise PatternError("it ends with \\")
                    self.i += 1
                    if _alnum(e) and chr(e) not in "nt":
                        raise PatternError("it has an escape it does not know")
                    hi = _escaped(e)
                if hi < lo:
                    raise PatternError("a range in [ ] is the wrong way round")
            ranges.append((lo, hi))
        self.i += 1
        self.emit()
        return _class_rx(neg, ranges)

    def atom(self):
        """The Python form of one atom, or None if there is none here."""
        ch = self.peek()
        if ch is None or ch in (ord("|"), ord(")")):
            return None
        self.i += 1
        c = chr(ch)
        if c == "(":
            if self.peek() == ord("?"):
                if self.i + 1 < len(self.p) and self.p[self.i + 1] == ord(":"):
                    self.i += 2
                else:
                    raise PatternError("(? is only allowed as (?:")
            inner = self.alt()
            if self.peek() != ord(")"):
                raise PatternError("a ( is not closed")
            self.i += 1
            return "(?:" + inner + ")"
        if c == "[":
            return self.cls()
        if c in ".^$":
            self.emit()
            return {".": ".", "^": "^", "$": "\\Z"}[c]
        if c in "*+?{":
            raise PatternError("*, +, ? or { } has nothing to repeat")
        if c == "\\":
            e = self.peek()
            if e is None:
                raise PatternError("it ends with \\")
            self.i += 1
            if chr(e) in "dwsDWS":
                self.emit()
                return _class_rx(chr(e) in "DWS", _SHORT[chr(e).lower()])
            if _alnum(e) and chr(e) not in "nt":
                raise PatternError("it has an escape it does not know")
            self.emit()
            return re.escape(chr(_escaped(e)))
        self.emit()
        return re.escape(c)

    def number(self):
        v, any_ = 0, False
        while self.peek() is not None and 48 <= self.peek() <= 57:
            if v < 100000:
                v = v * 10 + self.peek() - 48
            self.i += 1
            any_ = True
        return v if any_ else None

    def seq(self):
        out = []
        while True:
            start = self.len
            a = self.atom()
            if a is None:
                return "".join(out)
            q = self.peek()
            if q == ord("*"):
                lo, hi, qs = 0, -1, "*"
            elif q == ord("+"):
                lo, hi, qs = 1, -1, "+"
            elif q == ord("?"):
                lo, hi, qs = 0, 1, "?"
            elif q == ord("{"):
                self.i += 1
                lo = self.number()
                if lo is None:
                    raise PatternError("{ } is not a count")
                hi = lo
                if self.peek() == ord(","):
                    self.i += 1
                    hi = self.number()
                    if hi is None:
                        hi = -1
                if self.peek() != ord("}"):
                    raise PatternError("{ } is not a count")
                if lo > PATTERN_MAX_COUNT or hi > PATTERN_MAX_COUNT:
                    raise PatternError("a count is too large")
                if hi != -1 and hi < lo:
                    raise PatternError("the counts in { } are the wrong way round")
                qs = "{%d}" % lo if hi == lo else "{%d,}" % lo if hi == -1 else "{%d,%d}" % (lo, hi)
            else:
                out.append(a)
                continue
            self.i += 1
            lazy = ""
            if self.peek() == ord("?"):
                lazy = "?"
                self.i += 1
            if self.peek() is not None and chr(self.peek()) in "*+?{":
                raise PatternError("*, +, ? or { } has nothing to repeat")
            blen = self.len - start
            self.len = start
            for _ in range(lo):
                self.emit(blen)
            if hi == -1:
                self.emit(2)
                self.emit(blen)
                self.emit(2)
            else:
                for _ in range(hi - lo):
                    self.emit(1)
                    self.emit(blen)
            out.append("(?:" + a + ")" + qs + lazy)

    def alt(self):
        start = self.len
        a = self.seq()
        if self.peek() != ord("|"):
            return a
        alen = self.len - start
        self.len = start
        self.emit(1)
        self.emit(alen)
        self.emit(1)
        self.i += 1
        return a + "|" + self.alt()


_PATTERNS = {}


def pattern_problem(source, whole=False):
    """Why the pattern can't be used, or None."""
    try:
        compile_pattern(source, whole)
    except PatternError as e:
        return str(e)
    return None


def compile_pattern(source, whole=False):
    key = (source, whole)
    if key not in _PATTERNS:
        c = _PatternCompiler(source)
        rx = c.alt()
        if c.peek() == ord(")"):
            raise PatternError("a ) has no (")
        c.emit(2 if whole else 1)
        _PATTERNS[key] = re.compile(rx, re.ASCII)
    return _PATTERNS[key]


def pattern_matches(text, source, whole):
    rx = compile_pattern(source, whole)
    return (rx.fullmatch(text) if whole else rx.search(text)) is not None


def pattern_spans(text, source):
    """Where every match is, left to right; a match of no letters is skipped."""
    rx = compile_pattern(source)
    out, pos = [], 0
    while pos <= len(text):
        m = rx.search(text, pos)
        if not m:
            break
        if m.end() == m.start():
            pos = m.start() + 1
            continue
        out.append(m.span())
        pos = m.end()
    return out


def pattern_replace(text, source, by):
    pieces, at = [], 0
    for s, e in pattern_spans(text, source):
        pieces += [text[at:s], by]
        at = e
    return "".join(pieces) + text[at:]
