#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# /studio (web/emu/studio.html) wears the same THEMEs and SKINs as the groovebox page: this takes index.html's CSS rules
# that belong to them (a selector naming data-theme or data-skin, inside @media too, and the @keyframes they use) and
# puts them into studio.html where it says /*@SHARED-LOOKS@*/.
#   tools/studio_css.py web/emu/index.html web/emu/studio.html OUT.html
import re, sys

def blocks(css):
    """top-level items: (prelude, body or None)"""
    out, i, n = [], 0, len(css)
    while i < n:
        while i < n and css[i] in " \t\r\n":
            i += 1
        if i >= n:
            break
        j = i
        while j < n and css[j] not in "{;":
            if css[j] in "\"'":
                q = css[j]; j += 1
                while j < n and css[j] != q:
                    j += 1
            j += 1
        if j >= n:
            break
        pre = css[i:j].strip()
        if css[j] == ";":
            out.append((pre, None)); i = j + 1; continue
        d, k = 1, j + 1
        while k < n and d:
            c = css[k]
            if c in "\"'":
                q = c; k += 1
                while k < n and css[k] != q:
                    k += 1
            elif c == "{":
                d += 1
            elif c == "}":
                d -= 1
            k += 1
        out.append((pre, css[j + 1:k - 1]))
        i = k
    return out

def keep(css):
    out = []
    for pre, body in blocks(css):
        if body is None:
            continue
        if pre.startswith("@media") or pre.startswith("@supports"):
            inner = keep(body)
            if inner.strip():
                out.append(pre + " {\n" + inner + "}\n")
        elif pre.startswith("@keyframes"):
            out.append(("KF", pre, body))
        elif "data-skin" in pre or "data-theme" in pre:
            out.append(pre + " { " + body.strip() + " }\n")
    return "".join(x for x in out if isinstance(x, str)) if all(isinstance(x, str) for x in out) else out

def main(src, page, dst):
    html = open(src, encoding="utf-8").read()
    css = "\n".join(re.findall(r"<style[^>]*>(.*?)</style>", html, re.S))
    css = re.sub(r"/\*.*?\*/", "", css, flags=re.S)
    kept, frames = [], []
    for pre, body in blocks(css):
        if body is None:
            continue
        if pre.startswith("@keyframes"):
            frames.append((pre, body))
        elif pre.startswith("@media") or pre.startswith("@supports"):
            inner = []
            for p2, b2 in blocks(body):
                if b2 is not None and ("data-skin" in p2 or "data-theme" in p2):
                    inner.append(p2 + " { " + b2.strip() + " }")
            if inner:
                kept.append(pre + " {\n" + "\n".join(inner) + "\n}")
        elif "data-skin" in pre or "data-theme" in pre:
            kept.append(pre + " { " + body.strip() + " }")
    text = "\n".join(kept)
    for pre, body in frames:
        name = pre.split()[1]
        if re.search(r"\b" + re.escape(name) + r"\b", text):
            text += "\n" + pre + " { " + body.strip() + " }"
    out = open(page, encoding="utf-8").read()
    if "/*@SHARED-LOOKS@*/" not in out:
        sys.exit("studio_css: no /*@SHARED-LOOKS@*/ in " + page)
    out = out.replace("/*@SHARED-LOOKS@*/", "/* the THEMEs and SKINs of index.html (tools/studio_css.py) */\n" + text)
    open(dst, "w", encoding="utf-8").write(out)
    print(f"studio: {len(kept)} theme and skin rules shared")

if __name__ == "__main__":
    main(*sys.argv[1:4])
