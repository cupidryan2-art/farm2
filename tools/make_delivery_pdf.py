#!/usr/bin/env python3
"""Builds the delivery document bundle as one PDF:
README, ARCHITECTURE, RULES, EXTENSION_EXAMPLE, SELF_REVIEW, AI_USAGE and, as an appendix, the index
table of DECISIONS - each on a new page, after a contents page with page numbers. PDF bookmarks come
from the headings (Chrome --generate-pdf-document-outline). Markdown -> HTML (python-markdown) -> PDF (headless Google Chrome).
Mermaid blocks become their PNG versions (docs/images/architecture.png, vehicle_states.png).
Two passes: the first PDF tells (pdftotext) on which page each document starts; the second prints
the contents page with those numbers.
Usage: python3 tools/make_delivery_pdf.py [OUT.pdf]   (default dist/邱睿劼_Farm二测_交付文档.pdf)"""
import pathlib
import re
import subprocess
import sys
import tempfile

import markdown

ROOT = pathlib.Path(__file__).resolve().parent.parent
OUT = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "dist/邱睿劼_Farm二测_交付文档.pdf"
CHROME = "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"
APPENDIX = "docs/DECISIONS.md"  # only its index table goes into the bundle
DOCS = [("README.md", "README：交付索引与构建运行"), ("docs/ARCHITECTURE.md", "ARCHITECTURE：架构说明"),
        ("docs/RULES.md", "RULES：规则说明"), ("docs/EXTENSION_EXAMPLE.md", "EXTENSION_EXAMPLE：扩展示例"),
        ("docs/SELF_REVIEW.md", "SELF_REVIEW：自评说明"), ("docs/AI_USAGE.md", "AI_USAGE：AI 使用说明"),
        (APPENDIX, "附录：DECISIONS 设计决策索引")]
MERMAID_PNG = {"flowchart": "docs/images/architecture.png", "stateDiagram": "docs/images/vehicle_states.png"}

CSS = """
@page { size: A4; margin: 16mm 14mm 16mm 14mm;
        @bottom-center { content: counter(page); font-size: 9pt; color: #8a7a6a; } }
body { font-family: "PingFang SC", "Hiragino Sans GB", "Heiti SC", sans-serif; font-size: 10pt; line-height: 1.55;
       color: #2b2118; }
h1 { font-size: 20pt; border-bottom: 2px solid #d9a066; padding-bottom: 4px; margin-top: 0; }
h2 { font-size: 14pt; margin-top: 18px; border-bottom: 1px solid #eadbc8; }
h3 { font-size: 11.5pt; margin-top: 14px; }
code { font-family: "SF Mono", Menlo, monospace; font-size: 8.6pt; background: #f6efe4; padding: 0 2px; border-radius: 3px; }
pre { background: #f6efe4; padding: 8px 10px; border-radius: 6px; white-space: pre-wrap; word-break: break-all; font-size: 8.4pt; }
pre code { background: none; padding: 0; }
table { border-collapse: collapse; width: 100%; font-size: 8.4pt; line-height: 1.4; margin: 8px 0; page-break-inside: auto; }
th, td { border: 1px solid #d8c8b4; padding: 3px 5px; vertical-align: top; overflow-wrap: break-word; }
/* paths and identifiers never break inside a word: they wrap only at / . _ (see wrap_points) */
td code { word-break: keep-all; overflow-wrap: normal; white-space: normal; }
th { background: #f3e6d3; }
tr { page-break-inside: auto; }  /* a tall row may split: no half-empty pages before it */
td, th { min-width: 4.5em; }
blockquote { margin: 6px 0; padding: 4px 10px; border-left: 4px solid #d9a066; background: #fbf6ee; color: #5a4a3a; }
img { max-width: 100%; }
img.diagram { display: block; margin: 8px auto; max-height: 165mm; max-width: 100%; }
.doc { page-break-before: always; }
.cover h1 { font-size: 26pt; border: none; margin-top: 30mm; }
.cover .meta { color: #6a5a4a; margin-bottom: 14mm; }
.toc { width: 100%; font-size: 11pt; border: none; }
.toc td { border: none; border-bottom: 1px dotted #c8b8a4; padding: 6px 2px; }
.toc td.p { text-align: right; width: 18mm; }
a { color: #8a4a10; text-decoration: none; }
"""


def doc_id(path):
    return "doc-" + pathlib.Path(path).stem.lower()


def appendix_md():
    src = (ROOT / APPENDIX).read_text(encoding="utf-8")
    m = re.search(r"^## 索引\n(.*?)(?=^## )", src, flags=re.M | re.S)
    head = re.search(r"^> .*?(?=\n\n)", src, flags=re.M | re.S).group(0)
    return ("# Farm 二测 · 附录：设计决策索引\n\n" + head + "\n\n每一条的完整内容（来源、问题、备选、决定、理由、提出者、状态）见仓库中的 "
            "docs/DECISIONS.md。\n\n" + m.group(1).strip() + "\n")


def wrap_points(html):
    """inside <code> in tables: allow line breaks only after / . _ - (a long path wraps between its
    parts, never in the middle of a word)"""
    def fix(m):
        inner = re.sub(r"([/._-])(?=\w)", "\\1<wbr>", m.group(1))
        return f"<code>{inner}</code>"
    return re.sub(r"<td>(.*?)</td>", lambda t: "<td>" + re.sub(r"<code>(.*?)</code>", fix, t.group(1), flags=re.S) + "</td>", html, flags=re.S)


def convert(path):
    src = appendix_md() if path == APPENDIX else (ROOT / path).read_text(encoding="utf-8")
    base = (ROOT / path).parent

    def mermaid(m):
        kind = "flowchart" if "flowchart" in m.group(1) else "stateDiagram"
        png = (ROOT / MERMAID_PNG[kind]).resolve()
        cap = "架构图（与文中 Mermaid 图相同，见 docs/images/architecture.png）" if kind == "flowchart" \
            else "车辆状态图（与文中 Mermaid 图相同，见 docs/images/vehicle_states.png）"
        return f'\n<img class="diagram" src="file://{png}" alt="{cap}">\n<p style="text-align:center;color:#8a7a6a;font-size:8.5pt">{cap}</p>\n'
    src = re.sub(r"```mermaid\n(.*?)```", mermaid, src, flags=re.S)
    # the CI badge is a remote image of a private repository: say so instead of showing a broken image
    src = re.sub(r"\[!\[CI\]\([^)]*\)\]\([^)]*\)\n*", "", src)
    html = wrap_points(markdown.markdown(src, extensions=["tables", "fenced_code", "sane_lists"]))

    bundled = {str((ROOT / p).resolve()): doc_id(p) for p, _ in DOCS}

    def link(m):  # links between bundled docs jump inside the PDF; other relative links become plain text
        href, text = m.group(1), m.group(2)
        if re.match(r"(https?|mailto):", href) or href.startswith("#"):
            return m.group(0)
        target = str((base / href.split("#")[0]).resolve())
        if target in bundled:
            return f'<a href="#{bundled[target]}">{text}</a>'
        return f"<span>{text}</span>"
    html = re.sub(r'<a href="([^"]+)">(.*?)</a>', link, html, flags=re.S)
    html = re.sub(r'<img alt="([^"]*)" src="(?!file:|https?:)([^"]+)"',
                  lambda m: f'<img alt="{m.group(1)}" src="file://{(base / m.group(2)).resolve()}"', html)
    return f'<section class="doc" id="{doc_id(path)}">{html}</section>'


def build_html(pages):
    commit = subprocess.run(["git", "rev-parse", "--short", "HEAD"], capture_output=True, text=True, cwd=ROOT).stdout.strip()
    rows = "".join(f'<tr><td><a href="#{doc_id(p)}">{i}. {title}</a></td><td class="p">{pages.get(p, "")}</td></tr>'
                   for i, (p, title) in enumerate(DOCS, 1))
    ci = re.search(r"^commit: (\w+)", (ROOT / "docs/ci/ubuntu.txt").read_text(encoding="utf-8"), flags=re.M).group(1)
    # the CI logs are committed after the run they record, so HEAD is one docs-only commit later
    parent = subprocess.run(["git", "rev-parse", "--short", "HEAD~1"], capture_output=True, text=True, cwd=ROOT).stdout.strip()
    if ci == commit:
        ci_note = f"CI 日志（docs/ci/）对应同一提交 {ci}"
    elif ci == parent:
        ci_note = f"CI 日志（docs/ci/）对应提交 {ci}；{commit} 只在它之上更新 CI 日志和引用它的提交号，代码相同"
    else:
        ci_note = f"CI 日志（docs/ci/）对应提交 {ci}"
    cover = f"""<section class="cover"><h1>Farm 二测 · 环形轨道模式<br>交付文档合集</h1>
<div class="meta">邱睿劼　·　C++17 + raylib　·　源码提交 {commit}<br>{ci_note}<br>
演示视频、附加视频和源码压缩包另附；本文件由 tools/make_delivery_pdf.py 从仓库中的 Markdown 生成。</div>
<h2>目录</h2><table class="toc">{rows}</table></section>"""
    body = "".join(convert(p) for p, _ in DOCS)
    return f'<!doctype html><html lang="zh-CN"><head><meta charset="utf-8"><title>Farm 二测 交付文档</title><style>{CSS}</style></head><body>{cover}{body}</body></html>'


def print_pdf(html, out):
    with tempfile.TemporaryDirectory() as tmp:
        page = pathlib.Path(tmp) / "bundle.html"
        page.write_text(html, encoding="utf-8")
        subprocess.run([CHROME, "--headless=new", "--disable-gpu", "--no-pdf-header-footer", "--allow-file-access-from-files",
                        "--generate-pdf-document-outline",
                        f"--print-to-pdf={out}", f"file://{page}"], check=True, capture_output=True)


def start_pages(pdf):
    """page number where each document's first heading appears (first match after the contents page)"""
    text = subprocess.run(["pdftotext", "-layout", str(pdf), "-"], capture_output=True, text=True).stdout
    pages = text.split("\f")
    first = {}
    for p, _ in DOCS:
        h1 = re.search(r"^# (.+)$", appendix_md() if p == APPENDIX else (ROOT / p).read_text(encoding="utf-8"), flags=re.M).group(1).strip()
        key = re.sub(r"\s+", "", h1)[:10]
        for i, pg in enumerate(pages[1:], start=2):
            top = next((ln for ln in pg.splitlines() if ln.strip()), "")  # a document starts a page with its title
            if key in re.sub(r"\s+", "", top) and i not in first.values():
                first[p] = i
                break
    return first


def main():
    OUT.parent.mkdir(parents=True, exist_ok=True)
    print_pdf(build_html({}), OUT)
    pages = start_pages(OUT)
    print_pdf(build_html(pages), OUT)
    n = len(subprocess.run(["pdftotext", str(OUT), "-"], capture_output=True, text=True).stdout.split("\f")) - 1
    print(f"{OUT}: {n} pages; documents start at {pages}")


if __name__ == "__main__":
    main()
