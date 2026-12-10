"""Generate the README artwork with Pillow and the Open Sans and DejaVu fonts."""

from pathlib import Path

from PIL import Image, ImageColor, ImageDraw, ImageFont


ASSETS = Path(__file__).resolve().parents[1] / ".github/readme"
FONTS = Path("/usr/share/fonts/truetype")
SCALE = 2

THEMES = {
    "light": {
        "canvas": "#F8F7FD",
        "glow": "#E2DBFF",
        "surface": "#FFFFFF",
        "subtle": "#F6F2FF",
        "border": "#DAD3EE",
        "ink": "#191531",
        "muted": "#574E73",
        "violet": "#5034B4",
        "violet_surface": "#ECE6FF",
        "jade": "#00634E",
        "jade_surface": "#DDF7EE",
        "blue": "#134B9C",
        "blue_surface": "#E1EDFF",
    },
    "dark": {
        "canvas": "#16132A",
        "glow": "#33245C",
        "surface": "#211B36",
        "subtle": "#292042",
        "border": "#473965",
        "ink": "#FCFAFF",
        "muted": "#C5BADD",
        "violet": "#CCB9FF",
        "violet_surface": "#3C2B63",
        "jade": "#92E6CF",
        "jade_surface": "#14392F",
        "blue": "#AACDFF",
        "blue_surface": "#1E3556",
    },
}
LOGO = "#653DE1"


def px(*values):
    return tuple(round(value * SCALE) for value in values)


def panel(draw, box, radius, fill, outline=None):
    draw.rounded_rectangle(px(*box), radius * SCALE, fill, outline, width=SCALE)


def line(draw, points, color, width=1):
    draw.line([px(*point) for point in points], fill=color, width=width * SCALE)


def label(draw, x, y, value, size, color, style="regular"):
    face = {
        "regular": "open-sans/OpenSans-Regular.ttf",
        "bold": "open-sans/OpenSans-Bold.ttf",
        "mono": "dejavu/DejaVuSansMono.ttf",
    }[style]
    font = ImageFont.truetype(FONTS / face, size * SCALE)
    draw.text(px(x, y), value, font=font, fill=color, anchor="lt")


def logo(size):
    image = Image.new("RGBA", px(100, 100))
    draw = ImageDraw.Draw(image)
    panel(draw, (1, 1, 99, 99), 23, LOGO)
    panel(draw, (27, 23, 40, 77), 5, "#FFFFFF")
    panel(draw, (27, 23, 75, 56), 12, "#FFFFFF")
    panel(draw, (40, 35, 63, 44), 4, LOGO)
    panel(draw, (50, 64, 73, 76), 5, "#DAD0FF")
    return image.resize(px(size, size), Image.Resampling.LANCZOS)


def fade(size, start, end):
    a, b = map(ImageColor.getrgb, (start, end))
    ramp = Image.new("RGB", (256, 1))
    ramp.putdata([tuple(round(x + (y - x) * i / 255) for x, y in zip(a, b)) for i in range(256)])
    return ramp.resize(px(*size), Image.Resampling.BICUBIC)


def banner(theme):
    width, height = 936, 230
    image = fade((width, height), theme["canvas"], theme["glow"])
    mask = Image.new("L", image.size)
    panel(ImageDraw.Draw(mask), (0, 0, width - 1, height - 1), 21, 255)
    image.putalpha(mask)
    draw = ImageDraw.Draw(image)
    panel(draw, (0, 0, width - 1, height - 1), 21, None, theme["border"])

    image.alpha_composite(logo(82), px(54, 49))
    label(draw, 152, 51, "Plain", 77, theme["ink"], "bold")
    label(draw, 57, 154, "Build full-stack apps in English.", 22, theme["muted"])

    for y in range(28, 207, 13):
        for x in range(440, 909, 13):
            draw.ellipse(px(x, y, x + 1, y + 1), fill=theme["border"])

    # Show two views of the same app as its source becomes a running screen.
    panel(draw, (672, 35, 884, 194), 12, theme["surface"], theme["border"])
    draw.rectangle(px(673, 63, 883, 64), fill=theme["border"])
    for x in (685, 696, 707):
        draw.ellipse(px(x, 47, x + 5, 52), fill=theme["border"])
    panel(draw, (714, 103, 865, 127), 5, theme["subtle"])
    panel(draw, (714, 135, 865, 173), 5, theme["subtle"])
    label(draw, 713, 78, "December Budget", 14, theme["ink"], "bold")
    label(draw, 726, 110, "Spent", 9, theme["muted"], "bold")
    label(draw, 801, 109, "275,000", 9, theme["ink"], "bold")
    for y, bar_width in [(142, 79), (152, 46), (162, 29)]:
        panel(draw, (737, y, 848, y + 4), 2, theme["border"])
        panel(draw, (737, y, 737 + bar_width, y + 4), 2, theme["violet"])

    panel(draw, (434, 73, 690, 188), 12, theme["surface"], theme["border"])
    label(draw, 452, 86, "budget.eng", 10, theme["muted"], "mono")
    line(draw, ((435, 106), (689, 106)), theme["border"])
    label(draw, 452, 119, 'the app is called "December Budget".', 10, theme["violet"], "mono")
    label(draw, 452, 141, 'on the "Overview" screen', 10, theme["ink"], "mono")
    label(draw, 465, 161, 'show a heading "December".', 10, theme["ink"], "mono")
    panel(draw, (682, 126, 707, 150), 6, theme["violet_surface"], theme["border"])
    line(draw, ((688, 138), (701, 138)), theme["violet"], 2)
    line(draw, ((697, 134), (701, 138), (697, 142)), theme["violet"], 2)
    return image


def capability(theme, accent, title, detail, icon):
    width, height = 223, 53
    image = Image.new("RGBA", px(width, height))
    draw = ImageDraw.Draw(image)
    color = theme[accent]
    panel(draw, (0, 2, width - 1, height - 3), 10, theme["surface"], theme["border"])
    panel(draw, (9, 8, 42, 41), 7, theme[f"{accent}_surface"])
    icon(draw, color)
    label(draw, 51, 8, title, 10, color, "bold")
    label(draw, 51, 22, detail, 14, theme["ink"], "bold")
    return image


def screen_icon(draw, color):
    panel(draw, (16, 17, 35, 32), 2, None, color)
    line(draw, ((16, 22), (35, 22)), color)
    line(draw, ((20, 27), (26, 27)), color)


def database_icon(draw, color):
    draw.ellipse(px(17, 15, 34, 23), outline=color, width=SCALE)
    line(draw, ((17, 19), (17, 30)), color)
    line(draw, ((34, 19), (34, 30)), color)
    for y in (20, 25):
        draw.arc(px(17, y, 34, y + 9), 0, 180, fill=color, width=SCALE)


def check_icon(draw, color):
    line(draw, ((24, 17), (19, 17), (16, 20), (16, 32), (35, 32), (35, 27)), color, 2)
    line(draw, ((23, 23), (27, 27), (35, 18)), color, 2)


if __name__ == "__main__":
    ASSETS.mkdir(parents=True, exist_ok=True)
    logo(120).save(ASSETS / "plain-logo.png", optimize=True)
    for mode, theme in THEMES.items():
        banner(theme).save(ASSETS / f"plain-{mode}.png", optimize=True)
        for slug, accent, title, detail, icon in (
            ("interface", "violet", "INTERFACE", "Screens, forms & charts", screen_icon),
            ("backend", "jade", "BACKEND", "SQLite & JSON APIs", database_icon),
            ("tooling", "blue", "TOOLING", "Check, explain & run", check_icon),
        ):
            capability(theme, accent, title, detail, icon).save(
                ASSETS / f"{slug}-{mode}.png", optimize=True
            )
