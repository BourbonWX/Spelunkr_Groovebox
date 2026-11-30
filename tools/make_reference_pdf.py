#!/usr/bin/env python3
# The groovebox's reference (HELP ▸ REFERENCE): docs/reference/cards.json (each topic's text on a computer and, where it
# differs, on a phone; the long tour cards as they were on Nov 30 2026) -> docs/reference/spelunkr-reference.pdf, copied
# into the site by make_emu_site.sh. Run it again after editing cards.json:  python3 tools/make_reference_pdf.py
# (needs reportlab and the DejaVu fonts)
import json, re, html, os, datetime
from reportlab.lib.pagesizes import letter
from reportlab.platypus import SimpleDocTemplate, Paragraph, Spacer, KeepTogether, Table, TableStyle
from reportlab.lib.styles import ParagraphStyle
from reportlab.lib import colors
from reportlab.lib.units import inch
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.lib.fonts import addMapping
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(HERE)
SRC = os.path.join(ROOT, "docs/reference/cards.json"); OUT = os.path.join(ROOT, "docs/reference/spelunkr-reference.pdf")
D = "/usr/share/fonts/truetype/dejavu/"
for n, f in [("DV", "DejaVuSans.ttf"), ("DV-B", "DejaVuSans-Bold.ttf"), ("DV-I", "DejaVuSans-Oblique.ttf"), ("DV-BI", "DejaVuSans-BoldOblique.ttf")]:
    pdfmetrics.registerFont(TTFont(n, D + f))
addMapping("DV", 0, 0, "DV"); addMapping("DV", 1, 0, "DV-B"); addMapping("DV", 0, 1, "DV-I"); addMapping("DV", 1, 1, "DV-BI")
INDIGO = colors.HexColor("#1C0A57"); ORANGE = colors.HexColor("#B5480F")
d = json.load(open(SRC))
SKIP = {"HOVER TIPS"}                                    # (the tour's own closing card)
def title(t): return re.sub(r"^\d+\s*·\s*", "", t).strip()
def conv(h):
    for e in ("🎲 ", "📼 ", "🎲", "📼"): h = h.replace(e, "")
    h = re.sub(r"\s*\(card \d+\)", "", h); h = re.sub(r":\s*card \d+\)", ")", h); h = re.sub(r"card \d+", "below", h)
    h = re.sub(r"This tour walks you through a whole song, from a blank page to a WAV you can use\.\s*", "", h)
    h = re.sub(r"Each step lights up what to use: try it, then press <kbd>NEXT</kbd>\.\s*", "", h)
    h = re.sub(r"<kbd>(.*?)</kbd>", r'<font face="DV-B" color="#B5480F">\1</font>', h, flags=re.S)
    h = re.sub(r"<br\s*/?>", "<br/>", h)
    h = re.sub(r"<(?!/?(b|i|font|br)\b)[^>]+>", "", h)
    return h.strip()
st = dict(
    h=ParagraphStyle("h", fontName="DV-B", fontSize=22, leading=28, textColor=INDIGO, spaceAfter=4),
    sub=ParagraphStyle("sub", fontName="DV", fontSize=10, leading=14, textColor=colors.grey, spaceAfter=10),
    lead=ParagraphStyle("lead", fontName="DV", fontSize=10.5, leading=15, spaceAfter=4),
    toc=ParagraphStyle("toc", fontName="DV", fontSize=10.5, leading=16, leftIndent=12),
    t=ParagraphStyle("t", fontName="DV-B", fontSize=14, leading=18, textColor=INDIGO, spaceBefore=6, spaceAfter=4),
    body=ParagraphStyle("b", fontName="DV", fontSize=10.5, leading=15.5),
    ph=ParagraphStyle("p", fontName="DV", fontSize=9.5, leading=14, textColor=colors.HexColor("#333333")),
    lab=ParagraphStyle("l", fontName="DV-B", fontSize=8.5, leading=11, textColor=ORANGE),
)
cards = [(title(c["t"]), c, p) for c, p in zip(d["desktop"], d["phone"]) if title(c["t"]) not in SKIP]
for i, (t, c, p) in enumerate(cards):
    if t == "WELCOME": cards[i] = ("THE PAGE AT A GLANCE", c, p)
story = [Paragraph("Spelunkr Groovebox reference", st["h"]),
         Paragraph(f"Everything the groovebox does, explained · {datetime.date.today():%B %-d, %Y} · search it with Ctrl+F (⌘F on a Mac)", st["sub"]),
         Paragraph("Words in <font face='DV-B' color='#B5480F'>orange</font> are buttons or keys. Where a phone works differently, "
                   "the phone's way is in the shaded box under each part.", st["lead"]), Spacer(1, 8)]
story += [Paragraph(f'<a href="#s{k}" color="#1C0A57">{html.escape(t.title() if t.isupper() else t)}</a>', st["toc"]) for k, (t, _, _) in enumerate(cards)]
story.append(Spacer(1, 14))
for k, (t, c, p) in enumerate(cards):
    parts = [Paragraph(f'<a name="s{k}"/>{html.escape(t)}', st["t"]), Paragraph(conv(c["html"]), st["body"])]
    if conv(p["html"]) != conv(c["html"]):
        box = Table([[Paragraph("ON A PHONE", st["lab"])], [Paragraph(conv(p["html"]), st["ph"])]], colWidths=[6.5 * inch])
        box.setStyle(TableStyle([("BACKGROUND", (0, 0), (-1, -1), colors.HexColor("#F1EEF9")), ("LEFTPADDING", (0, 0), (-1, -1), 8),
                                 ("RIGHTPADDING", (0, 0), (-1, -1), 8), ("TOPPADDING", (0, 0), (0, 0), 6), ("BOTTOMPADDING", (0, -1), (-1, -1), 7)]))
        parts += [Spacer(1, 6), box]
    parts.append(Spacer(1, 14))
    story.append(KeepTogether(parts))
def foot(cv, doc):
    cv.saveState(); cv.setFont("DV", 8); cv.setFillColor(colors.grey)
    cv.drawString(inch, 0.55 * inch, "Spelunkr Groovebox reference"); cv.drawRightString(7.5 * inch, 0.55 * inch, f"{doc.page}"); cv.restoreState()
SimpleDocTemplate(OUT, pagesize=letter, leftMargin=inch, rightMargin=inch, topMargin=0.8 * inch, bottomMargin=0.8 * inch,
                  title="Spelunkr Groovebox reference", author="Spelunkr").build(story, onFirstPage=foot, onLaterPages=foot)
print(OUT, len(cards), "parts")
