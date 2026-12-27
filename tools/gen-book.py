"""The Pith Book: a short picture book about how files get smaller, site/book/index.html, linked from the landing page.

The words live in book/book.md: each "## " heading is one page and its "art:" line names a picture in book/plates.json
(CC0 works from museums, cut by tools/gen-plates.py into site/book/plates). A line that is only `code` is set as a
command. Every page stays plain enough for anyone: the check holds each one to MAX_WORDS.

    python3 tools/gen-book.py            # writes site/book/index.html
    python3 tools/gen-book.py --check    # the pages, the pictures, the word limit, and that the page is not stale
"""
import html, json, os, re, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
os.chdir(ROOT)
SOURCE, PAGE, OUT = "book/book.md", "book/page.html", "site/book/index.html"
MAX_WORDS = 80
PLATES = json.load(open("book/plates.json"))
esc = html.escape


def pages():
    """(heading, picture, paragraphs) for each page."""
    found = []
    for part in re.split(r"^## ", open(SOURCE).read(), flags=re.M)[1:]:
        head, _, body = part.partition("\n")
        art = re.match(r"art: (\S+)\n", body)
        if not art:
            sys.exit(f"{head}: no art: line")
        found.append((head.strip(), art.group(1), [p.strip() for p in body[art.end():].split("\n\n") if p.strip()]))
    return found


def words(head, paras):
    return len((head + " " + " ".join(paras)).split())


def para(p):
    if re.fullmatch(r"`[^`]+`", p):
        return f"<pre><code>{esc(p[1:-1])}</code></pre>"
    return "<p>" + re.sub(r"`([^`]+)`", r"<code>\1</code>", esc(p)) + "</p>"


def build():
    out = []
    for n, (head, art, paras) in enumerate(pages(), 1):
        a = PLATES[art]
        wait = "" if n == 1 else ' loading="lazy"'
        out.append(f'''<section class="page" id="p-{art}">
  <figure><img src="plates/{art}.jpg" width="1600" height="800" alt="{esc(a["alt"])}"{wait}><figcaption><a href="{esc(a["page"])}">{esc(a["title"])}</a>, {esc(a["by"])}, {esc(a["date"])}. {esc(a["museum"])}.</figcaption></figure>
  <div class="words"><p class="no">{n}</p><h2>{esc(head)}</h2>
    {"".join(para(p) for p in paras)}
  </div>
</section>''')
    release = re.search(r'kRelease\[\] = "(\d+\.\d+)', open("src/main.cpp").read()).group(1)
    return open(PAGE).read().replace("{{pages}}", "\n".join(out)).replace("{{count}}", str(len(out))).replace("{{version}}", release)


def check():
    bad, used = [], set()
    for head, art, paras in pages():
        if words(head, paras) > MAX_WORDS:
            bad.append(f"{head} has {words(head, paras)} words, over {MAX_WORDS}")
        if art not in PLATES or not os.path.exists(f"site/book/plates/{art}.jpg"):
            bad.append(f"{head}: no picture called {art}")
        if art in used:
            bad.append(f"{head}: picture {art} is used twice")
        used.add(art)
    if not os.path.exists(OUT) or open(OUT).read() != build():
        bad.append(f"{OUT} is stale: run python3 tools/gen-book.py")
    for b in bad:
        print("FAIL", b)
    print(f"{'FAIL' if bad else 'PASS'} book: {len(pages())} pages, {len(bad)} wrong")
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    if "--check" in sys.argv:
        check()
    open(OUT, "w").write(build())
    print(f"{OUT}: {len(pages())} pages, the longest {max(words(h, p) for h, _, p in pages())} words")
