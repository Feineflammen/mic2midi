"""Mic2MIDI · Folienaufkleber für den Gehäusedeckel (Plotter-SVG).

Aufruf (im Ordner props/folie):  python3 deckel_svg.py [Pfad/zu/InterDisplay-Black.otf]
Braucht: pip install fonttools shapely   ·   Schrift: Inter Display Black (SIL OFL), https://rsms.me/inter/
Prüft jede Variante (ein Teil, Mindestbreite 0,8 mm, Löcher und Rand frei) und schreibt die SVGs.

Koordinaten in mm, Hochformat wie auf dem Foto: DIN-Buchse oben, USB unten,
Blick von außen auf den Deckel. u = nach rechts, v = nach unten.
Maße aus props/Gehaeuse_Deckel.stl (flache Oberseite 59 x 31 mm).
"""
import math
from fontTools.ttLib import TTFont
from fontTools.pens.basePen import BasePen
from shapely.geometry import Polygon, Point, box, LineString, MultiPolygon
from shapely.ops import unary_union
from shapely import affinity

W, H = 36.0, 64.0                       # Deckel außen
FACE = (2.49, 2.49, 33.51, 61.51)       # flache Oberseite (Ecken r 0,56 mm, Rundung sitzt an den Kanten)
MIC = (18.0, 33.0, 1.5)                 # u, v, Radius
LED = (12.7, 44.2, 2.6)
BTN = (22.65, 53.2, 2.2)
MIN_LINE = 0.8                          # dünnste Linie, die sich gut entgittern lässt
import sys, os
FONT = sys.argv[1] if len(sys.argv) > 1 and sys.argv[1].endswith(('.otf', '.ttf')) else '/usr/share/fonts/opentype/inter/InterDisplay-Black.otf'
if not os.path.exists(FONT):
    sys.exit('Schrift nicht gefunden: InterDisplay-Black.otf als Argument angeben')

# ---------------------------------------------------------------- Schrift
class FlatPen(BasePen):
    """Zeichnet Glyphen als Polygonzüge (Kurven fein aufgelöst)."""
    def __init__(self, glyphset, steps=12):
        super().__init__(glyphset); self.contours = []; self.cur = []; self.steps = steps
    def _moveTo(self, p): self.cur = [p]
    def _lineTo(self, p): self.cur.append(p)
    def _curveToOne(self, p1, p2, p3):
        p0 = self.cur[-1]
        for i in range(1, self.steps + 1):
            t = i / self.steps; mt = 1 - t
            self.cur.append((mt**3*p0[0] + 3*mt*mt*t*p1[0] + 3*mt*t*t*p2[0] + t**3*p3[0],
                             mt**3*p0[1] + 3*mt*mt*t*p1[1] + 3*mt*t*t*p2[1] + t**3*p3[1]))
    def _qCurveToOne(self, p1, p2):
        p0 = self.cur[-1]
        for i in range(1, self.steps + 1):
            t = i / self.steps; mt = 1 - t
            self.cur.append((mt*mt*p0[0] + 2*mt*t*p1[0] + t*t*p2[0], mt*mt*p0[1] + 2*mt*t*p1[1] + t*t*p2[1]))
    def _closePath(self):
        if len(self.cur) > 2: self.contours.append(self.cur)
        self.cur = []
    _endPath = _closePath

_font = TTFont(FONT)
_gs = _font.getGlyphSet()
_cmap = _font.getBestCmap()
_upm = _font['head'].unitsPerEm
_cap = _font['OS/2'].sCapHeight

def glyph(ch, cap_mm):
    """Ein Zeichen als Polygon (Grundlinie bei v=0, Breite in mm)."""
    name = _cmap[ord(ch)]
    pen = FlatPen(_gs); _gs[name].draw(pen)
    s = cap_mm / _cap
    shape = Polygon()
    for c in pen.contours:                         # gerade/ungerade-Regel per XOR
        p = Polygon([(x * s, -y * s) for x, y in c]).buffer(0)
        shape = shape.symmetric_difference(p)
    return shape, _gs[name].width * s

def text_line(txt, cap_mm, track=0.0):
    """Zeile als Liste (Polygon, Startposition) und Gesamtbreite."""
    parts, x = [], 0.0
    for ch in txt:
        g, adv = glyph(ch, cap_mm)
        parts.append((g, x, adv)); x += adv + track
    return parts, x - track

def text_poly(txt, cap_mm, cx, baseline, track=0.0):
    parts, width = text_line(txt, cap_mm, track)
    x0 = cx - width / 2
    return unary_union([affinity.translate(g, x0 + x, baseline) for g, x, _ in parts])

def text_on_arc(txt, cap_mm, center, r_base, track=0.0):
    """Text oben auf einem Kreisbogen, Buchstaben stehen radial."""
    parts, width = text_line(txt, cap_mm, track)
    total_angle = width / r_base                    # Bogenmaß
    out = []
    for g, x, adv in parts:
        mid = x + adv / 2
        ang = -math.pi / 2 - total_angle / 2 + mid / r_base   # oben = -90°
        g = affinity.translate(g, -adv / 2, 0)                  # um Zeichenmitte drehen
        g = affinity.rotate(g, math.degrees(ang + math.pi / 2), origin=(0, 0))
        out.append(affinity.translate(g, center[0] + r_base * math.cos(ang), center[1] + r_base * math.sin(ang)))
    return unary_union(out)

# ---------------------------------------------------------------- Formen
def ring(c, r_in, r_out):
    return Point(c[0], c[1]).buffer(r_out, 128).difference(Point(c[0], c[1]).buffer(r_in, 128))

def arc(c, r, width, a0, a1, n=96):
    """Bogen (Grad, 0° = rechts, im Uhrzeigersinn weil v nach unten zeigt), runde Enden."""
    pts = [(c[0] + r * math.cos(math.radians(a0 + (a1 - a0) * i / n)),
            c[1] + r * math.sin(math.radians(a0 + (a1 - a0) * i / n))) for i in range(n + 1)]
    return LineString(pts).buffer(width / 2, 32)

def bar(p0, p1, width):
    return LineString([p0, p1]).buffer(width / 2, 16, cap_style='flat')

def rrect(x0, y0, x1, y1, r):
    return box(x0 + r, y0 + r, x1 - r, y1 - r).buffer(r, 32)

def lens(cx, cy, length, height):
    """Spindelförmiger Wellenbauch (wie im Icon)."""
    n = 64
    top = [(cx - length / 2 + length * i / n, cy - height / 2 * math.sin(math.pi * i / n) ** 1.6) for i in range(n + 1)]
    bot = [(x, 2 * cy - y) for x, y in reversed(top)]
    return Polygon(top + bot).buffer(0)

def keepout():
    """Bereiche, in die keine Folie darf: Löcher + Rand."""
    holes = unary_union([Point(MIC[0], MIC[1]).buffer(MIC[2] + 0.4, 64),
                         Point(LED[0], LED[1]).buffer(LED[2] + 0.4, 64),
                         Point(BTN[0], BTN[1]).buffer(BTN[2] + 0.4, 64)])
    inside = rrect(FACE[0] + 0.5, FACE[1] + 0.5, FACE[2] - 0.5, FACE[3] - 0.5, 0.5)
    return holes, inside

def fit_cap(txt, max_w, max_cap, track):
    """Größte Schrifthöhe, bei der die Zeile in max_w passt."""
    _, w = text_line(txt, max_cap, track)
    return min(max_cap, max_cap * (max_w - track * (len(txt) - 1)) / (w - track * (len(txt) - 1)))

def pieces(shape):
    return [g for g in (shape.geoms if isinstance(shape, MultiPolygon) else [shape]) if not g.is_empty]

def bridge_islands(shape, width=0.9, avoid=None):
    """Verbindet alle losen Teile mit dem größten Teil (kürzester Steg)."""
    from shapely.ops import nearest_points
    ps = sorted(pieces(shape), key=lambda g: -g.area)
    main = ps[0]
    for isl in ps[1:]:
        a, b = nearest_points(isl, main)
        dx, dy = b.x - a.x, b.y - a.y; L = math.hypot(dx, dy) or 1
        ext = 0.3                                          # etwas in beide Teile hinein
        p0 = (a.x - dx / L * ext, a.y - dy / L * ext); p1 = (b.x + dx / L * ext, b.y + dy / L * ext)
        main = unary_union([main, isl, bar(p0, p1, width)])
    if avoid is not None: main = main.difference(avoid)
    return main

def clean(shape):
    """Löcher und Rand freihalten."""
    holes, inside = keepout()
    return shape.difference(holes).intersection(inside)

# ---------------------------------------------------------------- Varianten
def variante_welle():
    """1 · Welle wird zu Noten: Rahmen, Schrift auf Balken, Welle -> Mikro -> Notenblöcke."""
    L = 0.9
    fx0, fy0, fx1, fy1 = 3.4, 3.4, 32.6, 60.6
    frame = rrect(fx0, fy0, fx1, fy1, 3.0).difference(rrect(fx0 + L, fy0 + L, fx1 - L, fy1 - L, 3.0 - L))
    cap = fit_cap('MIC2MIDI', (fx1 - fx0) - 2 * L - 1.0, 4.8, 0.2)
    base = 12.8
    txt = text_poly('MIC2MIDI', cap, 18.0, base, track=0.2)
    underline = bar((fx0 + 0.3, base + 0.25), (fx1 - 0.3, base + 0.25), 0.9)   # überlappt die Buchstaben
    cy = MIC[1]
    mic_ring = ring(MIC, MIC[2] + 0.5, MIC[2] + 1.5)
    axis = bar((fx0 + 0.3, cy), (fx1 - 0.3, cy), 0.9)                 # Mittellinie hält alles zusammen
    lobes = [lens(6.2, cy, 3.0, 3.0), lens(9.4, cy, 3.4, 6.8), lens(12.9, cy, 3.4, 4.4)]
    blocks = [rrect(21.4, cy - 2.6, 23.4, cy + 2.6, 0.4),
              rrect(24.5, cy - 3.3, 26.5, cy + 1.9, 0.4),
              rrect(27.6, cy - 2.0, 29.6, cy + 3.2, 0.4)]
    shape = clean(unary_union([frame, txt, underline, mic_ring, axis] + lobes + blocks))
    return bridge_islands(shape, avoid=keepout()[0])

def variante_negativ():
    """2 · Vollflächig: Folie deckt die Oberseite, Schrift/Motiv sind ausgeschnitten (Schablonenstil)."""
    plate = rrect(FACE[0] + 0.6, FACE[1] + 0.6, FACE[2] - 0.6, FACE[3] - 0.6, 1.2)
    cut = []
    # zweizeilig, damit die Buchstaben groß genug für saubere Stege sind
    cap = min(fit_cap('MIC2', 26.0, 6.4, 1.0), fit_cap('MIDI', 26.0, 6.4, 1.0))
    cut.append(text_poly('MIC2', cap, 18.0, 6.2 + cap, track=1.0))
    cut.append(text_poly('MIDI', cap, 18.0, 6.2 + 2 * cap + 2.6, track=1.0))
    cy = MIC[1]
    cut.append(Point(MIC[0], MIC[1]).buffer(MIC[2] + 1.6, 128))       # schwarzer Kreis ums Mikro
    cut += [lens(6.0, cy, 3.0, 3.0), lens(9.2, cy, 3.4, 6.8), lens(12.7, cy, 3.4, 4.4)]
    cut += [rrect(22.0, cy - 2.6, 24.0, cy + 2.6, 0.4), rrect(25.1, cy - 3.3, 27.1, cy + 1.9, 0.4), rrect(28.2, cy - 2.0, 30.2, cy + 3.2, 0.4)]
    cut += [Point(LED[0], LED[1]).buffer(LED[2] + 0.6, 64), Point(BTN[0], BTN[1]).buffer(BTN[2] + 0.6, 64)]
    sheet = plate.difference(unary_union(cut))
    # Schablonen-Stege: Innenteil des D (und alles Lose) hält über einen Steg
    sheet = bridge_islands(sheet, avoid=keepout()[0])
    # zu spitze Folienkeile (z. B. in der Kerbe des M) abrunden, sonst reißen sie beim Abziehen
    sheet = sheet.buffer(-MIN_LINE / 2 - 0.02, 32).buffer(MIN_LINE / 2 + 0.02, 32)
    sheet = bridge_islands(sheet, avoid=keepout()[0])
    return sheet, unary_union(cut)

def variante_trichter():
    """3 · Schalltrichter: Schallbögen links/rechts vom Mikro, Schrift im Bogen darüber."""
    c = (MIC[0], MIC[1])
    parts = [ring(MIC, MIC[2] + 0.5, MIC[2] + 1.5)]
    parts.append(bar((c[0] - 9.0, c[1]), (c[0] + 9.0, c[1]), 0.9))     # Achse durch die Bögen
    for r in (4.7, 6.7, 8.7):
        parts.append(arc(c, r, 0.9, 180 - 38, 180 + 38))             # links
        parts.append(arc(c, r, 0.9, -38, 38))                         # rechts
    base_r = 10.2
    parts.append(arc(c, base_r, 0.9, 200, 340))                       # Grundbogen der Schrift
    parts.append(text_on_arc('MIC2MIDI', 4.3, c, base_r + 0.25, track=0.3))
    # Stege vom Grundbogen zu den Schallbögen, damit alles ein Teil ist
    for a in (200, 340):
        ra = math.radians(a)
        parts.append(bar((c[0] + 8.7 * math.cos(ra), c[1] + 8.7 * math.sin(ra)),
                         (c[0] + base_r * math.cos(ra), c[1] + base_r * math.sin(ra)), 0.9))
    return bridge_islands(clean(unary_union(parts)), avoid=keepout()[0])

# ---------------------------------------------------------------- Prüfen + Ausgeben
def check(name, shape, negative=False):
    holes, inside = keepout()
    pieces = list(shape.geoms) if isinstance(shape, MultiPolygon) else [shape]
    inner = sum(len(p.interiors) for p in pieces)
    thin = thin_parts(shape)
    thin_area = thin.area
    hit_holes = shape.intersection(holes).area
    outside = shape.difference(inside).area
    print(f'{name:28s} Teile: {len(pieces)}  innere Ausschnitte: {inner:2d}  '
          f'zu dünn (<{MIN_LINE} mm): {thin_area:.2f} mm²  in Löchern: {hit_holes:.2f} mm²  über Rand: {outside:.2f} mm²')
    return len(pieces), inner, thin_area, hit_holes, outside

def thin_parts(shape, tol=0.12):
    """Stellen, an denen die Folie schmaler als MIN_LINE ist (ohne spitze Ecken)."""
    opened = shape.buffer(-MIN_LINE / 2, 32).buffer(MIN_LINE / 2, 32)
    removed = shape.difference(opened)
    parts = removed.geoms if hasattr(removed, 'geoms') else [removed]
    # Ecken verlieren nur kleine Zwickel; echte dünne Stege sind lang und schmal
    real = [g for g in parts if g.area > tol and g.length > 2.0]
    return unary_union(real) if real else Polygon()

def to_path(shape, prec=3):
    polys = list(shape.geoms) if isinstance(shape, MultiPolygon) else [shape]
    d = []
    for p in polys:
        for ring_ in [p.exterior] + list(p.interiors):
            pts = list(ring_.coords)[:-1]
            d.append('M' + ' L'.join(f'{x:.{prec}f},{y:.{prec}f}' for x, y in pts) + ' Z')
    return ' '.join(d)

def write_svg(path, shape, title):
    svg = f'''<?xml version="1.0" encoding="UTF-8"?>
<!-- {title}
     Mic2MIDI Deckel-Aufkleber, Maßstab 1:1 in mm ({W:g} x {H:g} mm = Deckel außen).
     Hochformat: DIN-Buchse oben, USB unten. Nicht spiegeln (normale Klebefolie).
     © 2026 Feineflammen · CC BY 4.0 · Schrift: Inter Display Black (SIL OFL) -->
<svg xmlns="http://www.w3.org/2000/svg" width="{W:g}mm" height="{H:g}mm" viewBox="0 0 {W:g} {H:g}">
  <title>{title}</title>
  <path d="{to_path(shape)}" fill="#000000" fill-rule="evenodd"/>
</svg>
'''
    open(path, 'w', encoding='utf-8').write(svg)

if __name__ == '__main__':
    import json
    v1 = variante_welle()
    v2, v2cut = variante_negativ()
    v3 = variante_trichter()
    res = {}
    res['1'] = check('1 Welle wird zu Noten', v1)
    res['2'] = check('2 Negativ vollflächig', v2)
    res['3'] = check('3 Schalltrichter', v3)
    write_svg('Mic2MIDI_Deckel_1_Welle.svg', v1, 'Variante 1 · Welle wird zu Noten')
    write_svg('Mic2MIDI_Deckel_2_Negativ.svg', v2, 'Variante 2 · Negativ, vollflächig')
    write_svg('Mic2MIDI_Deckel_3_Schalltrichter.svg', v3, 'Variante 3 · Schalltrichter')
    import pickle
    pickle.dump({'1': v1, '2': v2, '3': v3}, open('shapes.pkl', 'wb'))   # für vorschau.py
