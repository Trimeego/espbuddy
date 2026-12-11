"""Combines each page with its parts into build/, and all of them and the guide into src/pages.gen.h. Runs before every build."""
import base64
import gzip
import hashlib
import html
import json
import pathlib
import re

try:
    Import("env")  # PlatformIO runs this file without __file__
    ROOT = pathlib.Path(env["PROJECT_DIR"])
except NameError:
    ROOT = pathlib.Path(__file__).resolve().parent.parent

WEB = ROOT / "web"
font = base64.b64encode((WEB / "fonts/lab.woff2").read_bytes()).decode()
css = (f'@font-face{{font-family:"Chakra Petch";font-weight:600 700;src:url(data:font/woff2;base64,{font})}}\n'
       + (WEB / "lab.css").read_text())
face = re.sub(r"^export \{.*\};$", "", (WEB / "face.js").read_text(), flags=re.M)
lab = re.sub(r"^import .*;$", "", (WEB / "lab.js").read_text(), flags=re.M)
parts = {
    '<link rel="stylesheet" href="lab.css">': f"<style>\n{css}</style>",
    '<script type="module" src="lab.js"></script>': f'<script type="module">\n{face}\n{{\n{lab}}}\n</script>',
    '<script src="device.js"></script>': f"<script>\n{(WEB / 'device.js').read_text()}</script>",
}
# The app (docs/app/design.md): its CSS with the font, then face.js and app.js in one module.
app_css = (WEB / "app.css").read_text().replace("url(fonts/lab.woff2)", f"url(data:font/woff2;base64,{font})")
app = re.sub(r"^import .*;$", "", (WEB / "app.js").read_text(), flags=re.M)
parts['<link rel="stylesheet" href="app.css">'] = f"<style>\n{app_css}</style>"
parts['<script type="module" src="app.js"></script>'] = f'<script type="module">\n{face}\n{{\n{app}}}\n</script>'
APP_BUDGET = 64 * 1024  # compressed; docs/decisions/0004-companion-app.md (raised from 60 KB for Ideas and Sound, 2026-12-11)
files = []  # path, type, contents, whether to compress


def inline(text):
    """Code, pictures, links and bold."""
    out = []
    for i, piece in enumerate(text.split("`")):
        piece = html.escape(piece, quote=False)
        if i % 2:
            out.append(f"<code>{piece}</code>")
            continue
        piece = re.sub(r"!\[(.*?)\]\((.*?)\)", r'<img src="\2" alt="\1" loading="lazy">', piece)
        piece = re.sub(r"\[(.*?)\]\((.*?)\)", lambda m: '<a href="' + re.sub(r"^(\w+)[.]md", r"/\1", m[2]) + f'">{m[1]}</a>', piece)
        out.append(re.sub(r"\*\*(.*?)\*\*", r"<b>\1</b>", piece))
    return re.sub(r"\*\*(.*?)\*\*", r"<b>\1</b>", "".join(out))


def to_html(text):
    """The Markdown that the files in docs/ use."""
    out = []
    for i, part in enumerate(re.split(r"^```\w*\n(.*?)^```\n", text, flags=re.M | re.S)):
        if i % 2:
            out.append(f"<pre>{html.escape(part, quote=False)}</pre>")
            continue
        for block in re.split(r"\n\n+", part.strip()):
            lines = block.split("\n")
            if m := re.match(r"(#+) (.*)", block):
                anchor = re.sub(r"[^\w -]", "", m[2].lower()).replace(" ", "-")
                out.append(f'<h{len(m[1])} id="{anchor}">{inline(m[2])}</h{len(m[1])}>')
            elif block.startswith("|"):
                rows = [[inline(c.strip()) for c in line.strip("|").split("|")] for line in lines if not re.match(r"[|-]+$", line)]
                body = "".join("<tr>" + "".join(f"<td>{c}</td>" for c in r) + "</tr>" for r in rows[1:])
                out.append("<div class=scroll><table><tr>" + "".join(f"<th>{c}</th>" for c in rows[0]) + f"</tr>{body}</table></div>")
            elif block.startswith("- "):
                out.append("<ul>" + "".join(f"<li>{inline(line[2:])}</li>" for line in lines) + "</ul>")
            elif block:
                out.append(f"<p>{inline(' '.join(lines))}</p>")
    return "\n".join(out)


(ROOT / "build").mkdir(exist_ok=True)
for name, path in (("app", "/"), ("lab", "/lab"), ("setup", "/setup")):
    page = (WEB / f"{name}.html").read_text()
    if name == "setup":  # small, for a phone's sign-in window: the app's look without its font
        plain = re.sub(r"@font-face\{[^}]*\}", "", (WEB / "app.css").read_text())
        page = page.replace('<link rel="stylesheet" href="app.css">', f"<style>\n{plain}</style>")
    for tag, text in parts.items():
        page = page.replace(tag, text)
    assert 'src="' not in page and 'rel="stylesheet"' not in page, f"{name}.html has a part that is not built in"
    (ROOT / f"build/{name}.html").write_text(page)
    files.append((path, "text/html; charset=utf-8", page.encode(), True))
    if name == "setup":
        assert len(gzip.compress(page.encode(), 9)) <= 15 * 1024, "the setup page is over 15 KB compressed"
    if name == "app":
        packed = len(gzip.compress(page.encode(), 9))
        print(f"app: {len(page.encode()) // 1024} KB, {packed // 1024} KB compressed")
        assert packed <= APP_BUDGET, f"the app is {packed} bytes compressed, over its budget of {APP_BUDGET}"
# The app's Ideas page fetches its words when opened, so they don't count against the app's budget.
ideas = json.dumps(json.loads((WEB / "ideas.json").read_text()), ensure_ascii=False, separators=(",", ":"))
(ROOT / "build/ideas.json").write_text(ideas)
files.append(("/ideas.json", "application/json", ideas.encode(), True))
# The same for the scenes buddies act out together (plans/conversations-plan.md).
scenes = json.dumps(json.loads((WEB / "conversations.json").read_text()), ensure_ascii=False, separators=(",", ":"))
(ROOT / "build/conversations.json").write_text(scenes)
files.append(("/conversations.json", "application/json", scenes.encode(), True))
files.append(("/talk.js", "text/javascript", (WEB / "talk.js").read_bytes(), True))  # the app imports it when needed
for name in ("guide", "api"):
    text = (ROOT / f"docs/{name}.md").read_text()
    title = re.match(r"# (.*)", text)[1]
    page = (WEB / "doc.html").read_text().replace('<link rel="stylesheet" href="lab.css">', f"<style>\n{css}</style>")
    page = page.replace("{title}", title).replace("{name}", name).replace("{body}", to_html(text))
    files.append((f"/{name}", "text/html; charset=utf-8", page.encode(), True))
    files.append((f"/{name}.md", "text/markdown; charset=utf-8", text.encode(), False))  # plain, for curl
for picture in sorted((ROOT / "docs/guide").iterdir()):
    files.append((f"/guide/{picture.name}", "image/webp", picture.read_bytes(), False))

header = ("// Generated by tools/build_web.py.\n#pragma once\n#include <cstddef>\n#include <cstdint>\n\n"
          "struct Page {\n  const char *path, *type, *tag;\n  const uint8_t *data;\n  size_t size;\n  bool gzipped;\n};\n")
table = ""
for i, (path, kind, data, pack) in enumerate(files):
    data = gzip.compress(data, 9, mtime=0) if pack else data
    rows = [",".join(map(str, data[k : k + 32])) for k in range(0, len(data), 32)]
    header += f"\ninline constexpr uint8_t kPage{i}[] = {{\n" + ",\n".join(rows) + "};\n"
    table += f'    {{"{path}", "{kind}", "\\"{hashlib.sha256(data).hexdigest()[:16]}\\"", kPage{i}, sizeof kPage{i}, {str(pack).lower()}}},\n'
header += f"\ninline constexpr Page kPages[] = {{\n{table}}};\n"
out = ROOT / "src/pages.gen.h"
if not out.exists() or out.read_text() != header:
    out.write_text(header)
