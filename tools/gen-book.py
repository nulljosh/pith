"""The Pith Book: book/*.md, with docs/usage.md and docs/whitepaper.md as appendices, to site/book/index.html, with
every program in it checked. The appendices are read from docs/ each time, so the book and the docs cannot drift.

Markdown it knows beyond paragraphs, headings and lists: `> **Note**` and `> **Try it yourself**` boxes,
`![caption](art/name.svg)` figures (put in the page so they take its colours, numbered Figure <chapter>-<n>), `|` tables and:

- ```python with an ```output block under it is a program and what it prints.
- ```python bits.py names the file a listing lives in. Every later program in the book can import it.
- ```cpp src/coder.hpp is a piece of pith itself. The check looks for each line of it in that file.
- ```session is a terminal: lines starting `$ ` are commands, the rest is what they print. The check runs them in order in
  one shell, in a folder holding LICENSE and every file named so far.
- <!-- index: sorting; bits > cost of; CRC => checksum --> puts entries in the index at the back. `>` files one under
  another, `=>` is a "see". The marker sits by the text it is about, so it moves when the text does.

`python3 tools/gen-book.py` writes the page. `--pdf` also prints site/book/pith-book.pdf with headless Chrome (gitignored,
made before a deploy), twice: once to learn which page everything landed on, once with those numbers in the contents and
the index. `--check` runs every program and session, compares what they print with the book, and fails if the page is
stale. `make test` runs the check. `--fill` writes what they really print into book/*.md, to be read over before it stays.
"""
import glob, html, json, os, re, shutil, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
os.chdir(ROOT)
CHAPTERS = sorted(glob.glob("book/*.md"))
OUT = "site/book/index.html"
PDF = "site/book/pith-book.pdf"
APPENDICES = [("docs/usage.md", "A", "Using pith"), ("docs/whitepaper.md", "B", "The whitepaper")]
# the picture that opens each chapter, by the start of its file name: CC0 works from museums, cropped by tools/gen-plates.py
PLATES = json.load(open("book/plates.json"))

KW = {"python": r"\b(def|class|return|if|elif|else|for|in|while|import|from|as|and|or|not|is|lambda|assert|with|try|except|raise|pass|break|continue|True|False|None|self)\b",
      "cpp": r"\b(auto|bool|char|class|const|constexpr|else|enum|false|for|if|inline|int|namespace|nullptr|return|size_t|static|struct|template|true|uint8_t|uint16_t|uint32_t|uint64_t|int32_t|void|while)\b"}


def blocks(text):
    """(lang, file name or "", body) for every fenced block, in order."""
    return [(m.group(1), m.group(2).strip(), m.group(3)) for m in re.finditer(r"^```(\w*)([^\n`]*)\n(.*?)^```$", text, re.M | re.S)]


def programs():
    """(chapter, index, kind, file name, body, files named before it, expected output) for every block that can run."""
    found, files = [], {}
    for path in CHAPTERS:
        bs = blocks(open(path).read())
        for i, (lang, name, body) in enumerate(bs):
            want = bs[i + 1][2] if i + 1 < len(bs) and bs[i + 1][0] == "output" else None
            if lang == "python":
                if want is not None or name:
                    # a file with no output under it is there for others to import, so it only has to compile
                    found.append((path, i, "program" if want is not None else "listing", name or "prog.py", body, dict(files), want or ""))
                if name:
                    files[name] = body
            elif lang == "session":
                found.append((path, i, "session", "", body, dict(files), body))
    return found


def run_session(body, d):
    """Run the `$ ` lines of a session in one shell and lay it out again with what they really printed."""
    commands = [l[2:] for l in body.splitlines() if l.startswith("$ ")]
    mark = "<<<next>>>"
    script = "".join(f"{c}\nprintf '%s' '{mark}'\n" for c in commands)
    env = {**os.environ, "PATH": ROOT + os.pathsep + os.environ["PATH"]}
    got = subprocess.run(["sh", "-c", "exec 2>&1\n" + script], capture_output=True, text=True, cwd=d, env=env, stdin=subprocess.DEVNULL)
    return "".join(f"$ {c}\n{out}" for c, out in zip(commands, got.stdout.split(mark)))


def run_one(job):
    """What a block really prints, and what went wrong if it did not run."""
    path, i, kind, name, body, files, want = job
    with tempfile.TemporaryDirectory() as d:  # a folder of its own, so files it writes vanish
        shutil.copy("LICENSE", d)
        for f, text in {**files, **({name: body} if name else {})}.items():
            open(os.path.join(d, f), "w").write(text)
        if kind == "session":
            return run_session(body, d), ""
        ask = [sys.executable, name] if kind == "program" else [sys.executable, "-m", "py_compile", name]
        got = subprocess.run(ask, capture_output=True, text=True, cwd=d, stdin=subprocess.DEVNULL)
        return got.stdout, got.stderr if got.returncode else ""


def check_one(job):
    path, i, kind, name, body, files, want = job
    got, wrong = run_one(job)
    where = f"{path} block {i + 1}"
    if wrong:
        return f"{where}: did not run\n{body}\n{wrong}"
    return None if got == want else f"{where}: printed\n{got}but the book says\n{want}"


def check_source():
    """Every line of a ```cpp src/x.hpp block is in that file. A line of three dots stands for lines left out."""
    fails = []
    for path in CHAPTERS:
        for i, (lang, name, body) in enumerate(blocks(open(path).read())):
            if lang == "cpp" and name:
                there = {l.strip() for l in open(name)}
                fails += [f"{path} block {i + 1}: not in {name}: {l}" for l in body.splitlines() if l.strip() not in there | {"", "..."}]
    return fails


def fill():
    """Write what every program and session really prints into the chapters."""
    jobs = programs()
    with ThreadPoolExecutor(max_workers=os.cpu_count() or 4) as pool:
        results = list(pool.map(run_one, jobs))
    for path in CHAPTERS:
        text = open(path).read()
        spots = list(re.finditer(r"^```(\w*)([^\n`]*)\n(.*?)^```$", text, re.M | re.S))
        for (p, i, kind, *_), (got, wrong) in reversed(list(zip(jobs, results))):
            if p != path:
                continue
            if wrong:
                sys.exit(f"{path} block {i + 1}: {wrong}")
            spot = spots[i] if kind == "session" else spots[i + 1] if i + 1 < len(spots) and spots[i + 1].group(1) == "output" else None
            if spot:
                text = text[:spot.start(3)] + got + text[spot.end(3):]
        open(path, "w").write(text)


def inline(s):
    s = html.escape(s, quote=False)
    s = re.sub(r"`([^`]+)`", lambda m: "<code>" + m.group(1) + "</code>", s)
    s = re.sub(r"\*\*([^*]+)\*\*", r"<b>\1</b>", s)
    s = re.sub(r"(?<![\w*])\*([^*\s][^*]*)\*(?![\w*])", r"<em>\1</em>", s)
    s = re.sub(r"\[([^\]]+)\]\(([^)]+)\)", r'<a href="\2">\1</a>', s)
    return s


def highlight(code, lang):
    """Source to HTML: comments, strings, keywords, the names being defined, and numbers."""
    out, i = [], 0
    comment = r"#[^\n]*" if lang == "python" else r"//[^\n]*"
    tok = re.compile(r"(?P<c>" + comment + r"|\"\"\".*?\"\"\")|(?P<s>\"(?:\\.|[^\"\\\n])*\")|(?P<t>(?<=def )\w+|(?<=class )\w+|(?<=struct )\w+)|(?P<k>" + KW[lang] + r")|(?P<n>\b0x[0-9A-Fa-f]+\b|\b\d+(?:\.\d+)?\b)", re.S)
    for m in tok.finditer(code):
        out.append(html.escape(code[i:m.start()], quote=False))
        out.append(f'<span class="{m.lastgroup}">{html.escape(m.group(0), quote=False)}</span>')
        i = m.end()
    out.append(html.escape(code[i:], quote=False))
    return "".join(out)


def slug(s):
    return re.sub(r"[^a-z0-9]+", "-", s.lower()).strip("-")


def figure(caption, src, fig):
    svg = open(os.path.join("book", src)).read().strip()
    moves = " moves" if re.search(r'class="(step|only|gone|draw)\b', svg) else ""
    return f'<figure class="fig{moves}"><div class="fig-art">{svg}</div><figcaption><b>Figure {fig}:</b> {inline(caption)}</figcaption></figure>'


def table(rows):
    cells = [[c.strip() for c in r.strip().strip("|").split("|")] for r in rows if not re.match(r"^\|[\s:|-]+\|$", r.strip())]
    head, body = cells[0], cells[1:]
    th = "".join(f"<th>{inline(c)}</th>" for c in head)
    tb = "".join("<tr>" + "".join(f"<td>{inline(c)}</td>" for c in r) + "</tr>" for r in body)
    return f'<div class="table"><table><thead><tr>{th}</tr></thead><tbody>{tb}</tbody></table></div>'


def render(text, chapter_id, label=None, plain="shell", figs=None):
    """One chapter to HTML. `label` overrides the opener ("Appendix A"); `plain` is how an unlabelled ``` block is
    shown, so the docs' examples get highlighted like the book's. Returns (title, number label, html)."""
    lines, out, i = text.split("\n"), [], 0
    para, title, number = [], None, label
    figs = figs if figs is not None else [0]

    def flush():
        if para:
            out.append("<p>" + inline(" ".join(para)) + "</p>")
            para.clear()

    while i < len(lines):
        line = lines[i]
        if line.startswith("```"):
            flush()
            lang, _, name = (line[3:].strip() or plain).partition(" ")
            j = i + 1
            while not lines[j].startswith("```"):
                j += 1
            body = "\n".join(lines[i + 1:j])
            if lang in KW:
                file = f' data-file="{html.escape(name)}"' if name else ""
                out.append(f'<pre class="code{' long' if j - i > 26 else ''}"{file}><code>{highlight(body, lang)}</code></pre>')
            elif lang == "session":
                typed = "\n".join(f'<b>{html.escape(l, quote=False)}</b>' if l.startswith("$ ") else html.escape(l, quote=False) for l in body.split("\n"))
                out.append(f'<pre class="shell session"><code>{typed}</code></pre>')
            elif lang == "output":
                out.append(f'<pre class="output" aria-label="Output"><code>{html.escape(body, quote=False)}</code></pre>')
            else:
                out.append(f'<pre class="shell"><code>{html.escape(body, quote=False)}</code></pre>')
            i = j + 1
            continue
        m = re.match(r"^(#{1,3}) (.*)", line)
        f = re.match(r"^!\[([^\]]*)\]\(([^)]+)\)$", line)
        ix = re.match(r"^<!-- index: (.*) -->$", line)
        if m:
            flush()
            level, words = len(m.group(1)), m.group(2)
            if level == 1:
                n = re.match(r"^(\d+)\. (.*)", words)
                if n and not label:
                    number, words = "Chapter " + n.group(1), n.group(2)
                    figs[0] = int(n.group(1))
                title = words
                out.append(f'<h1 id="{chapter_id}">{inline(words)}</h1>')
            else:
                out.append(f'<h{level} id="{chapter_id}-{slug(words)}">{inline(words)}</h{level}>')
        elif f:
            flush()
            figs.append(None)
            out.append(figure(f.group(1), f.group(2), f"{figs[0] or chapter_id[-1].upper()}-{len(figs) - 1}"))
        elif ix:
            flush()
            mark = f'<a class="ix" data-ix="{html.escape(ix.group(1))}"></a>'
            # inside the heading above it, if there is one: between the two it would let a page end on the heading
            if out and re.search(r"</h\d>$", out[-1]):
                out[-1] = out[-1][:-5] + mark + out[-1][-5:]
            else:
                out.append(mark)
        elif line.startswith(">"):
            flush()
            quote = []
            while i < len(lines) and lines[i].startswith(">"):
                quote.append(lines[i][1:].removeprefix(" "))
                i += 1
            head = re.match(r"^\*\*([^*]+)\*\*\s*", quote[0])
            kind = head.group(1) if head else "Note"
            if head:
                quote[0] = quote[0][head.end():]
            _, _, inner = render("\n".join(quote), chapter_id, label="box", plain=plain, figs=figs)
            out.append(f'<aside class="box {slug(kind).split("-")[0]}"><p class="box-h">{inline(kind)}</p>{inner}</aside>')
            continue
        elif line.startswith("|"):
            flush()
            rows = []
            while i < len(lines) and lines[i].startswith("|"):
                rows.append(lines[i])
                i += 1
            out.append(table(rows))
            continue
        elif re.match(r"^(- |\d+\. )", line):
            flush()
            ordered = not line.startswith("- ")
            items = []
            while i < len(lines) and re.match(r"^(- |\d+\. )", lines[i]):
                items.append(re.sub(r"^(- |\d+\. )", "", lines[i]))
                i += 1
            tag = "ol" if ordered else "ul"
            out.append(f"<{tag}>" + "".join("<li>" + inline(x) + "</li>" for x in items) + f"</{tag}>")
            continue
        elif not line.strip():
            flush()
        else:
            para.append(line.strip())
        i += 1
    flush()
    return title, number, "\n".join(out)


def plate(key, eager):
    art = PLATES[key]
    esc = lambda t: html.escape(t, quote=True)
    wait = "" if eager else ' loading="lazy"'
    return f'''<figure class="plate"><img src="plates/{key}.jpg" width="1600" height="800" alt="{esc(art["alt"])}"{wait}><figcaption>{esc(art["line"])}''' \
           f'''<small><a href="{esc(art["page"])}">{esc(art["title"])}</a>, {esc(art["by"])}, {esc(art["date"])}. {esc(art["museum"])}, CC0.</small></figcaption></figure>'''


def section(cid, number, title, body, key, eager=False):
    """A chapter opener in the No Starch way: a picture, a big number, the title; then the text."""
    big = number.split()[-1] if number else ""
    head = f'<header class="opener">{plate(key, eager)}'
    head += f'<p class="chap-no"><span>{number or ""}</span><b>{big}</b></p></header>' if number else "</header>"
    edit = f'<a class="edit" href="https://github.com/nulljosh/pith/edit/main/{cid}">Edit this page</a>'
    return f'<section class="chapter" data-src="{cid}">\n{head}\n{body}\n{edit}\n</section>'


def index(parts, pages):
    """The index at the back, from the markers in the text. Gives every marker an id and returns (parts, html). On the web
    a locator is the chapter; in the PDF, where `pages` says where each marker landed, it is the page number."""
    entries, see, count = {}, {}, 0

    def take(where):
        def one(m):
            nonlocal count
            count += 1
            for term in html.unescape(m.group(1)).split(";"):
                name, arrow, target = (t.strip() for t in term.partition("=>"))
                if arrow:
                    see[name] = target
                    continue
                main, _, sub = (t.strip() for t in name.partition(" > "))
                entries.setdefault(main, {}).setdefault(sub, []).append((f"ix-{count}", where))
            return f'<a class="ix" id="ix-{count}"></a>'
        return one

    parts = [re.sub(r'<a class="ix" data-ix="([^"]*)"></a>', take(where), part) for where, part in parts]
    for name, target in see.items():
        if target not in entries or name in entries:
            sys.exit(f"index: {name} points at {target}, which is not an entry of its own")

    def locators(places):
        out, seen = [], set()
        for anchor, where in places:
            at = str(pages.get(anchor, "?")) if pages else where
            if at not in seen:
                seen.add(at)
                out.append(f'<a href="#{anchor}"' + ("" if pages else f' aria-label="{"appendix" if where.isalpha() else "chapter"} {where}"') + f">{at}</a>")
        return ", ".join(out)

    key = lambda t: (re.sub(r"[^a-z0-9 ]", "", t.lower()).strip() or "", t.lower())
    groups = {}
    for name in sorted([*entries, *see], key=key):
        first = key(name)[0][:1]
        groups.setdefault(first.upper() if first.isalpha() else "Symbols", []).append(name)
    out = []
    for letter, names in groups.items():
        rows = []
        for name in names:
            if name in see:
                rows.append(f"<li>{inline(name)}, <em>see</em> {inline(see[name])}</li>")
                continue
            subs = entries[name]
            own = " " + locators(subs[""]) if "" in subs else ""
            nested = "".join(f"<li>{inline(s)} {locators(subs[s])}</li>" for s in sorted(subs, key=key) if s)
            rows.append(f"<li>{inline(name)}{own}" + (f"<ul>{nested}</ul>" if nested else "") + "</li>")
        out.append(f'<div class="ix-group"><h2>{letter}</h2><ul>{"".join(rows)}</ul></div>')
    return parts, '<section class="chapter index">\n<h1 id="index">Index</h1>\n<p class="ix-how">' + \
        ("Numbers are pages." if pages else "Numbers are chapters, and each one takes you to the spot.") + \
        f'</p>\n<div class="ix-list">\n{"".join(out)}\n</div>\n</section>'


def page(pages=None):
    """The whole page. `pages` maps an anchor to its page in the PDF; without it this is the web page."""
    parts, toc = [], []

    def entry(cid, mark, title):
        at = f'<span>{pages.get(cid, "")}</span>' if pages else ""
        toc.append(f'<li><a href="#{cid}"><small>{mark}</small>{title}{at}</a></li>')

    for path in CHAPTERS:
        cid = slug(os.path.basename(path)[:-3])
        title, number, body = render(open(path).read(), cid)
        mark = (number or "").removeprefix("Chapter ")
        entry(cid, mark, inline(title))
        parts.append((mark or "P", section(path, number, title, body, os.path.basename(path)[:2].replace("00", "preface"), bool(pages))))
    for path, letter, name in APPENDICES:
        cid = "appendix-" + letter.lower()
        text = re.sub(r"^# .*", "# " + name, open(path).read(), count=1)
        text = text.replace("](whitepaper.md)", "](#appendix-b)").replace("](../", "](https://github.com/nulljosh/pith/blob/main/")
        title, number, body = render(text, cid, label="Appendix " + letter)
        entry(cid, letter, inline(title))
        parts.append((letter, section(path, number, title, body, letter.lower(), bool(pages))))
    entry("index", "", "Index")
    chapters, back = index(parts, pages)
    version = re.search(r"ShortVersionString</key>\s*<string>([\d.]+)", open("mac/Info.plist").read()).group(1)
    version = re.sub(r"(\.0)+$", "", version)
    tpl = open("book/page.html").read()
    return tpl.replace("{{toc}}", "\n".join(toc)).replace("{{chapters}}", "\n".join([*chapters, back])).replace("{{version}}", version)


# where every linked anchor landed, read out of a printed PDF; pypdf comes from uv
PAGES = """
import json, sys
from pypdf import PdfReader
r = PdfReader(sys.argv[1])
print(json.dumps({k.lstrip("/"): r.get_destination_page_number(d) + 1 for k, d in r.named_destinations.items()}))
"""


def pdf():
    """Print the page to a PDF the way a reader's browser would, with the print styles in book.css."""
    chrome = os.environ.get("CHROME") or next((c for c in ["/Applications/Google Chrome.app/Contents/MacOS/Google Chrome", "google-chrome", "chromium"]
                                              if os.path.exists(c) or subprocess.run(["which", c], capture_output=True).returncode == 0), None)
    if not chrome:
        sys.exit("no Chrome found for --pdf; set CHROME=/path/to/chrome")
    # served over http, not file://: Chrome refuses CSS masks from file URLs
    import functools, http.server, threading
    class Quiet(http.server.SimpleHTTPRequestHandler):
        def log_message(self, *a):
            pass
    srv = http.server.ThreadingHTTPServer(("127.0.0.1", 0), functools.partial(Quiet, directory="site"))
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    draft = "site/book/print.html"
    pages = {}
    try:
        for _ in range(2):  # the first pass finds the pages, the second prints their numbers
            open(draft, "w").write(page(pages or {"": 0}))
            # its own profile each time: a second Chrome on the same one quits, and that left the first pass, all question marks, as the book
            with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as profile:
                ask = [chrome, "--headless", "--disable-gpu", "--no-pdf-header-footer", "--virtual-time-budget=4000", f"--user-data-dir={profile}",
                       "--use-mock-keychain", "--no-first-run", "--disable-background-networking",  # without these a new profile can wait for ever on a Mac
                       f"--print-to-pdf={os.path.join(ROOT, PDF)}", f"http://127.0.0.1:{srv.server_port}/book/print.html"]
                if all(subprocess.run(ask, capture_output=True).returncode for _ in range(3)):  # it quits now and then on a busy machine
                    sys.exit("Chrome would not print the book")
            if not pages:
                got = subprocess.run(["uv", "run", "-q", "--no-project", "--with", "pypdf", "python", "-c", PAGES, PDF], check=True, capture_output=True, text=True)
                pages = json.loads(got.stdout)
    finally:
        srv.shutdown()
        if os.path.exists(draft):
            os.remove(draft)
    print(f"wrote {PDF}, {os.path.getsize(PDF) // 1024} KB, {len(pages)} places numbered")


if __name__ == "__main__":
    if "--check" in sys.argv:
        progs = programs()
        with ThreadPoolExecutor(max_workers=os.cpu_count() or 4) as pool:
            fails = [f for f in pool.map(check_one, progs) if f] + check_source()
        for f in fails:
            print("FAIL", f)
        stale = not os.path.exists(OUT) or open(OUT).read() != page()
        if stale:
            print(f"FAIL {OUT} is stale, run python3 tools/gen-book.py")
        print(f"{len(progs)} programs in the book, {len(fails)} wrong")
        sys.exit(1 if fails or stale else 0)
    if "--fill" in sys.argv:
        fill()
    open(OUT, "w").write(page())
    print(f"wrote {OUT}, {len(CHAPTERS)} chapters, {len(APPENDICES)} appendices, {len(programs())} programs")
    if "--pdf" in sys.argv:
        pdf()
