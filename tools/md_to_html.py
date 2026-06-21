#!/usr/bin/env python3
"""把 CAN 面試問答清單.md 轉成自帶樣式、可離線開啟的 HTML。

針對本文件用到的 Markdown 子集做轉換：標題、表格、區塊引言、程式碼區塊、
有序/無序清單、**粗體**、`行內碼`，並把標題尾端的 ★ 轉成難度徽章。

用法：
    python tools/md_to_html.py CAN_面試問答清單.md CAN_面試問答清單.html
"""
import sys
import re
import html


def inline(text: str) -> str:
    """處理行內格式：先逸出 HTML，再套用 `code` 與 **bold**。"""
    text = html.escape(text)
    # 行內碼（先處理，避免內部被當成粗體）
    text = re.sub(r'`([^`]+?)`', r'<code>\1</code>', text)
    # 粗體
    text = re.sub(r'\*\*(.+?)\*\*', r'<strong>\1</strong>', text)
    return text


def stars_badge(n: int) -> str:
    return f'<span class="stars s{min(n, 3)}">{"★" * n}</span>'


def heading_with_stars(text: str, level: int) -> str:
    """標題：把尾端的 ★ 抽出來做成徽章。"""
    m = re.search(r'\s*(★+)\s*$', text)
    badge = ''
    if m:
        badge = ' ' + stars_badge(len(m.group(1)))
        text = text[:m.start()]
    return f'<h{level}>{inline(text)}{badge}</h{level}>'


def is_table_sep(line: str) -> bool:
    cells = [c.strip() for c in line.strip().strip('|').split('|')]
    return len(cells) > 0 and all(re.fullmatch(r':?-{2,}:?', c) for c in cells)


def render_table(rows):
    """rows：list of raw '| a | b |' 行；第二行為分隔列。"""
    def cells(line):
        return [c.strip() for c in line.strip().strip('|').split('|')]
    head = cells(rows[0])
    body = [cells(r) for r in rows[2:]]
    out = ['<table>', '<thead><tr>']
    out += [f'<th>{inline(c)}</th>' for c in head]
    out.append('</tr></thead><tbody>')
    for r in body:
        out.append('<tr>' + ''.join(f'<td>{inline(c)}</td>' for c in r) + '</tr>')
    out.append('</tbody></table>')
    return '\n'.join(out)


def convert(md: str) -> str:
    lines = md.split('\n')
    out = []
    i = 0
    n = len(lines)
    list_stack = []  # 'ul' / 'ol'

    def close_lists():
        while list_stack:
            out.append(f'</{list_stack.pop()}>')

    while i < n:
        line = lines[i]
        stripped = line.strip()

        # 程式碼區塊
        if stripped.startswith('```'):
            close_lists()
            i += 1
            buf = []
            while i < n and not lines[i].strip().startswith('```'):
                buf.append(html.escape(lines[i]))
                i += 1
            i += 1  # 跳過結尾 ```
            out.append('<pre><code>' + '\n'.join(buf) + '</code></pre>')
            continue

        # 表格
        if stripped.startswith('|') and i + 1 < n and is_table_sep(lines[i + 1]):
            close_lists()
            tbl = [lines[i], lines[i + 1]]
            i += 2
            while i < n and lines[i].strip().startswith('|'):
                tbl.append(lines[i])
                i += 1
            out.append(render_table(tbl))
            continue

        # 標題
        if stripped.startswith('### '):
            close_lists()
            out.append(heading_with_stars(stripped[4:], 3))
            i += 1
            continue
        if stripped.startswith('## '):
            close_lists()
            out.append(heading_with_stars(stripped[3:], 2))
            i += 1
            continue
        if stripped.startswith('# '):
            close_lists()
            out.append(f'<h1>{inline(stripped[2:])}</h1>')
            i += 1
            continue

        # 分隔線
        if stripped == '---':
            close_lists()
            out.append('<hr>')
            i += 1
            continue

        # 區塊引言（連續多行合併）
        if stripped.startswith('>'):
            close_lists()
            buf = []
            while i < n and lines[i].strip().startswith('>'):
                buf.append(inline(lines[i].strip()[1:].strip()))
                i += 1
            out.append('<blockquote>' + '<br>'.join(buf) + '</blockquote>')
            continue

        # 有序清單
        mo = re.match(r'(\d+)\.\s+(.*)', stripped)
        if mo:
            if not list_stack or list_stack[-1] != 'ol':
                close_lists()
                list_stack.append('ol')
                out.append('<ol>')
            out.append(f'<li>{inline(mo.group(2))}</li>')
            i += 1
            continue

        # 無序清單
        if stripped.startswith('- '):
            if not list_stack or list_stack[-1] != 'ul':
                close_lists()
                list_stack.append('ul')
                out.append('<ul>')
            out.append(f'<li>{inline(stripped[2:])}</li>')
            i += 1
            continue

        # 空行
        if stripped == '':
            close_lists()
            i += 1
            continue

        # 一般段落
        close_lists()
        out.append(f'<p>{inline(stripped)}</p>')
        i += 1

    close_lists()
    return '\n'.join(out)


CSS = """
:root { color-scheme: light dark; }
* { box-sizing: border-box; }
body {
  max-width: 860px; margin: 0 auto; padding: 32px 20px 80px;
  font-family: -apple-system, "Segoe UI", "Microsoft JhengHei", system-ui, sans-serif;
  line-height: 1.75; color: #1f2328; background: #ffffff;
  font-size: 16px;
}
h1 { font-size: 28px; border-bottom: 2px solid #185FA5; padding-bottom: 12px; }
h2 { font-size: 21px; margin-top: 36px; color: #0C447C;
     border-left: 4px solid #185FA5; padding-left: 12px; }
h3 { font-size: 17px; margin-top: 26px; background: #F1F5FB;
     padding: 8px 12px; border-radius: 6px; }
p { margin: 10px 0; }
ul, ol { margin: 8px 0 8px 4px; padding-left: 24px; }
li { margin: 4px 0; }
code { background: #eef1f6; padding: 1px 6px; border-radius: 4px;
       font-family: "Cascadia Code", Consolas, monospace; font-size: 0.9em; }
pre { background: #0C2233; color: #e6edf3; padding: 16px; border-radius: 8px;
      overflow-x: auto; line-height: 1.5; }
pre code { background: none; color: inherit; padding: 0; }
blockquote { margin: 12px 0; padding: 10px 16px; background: #FAF6EC;
             border-left: 4px solid #EF9F27; border-radius: 0 6px 6px 0; color: #5a4a2a; }
table { border-collapse: collapse; width: 100%; margin: 14px 0; font-size: 14.5px; }
th, td { border: 1px solid #d6dbe2; padding: 8px 10px; text-align: left; vertical-align: top; }
th { background: #E6F1FB; color: #0C447C; }
tr:nth-child(even) td { background: #fafbfd; }
hr { border: none; border-top: 1px solid #e2e6ea; margin: 28px 0; }
.stars { font-size: 13px; vertical-align: middle; margin-left: 6px;
         padding: 1px 7px; border-radius: 10px; font-weight: 600; }
.stars.s1 { background: #E6F1FB; color: #185FA5; }
.stars.s2 { background: #FAEEDA; color: #BA7517; }
.stars.s3 { background: #FBE4E4; color: #C0392B; }
@media (prefers-color-scheme: dark) {
  body { background: #0d1117; color: #c9d1d9; }
  h3 { background: #161b22; }
  th { background: #15314f; color: #cfe2f7; }
  td, th { border-color: #30363d; }
  tr:nth-child(even) td { background: #11161d; }
  code { background: #21262d; }
  blockquote { background: #1c1a12; color: #d8c89a; }
  hr { border-top-color: #30363d; }
}
"""


def main():
    src = sys.argv[1] if len(sys.argv) > 1 else 'CAN_面試問答清單.md'
    dst = sys.argv[2] if len(sys.argv) > 2 else 'CAN_面試問答清單.html'
    with open(src, encoding='utf-8') as f:
        md = f.read()
    body = convert(md)
    page = (
        '<!DOCTYPE html>\n<html lang="zh-Hant">\n<head>\n'
        '<meta charset="utf-8">\n'
        '<meta name="viewport" content="width=device-width, initial-scale=1">\n'
        '<title>CAN 面試問答清單</title>\n'
        f'<style>{CSS}</style>\n</head>\n<body>\n{body}\n</body>\n</html>\n'
    )
    with open(dst, 'w', encoding='utf-8') as f:
        f.write(page)
    print(f'OK: {src} -> {dst}  ({len(page)} bytes)')


if __name__ == '__main__':
    main()
