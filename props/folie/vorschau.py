"""Vorschau der Aufkleber auf dem Deckel. Erst deckel_svg.py ausführen, dann: python3 vorschau.py ohne-rot vorschau.png
(ohne Argumente werden Problemstellen rot markiert)"""
import pickle, sys, matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
from matplotlib.patches import PathPatch
from matplotlib.path import Path
from shapely.geometry import MultiPolygon, Point
import deckel_svg as D

def patch(shape, **kw):
    from shapely.geometry import Polygon
    geoms = list(shape.geoms) if hasattr(shape, 'geoms') else [shape]
    polys = []
    for g in geoms:
        if isinstance(g, Polygon): polys.append(g)
        elif isinstance(g, MultiPolygon): polys += list(g.geoms)
    verts, codes = [], []
    for p in polys:
        if p.is_empty: continue
        for r in [p.exterior] + list(p.interiors):
            c = list(r.coords); verts += c; codes += [Path.MOVETO] + [Path.LINETO] * (len(c) - 2) + [Path.CLOSEPOLY]
    return PathPatch(Path(verts, codes), **kw) if verts else None

def draw(ax, shape, title, color='#f4f1ea', problems=True):
    lid = D.rrect(0, 0, D.W, D.H, 4.0)
    ax.add_patch(patch(lid, fc='#16171b', ec='#333', lw=0.5))
    ax.add_patch(patch(D.rrect(*D.FACE, 2.5), fc='#1d1f24', ec='none'))
    for c in (D.MIC, D.LED, D.BTN):
        ax.add_patch(patch(Point(c[0], c[1]).buffer(c[2], 64), fc='#050505', ec='none'))
    ax.add_patch(Point(D.LED[0], D.LED[1]).buffer(1.6) and patch(Point(D.LED[0], D.LED[1]).buffer(1.8, 64), fc='#4a6cff', ec='none', alpha=0.6))
    ax.add_patch(patch(shape, fc=color, ec='none'))
    if problems:
        holes, inside = D.keepout()
        thin = D.thin_parts(shape)
        for bad in (thin.buffer(0.15), shape.intersection(holes), shape.difference(inside)):
            p = patch(bad, fc='#ff2a2a', ec='none', alpha=0.9)
            if p is not None and bad.area > 0.02: ax.add_patch(p)
    ax.set_xlim(-1, D.W + 1); ax.set_ylim(D.H + 1, -1); ax.set_aspect('equal'); ax.axis('off')
    ax.set_title(title, fontsize=10)

if __name__ == '__main__':
    shapes = pickle.load(open('shapes.pkl', 'rb'))
    fig, axs = plt.subplots(1, 3, figsize=(9, 6), dpi=130, facecolor='white')
    names = {'1': '1 · Welle wird zu Noten', '2': '2 · Negativ, vollflächig', '3': '3 · Schalltrichter'}
    for ax, k in zip(axs, '123'):
        draw(ax, shapes[k], names[k], problems=len(sys.argv) < 2)
    plt.tight_layout(); plt.savefig(sys.argv[2] if len(sys.argv) > 2 else 'vorschau_pruefung.png', facecolor='white')
