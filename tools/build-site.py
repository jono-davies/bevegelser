#!/usr/bin/env python3
"""Build the module documentation pages of the Raskeld website from README.md.

    python3 tools/build-site.py

README.md is the source of truth. This script reads it and writes:

    docs/modules/index.html     the list of modules, with Build and install
                                and the Licence
    docs/modules/<name>.html    a page for each module
    docs/img/<name>.png         each panel picture, copied from screenshots/
    docs/img/raskeld-logo.png   copied from res/, with the tree that stands
                                behind the front page (bevegelser-tree.png)

It does not touch docs/index.html (the front page) or docs/style.css, which
are written by hand.

The pages are kept up with the source, which runs ahead of the release in the
VCV Library. tools/release-status.json says what the library has, and from it
the pages say what is not released yet: a line on the index, a note at the
top of a module's page, and a note under a section's heading. That file is
kept by hand and says in itself how.

How README.md is read:

  * Everything before the first module's own heading is Bevegelser's page:
    the opening paragraphs and the sections named in BEVEGELSER_SECTIONS.
  * The sections named in INDEX_SECTIONS go on the modules index.
  * The sections named in SKIPPED_SECTIONS are left out (they are about the
    source code; the README on GitHub has them).
  * Every other "## Name: what it is" heading is a module with a page of its
    own, in the order they come. A new module in the README gets a page with
    no change here, and its picture is looked for at
    screenshots/<name in plain lower-case letters>.png.

Standard library only. Nothing is fetched and nothing is sent anywhere.
"""

import html
import json
import re
import shutil
import struct
import sys
import unicodedata
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
README = ROOT / "README.md"
DOCS = ROOT / "docs"
MODULES = DOCS / "modules"
IMG = DOCS / "img"
SCREENSHOTS = ROOT / "screenshots"
LOGO = ROOT / "res" / "raskeld-logo.png"
STATUS = ROOT / "tools" / "release-status.json"
# Pictures the hand-written pages use, copied from res/ as they are.
FROM_RES = [LOGO, ROOT / "res" / "bevegelser-tree.png"]

REPO = "https://github.com/jono-davies/bevegelser"
BLOB = REPO + "/blob/main/"

# The first module has no "## Name: ..." heading of its own: it is the README's
# title, and these sections belong to it.
BEVEGELSER_SECTIONS = [
    "Quick start",
    "Editing",
    "Playing",
    "Expander: more lanes",
    "Times",
]
BEVEGELSER_TAGLINE = "arrangement automation"
INDEX_SECTIONS = ["Build and install", "Licence"]
SKIPPED_SECTIONS = ["Layout"]

# A picture shown under a section's heading, on top of each page's own panel.
SECTION_PICTURES = {
    "Expander: more lanes": ("bevegelser-expander.png", "Bevegelser with an expander beside it"),
    "Expander: a jack for each note": ("folm-expander.png", "The Folm Expander"),
    "Expander: eight patterns": ("endebyrdnes-expander.png", "The Endebyrdnes Expander"),
    "Expander: one more drum voice": ("hearm-expander.png", "The Hearm Expander"),
    "Expander: nature sounds": ("weder-expander.png", "The Weder Expander"),
}


# What the VCV Library has (see tools/release-status.json). With no such file
# the pages say nothing about it.
RELEASE = json.loads(STATUS.read_text(encoding="utf-8")) if STATUS.exists() else None
SECTIONS_NOT_RELEASED = set(RELEASE["sections_not_in_release"]) if RELEASE else set()
SECTION_NOTE = '<p class="status">Not yet in the VCV Library.</p>'


# --------------------------------------------------------------------------
# Names
# --------------------------------------------------------------------------

def plain(text):
    """'Snæd' -> 'snaed': lower-case ASCII letters, for file names."""
    text = text.lower()
    for a, b in (("æ", "ae"), ("þ", "th"), ("ð", "th"), ("ø", "o"), ("å", "a")):
        text = text.replace(a, b)
    text = unicodedata.normalize("NFKD", text)
    text = "".join(c for c in text if not unicodedata.combining(c))
    return re.sub(r"[^a-z0-9]+", "-", text).strip("-")


def github_anchor(heading):
    """The anchor GitHub gives a heading, so the README's own #links resolve."""
    text = heading.strip().lower()
    text = re.sub(r"[^\w\- ]", "", text)
    return text.replace(" ", "-")


# --------------------------------------------------------------------------
# Splitting the README into sections
# --------------------------------------------------------------------------

class Section:
    def __init__(self, title, level):
        self.title = title
        self.level = level
        self.lines = []


def read_sections(text):
    """The README as its title, its opening lines, and its '##' sections.

    '###' headings stay inside their '##' section's lines.
    """
    title = None
    opening = []
    sections = []
    current = None
    for line in text.splitlines():
        m = re.match(r"^(#{1,2})\s+(.*?)\s*$", line)
        if m and len(m.group(1)) == 1 and title is None:
            title = m.group(2)
            continue
        if m and len(m.group(1)) == 2:
            current = Section(m.group(2), 2)
            sections.append(current)
            continue
        (current.lines if current else opening).append(line)
    return title, opening, sections


# --------------------------------------------------------------------------
# Markdown, as much of it as the README uses
# --------------------------------------------------------------------------

class Renderer:
    """Turns README markdown into HTML for one page.

    `anchors` maps a GitHub heading anchor to the page (and place) it has on
    the site; `page` is the file name of the page being written, so that a
    link to a heading on the same page stays on it.
    """

    def __init__(self, anchors, page):
        self.anchors = anchors
        self.page = page
        self.used_ids = set()

    # ---- inline ----------------------------------------------------------

    def link_target(self, target):
        if re.match(r"^[a-z]+://", target) or target.startswith("mailto:"):
            return target
        if target.startswith("#"):
            place = self.anchors.get(target[1:])
            if place is None:
                warn(f"link to {target} has no heading in the README")
                return target
            page, frag = place
            if page == self.page:
                return "#" + frag if frag else "#top"
            return page + ("#" + frag if frag else "")
        # A file in the repository: send the reader to it on GitHub.
        if not (ROOT / target.split("#")[0]).exists():
            warn(f"link to {target}: no such file in the repository")
        return BLOB + target

    def inline(self, text):
        out = []
        # Code spans first, so nothing inside them is read as markdown.
        parts = re.split(r"(`[^`]*`)", text)
        for part in parts:
            if len(part) >= 2 and part.startswith("`") and part.endswith("`"):
                code = part[1:-1]
                shown = "<code>" + html.escape(code, quote=False) + "</code>"
                # A design note named in passing: link it on GitHub.
                if re.fullmatch(r"[\w\-]+-spec\.md", code) and (ROOT / code).exists():
                    shown = f'<a href="{BLOB}{code}">{shown}</a>'
                out.append(shown)
            else:
                out.append(self.inline_text(part))
        return "".join(out)

    def inline_text(self, text):
        text = html.escape(text, quote=False)

        def link(m):
            label, target = m.group(1), m.group(2)
            href = html.escape(self.link_target(html.unescape(target)), quote=True)
            return f'<a href="{href}">{label}</a>'

        text = re.sub(r"\[([^\]]+)\]\(([^)\s]+)\)", link, text)
        text = re.sub(r"\*\*(.+?)\*\*", r"<strong>\1</strong>", text)
        text = re.sub(r"(?<![\w*])\*([^*\s][^*]*?)\*(?![\w*])", r"<em>\1</em>", text)
        return text

    # ---- blocks ----------------------------------------------------------

    @staticmethod
    def cells(line):
        """Split a table row on its bars, leaving those inside code alone."""
        line = line.strip()
        if line.startswith("|"):
            line = line[1:]
        if line.endswith("|") and not line.endswith("\\|"):
            line = line[:-1]
        cells, cell, in_code = [], "", False
        i = 0
        while i < len(line):
            c = line[i]
            if c == "\\" and i + 1 < len(line) and line[i + 1] == "|":
                cell += "|"
                i += 2
                continue
            if c == "`":
                in_code = not in_code
            if c == "|" and not in_code:
                cells.append(cell.strip())
                cell = ""
            else:
                cell += c
            i += 1
        cells.append(cell.strip())
        return cells

    @staticmethod
    def is_rule(line):
        return bool(re.match(r"^\s*\|?\s*:?-{3,}:?\s*(\|\s*:?-{3,}:?\s*)*\|?\s*$", line))

    def heading_id(self, title):
        base = plain(title) or "section"
        ident, n = base, 2
        while ident in self.used_ids:
            ident = f"{base}-{n}"
            n += 1
        self.used_ids.add(ident)
        return ident

    def heading(self, title, level):
        ident = self.heading_id(title)
        return f'<h{level} id="{ident}">{self.inline(title)}</h{level}>'

    def table(self, head, rows):
        wide = " wide" if len(head) > 2 else ""
        out = [f'<table class="controls{wide}">', "<thead><tr>"]
        out += [f"<th>{self.inline(h)}</th>" for h in head]
        out.append("</tr></thead>")
        out.append("<tbody>")
        for row in rows:
            row = (row + [""] * len(head))[: len(head)]
            out.append("<tr>")
            for i, cell in enumerate(row):
                label = html.escape(re.sub(r"[`*]", "", head[i]), quote=True)
                tag = "th scope=\"row\"" if i == 0 else "td"
                out.append(f'<{tag} data-label="{label}">{self.inline(cell)}</{tag.split()[0]}>')
            out.append("</tr>")
        out.append("</tbody></table>")
        return "\n".join(out)

    def blocks(self, lines, shift=0):
        """Render lines of markdown. `shift` is added to heading levels."""
        out = []
        last_table = None        # (head, rows, index in out) of the table just written
        i = 0
        n = len(lines)
        while i < n:
            line = lines[i]
            if not line.strip():
                i += 1
                continue

            m = re.match(r"^(#{1,6})\s+(.*?)\s*$", line)
            if m:
                out.append(self.heading(m.group(2), min(6, len(m.group(1)) + shift)))
                if m.group(2) in SECTIONS_NOT_RELEASED:
                    out.append(SECTION_NOTE)
                # a heading inside a module's section can have a picture of its own
                if m.group(2) in SECTION_PICTURES and (IMG / SECTION_PICTURES[m.group(2)][0]).exists():
                    out.append(figure(*SECTION_PICTURES[m.group(2)]))
                last_table = None
                i += 1
                continue

            if line.lstrip().startswith("|"):
                block = []
                while i < n and lines[i].lstrip().startswith("|"):
                    block.append(lines[i])
                    i += 1
                if len(block) >= 2 and self.is_rule(block[1]):
                    head = self.cells(block[0])
                    rows = [self.cells(r) for r in block[2:]]
                    out.append(self.table(head, rows))
                    last_table = (head, rows, len(out) - 1)
                elif last_table and all(len(self.cells(r)) == len(last_table[0]) for r in block):
                    # Rows cut off from their table by a blank line: they are
                    # plainly more of it, so put them back.
                    head, rows, at = last_table
                    rows += [self.cells(r) for r in block]
                    out[at] = self.table(head, rows)
                else:
                    out.append("<p>" + self.inline(" ".join(b.strip() for b in block)) + "</p>")
                    last_table = None
                continue

            m = re.match(r"^\s*(?:([-*+])|(\d+)[.)])\s+", line)
            if m:
                ordered = m.group(2) is not None
                pattern = r"^\s*\d+[.)]\s+" if ordered else r"^\s*[-*+]\s+"
                items = []
                while i < n and lines[i].strip():
                    if re.match(pattern, lines[i]):
                        items.append(re.sub(pattern, "", lines[i]).strip())
                    elif items and lines[i].startswith(" "):
                        items[-1] += " " + lines[i].strip()
                    else:
                        break
                    i += 1
                tag = "ol" if ordered else "ul"
                out.append(f"<{tag}>")
                out += [f"<li>{self.inline(item)}</li>" for item in items]
                out.append(f"</{tag}>")
                last_table = None
                continue

            para = []
            while i < n and lines[i].strip() and not re.match(r"^(#{1,6}\s|\s*\|)", lines[i]) \
                    and not re.match(r"^\s*(?:[-*+]|\d+[.)])\s+", lines[i]):
                para.append(lines[i].strip())
                i += 1
            out.append("<p>" + self.inline(" ".join(para)) + "</p>")
            last_table = None
        return "\n".join(out)


# --------------------------------------------------------------------------
# Pages
# --------------------------------------------------------------------------

class Module:
    def __init__(self, name, tagline, parts):
        self.name = name
        self.tagline = tagline
        self.slug = plain(name)
        self.parts = parts          # [(heading or None, lines)]
        self.picture = None


PAGE = """<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>{title}</title>
<meta name="description" content="{description}">
<link rel="stylesheet" href="../style.css">
</head>
<body id="top">
<header class="site">
<a class="brand" href="../index.html">Raskeld</a>
<nav>
<a href="../index.html#music">Music</a>
<a href="index.html"{modules_current}>Modules</a>
<a href="{repo}">GitHub</a>
</nav>
</header>
<main>
{body}
</main>
<footer class="site">
<p>{copyright} <a href="index.html#licence">Licence</a>.</p>
<p>These pages are made from the <a href="{blob}README.md">README</a> on <a href="{repo}">GitHub</a>.</p>
</footer>
</body>
</html>
"""

warnings = []


def warn(message):
    warnings.append(message)
    print("warning: " + message, file=sys.stderr)


def text_only(markup):
    return html.unescape(re.sub(r"<[^>]+>", "", markup))


def first_sentence(lines, renderer):
    """The first sentence of a section, as plain text, for a page description."""
    for line in lines:
        if line.strip() and not line.lstrip().startswith(("|", "#", "-")):
            text = text_only(renderer.inline(line.strip()))
            m = re.match(r"(.+?[.!?])(\s|$)", text)
            return (m.group(1) if m else text)[:300]
    return ""


def png_size(path):
    """Width and height of a PNG, read from its header."""
    with open(path, "rb") as f:
        head = f.read(24)
    if len(head) < 24 or head[:8] != b"\x89PNG\r\n\x1a\n":
        return None
    return struct.unpack(">II", head[16:24])


def figure(src, alt):
    """A picture of a panel.

    A panel taller than it is wide is fitted to the page. A wider one keeps
    its height, so its lettering can be read, and is scrolled sideways: the
    stylesheet shows the line saying so wherever the panel will not fit.
    """
    size = png_size(IMG / src)
    shape, dims = "tall", ""
    if size:
        width, height = size
        dims = f' width="{width}" height="{height}"'
        ratio = width / height
        shape = "tall" if ratio <= 1.0 else "mid" if ratio <= 1.5 else "wide"
    alt = html.escape(alt, quote=True)
    if shape == "tall":
        return f'<figure class="panel tall"><img src="../img/{src}" alt="{alt}"{dims}></figure>'
    return (f'<figure class="panel {shape}"><div class="scroll" tabindex="0">'
            f'<img src="../img/{src}" alt="{alt}"{dims}></div>'
            f"<figcaption>Scroll sideways for the rest of the panel.</figcaption></figure>")


def release_state(mod):
    """'out' for a module the library does not have, 'part' for one it has
    without everything on its page, and None where there is nothing to say."""
    if not RELEASE:
        return None
    if mod.name not in RELEASE["released"]:
        return "out"
    return "part" if RELEASE["not_in_release"].get(mod.name) else None


def release_note(mod, r):
    """The note at the top of a module's page, or nothing."""
    state = release_state(mod)
    if not state:
        return ""
    version = html.escape(RELEASE["version"])
    library = f'<a href="{html.escape(RELEASE["library"], quote=True)}">VCV Library</a>'
    source = '<a href="index.html#build-and-install">built from source</a>'
    if state == "out":
        return ('<aside class="status" aria-label="Release">'
                f"<p><strong>Not yet in the VCV Library.</strong> The {library} has version {version}, "
                f"which does not have this module. It can be {source} now.</p></aside>")
    items = "".join(f"<li>{r.inline(line)}</li>" for line in RELEASE["not_in_release"][mod.name])
    return ('<aside class="status" aria-label="Release">'
            f"<p><strong>Some of this page is not yet in the VCV Library.</strong> The {library} has "
            f"version {version} of this module, which does not have:</p><ul>{items}</ul>"
            f"<p>The plugin can be {source} for these now.</p></aside>")


def write_page(path, title, description, body, copyright_line, modules_current=False):
    path.write_text(PAGE.format(
        title=html.escape(title, quote=False),
        description=html.escape(description, quote=True),
        body=body,
        repo=REPO,
        blob=BLOB,
        copyright=copyright_line,
        modules_current=' aria-current="page"' if modules_current else "",
    ), encoding="utf-8")


def build():
    title, opening, sections = read_sections(README.read_text(encoding="utf-8"))
    by_title = {s.title: s for s in sections}

    for name in BEVEGELSER_SECTIONS + INDEX_SECTIONS + SKIPPED_SECTIONS:
        if name not in by_title:
            warn(f'the README has no "## {name}" section any more')

    # ---- which section goes where ---------------------------------------
    first = Module(title, BEVEGELSER_TAGLINE, [(None, opening)])
    first.parts += [(t, by_title[t].lines) for t in BEVEGELSER_SECTIONS if t in by_title]
    modules = [first]
    claimed = set(BEVEGELSER_SECTIONS + INDEX_SECTIONS + SKIPPED_SECTIONS)
    for s in sections:
        if s.title in claimed:
            continue
        name, sep, tagline = s.title.partition(":")
        if not sep:
            warn(f'"## {s.title}" is not "Name: what it is"; it gets a page all the same')
        modules.append(Module(name.strip(), tagline.strip(), [(None, s.lines)]))

    # ---- where every README heading lands, for its #links ----------------
    anchors = {github_anchor(title): (first.slug + ".html", "")}
    for mod in modules:
        page = mod.slug + ".html"
        for heading, lines in mod.parts:
            if heading:
                anchors[github_anchor(heading)] = (page, plain(heading))
            for line in lines:
                m = re.match(r"^#{3,6}\s+(.*?)\s*$", line)
                if m:
                    anchors[github_anchor(m.group(1))] = (page, plain(m.group(1)))
    for s in sections:
        if s.title in claimed:
            continue
        anchors[github_anchor(s.title)] = (plain(s.title.partition(":")[0]) + ".html", "")
    for name in INDEX_SECTIONS:
        anchors[github_anchor(name)] = ("index.html", plain(name))

    # ---- pictures --------------------------------------------------------
    MODULES.mkdir(parents=True, exist_ok=True)
    IMG.mkdir(parents=True, exist_ok=True)
    for picture in FROM_RES:
        shutil.copyfile(picture, IMG / picture.name)
    for mod in modules:
        shot = SCREENSHOTS / (mod.slug + ".png")
        if shot.exists():
            shutil.copyfile(shot, IMG / shot.name)
            mod.picture = shot.name
        else:
            warn(f"no picture for {mod.name} at screenshots/{shot.name}")
    for name, _ in SECTION_PICTURES.values():
        if (SCREENSHOTS / name).exists():
            shutil.copyfile(SCREENSHOTS / name, IMG / name)

    # ---- the copyright line, as the README's Licence section has it ------
    copyright_line = ""
    if "Licence" in by_title:
        r = Renderer(anchors, "index.html")
        for line in by_title["Licence"].lines:
            if line.strip():
                copyright_line = r.inline(line.strip())
                break

    # ---- a page for each module -----------------------------------------
    for stale in MODULES.glob("*.html"):
        stale.unlink()

    for n, mod in enumerate(modules):
        page = mod.slug + ".html"
        r = Renderer(anchors, page)
        body = ['<p class="crumb"><a href="index.html">Modules</a></p>',
                f"<h1>{html.escape(mod.name, quote=False)}</h1>",
                f'<p class="tagline">{r.inline(mod.tagline)}</p>']
        note = release_note(mod, r)
        if note:
            body.append(note)
        if mod.picture:
            body.append(figure(mod.picture, f"The {mod.name} panel"))
        if len([p for p in mod.parts if p[0]]) > 1:
            body.append('<nav class="contents" aria-label="On this page"><ul>')
            body += [f'<li><a href="#{plain(h)}">{r.inline(h)}</a></li>'
                     for h, _ in mod.parts if h]
            body.append("</ul></nav>")
        for heading, lines in mod.parts:
            if heading:
                body.append(r.heading(heading, 2))
                if heading in SECTIONS_NOT_RELEASED:
                    body.append(SECTION_NOTE)
                if heading in SECTION_PICTURES and (IMG / SECTION_PICTURES[heading][0]).exists():
                    body.append(figure(*SECTION_PICTURES[heading]))
                body.append(r.blocks(lines, shift=0))
            else:
                # A module's own section: its '###' headings become the page's h2.
                body.append(r.blocks(lines, shift=-1))
        prev_mod = modules[n - 1] if n else None
        next_mod = modules[n + 1] if n + 1 < len(modules) else None
        body.append('<nav class="pager" aria-label="Other modules">')
        body.append(f'<a class="prev" href="{prev_mod.slug}.html"><span>Before</span> '
                    f"{html.escape(prev_mod.name, quote=False)}</a>" if prev_mod else "<span></span>")
        body.append(f'<a class="next" href="{next_mod.slug}.html"><span>Next</span> '
                    f"{html.escape(next_mod.name, quote=False)}</a>" if next_mod else "<span></span>")
        body.append("</nav>")
        write_page(MODULES / page,
                   f"{mod.name}: {mod.tagline} · Raskeld Modular",
                   first_sentence(mod.parts[0][1], r),
                   "\n".join(body), copyright_line)

    # ---- the index -------------------------------------------------------
    r = Renderer(anchors, "index.html")
    body = ["<h1>Modules</h1>",
            '<p class="tagline">Raskeld Modular for VCV Rack 2</p>']
    if RELEASE:
        names = {mod.name for mod in modules}
        for name in list(RELEASE["released"]) + list(RELEASE["not_in_release"]):
            if name not in names:
                warn(f'tools/release-status.json names "{name}", which is not a module in the README')
        body.append('<aside class="status" aria-label="Release">'
                    f'<p>Version {html.escape(RELEASE["version"])} is in the '
                    f'<a href="{html.escape(RELEASE["library"], quote=True)}">VCV Library</a>. '
                    "These pages are kept up with the source, which is ahead of it. A module marked "
                    "<em>not yet in the library</em> has not been released, and where a released module "
                    "has gained something since, its page says what. All of it can be "
                    '<a href="#build-and-install">built from source</a> now.</p></aside>')
    body.append('<ul class="modules">')
    tags = {"out": "Not yet in the library", "part": "Some of it not yet in the library"}
    for mod in modules:
        state = release_state(mod)
        tag = f' <span class="soon">{tags[state]}</span>' if state else ""
        body.append(f'<li><a href="{mod.slug}.html">'
                    f'<span class="name">{html.escape(mod.name, quote=False)}</span>'
                    f'<span class="what">{r.inline(mod.tagline)}{tag}</span></a></li>')
    body.append("</ul>")
    for name in INDEX_SECTIONS:
        if name in by_title:
            body.append(r.heading(name, 2))
            body.append(r.blocks(by_title[name].lines))
    write_page(MODULES / "index.html", "Modules · Raskeld Modular",
               "The Raskeld Modular modules for VCV Rack 2, and how each one works.",
               "\n".join(body), copyright_line, modules_current=True)

    print(f"{len(modules)} module pages and an index written to {MODULES.relative_to(ROOT)}/")
    if warnings:
        print(f"{len(warnings)} warning(s), above")


if __name__ == "__main__":
    build()
