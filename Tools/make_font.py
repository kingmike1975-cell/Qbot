#!/usr/bin/env python3
"""Draws the Qbot Vector typeface: an original single-stroke alphabet in the spirit of
early-80s vector arcade screens, with the clipped corners of the robot's mouth.
Each letter is a list of straight pen strokes on a 4 x 6 grid. Needs fonttools and shapely.
Run: python3 make_font.py <output folder>"""
import sys
from fontTools.fontBuilder import FontBuilder
from fontTools.pens.ttGlyphPen import TTGlyphPen
from shapely.geometry import LineString, MultiPolygon
from shapely.ops import unary_union

# "x,y x,y ..." is one pen stroke; "/" lifts the pen. Second value is the width.
G = {
 'A': ("0,0 0,4 2,6 4,4 4,0 / 0,2 4,2", 4),
 'B': ("0,0 0,6 3,6 4,5 4,4 3,3 0,3 / 3,3 4,2 4,1 3,0 0,0", 4),
 'C': ("4,6 1,6 0,5 0,1 1,0 4,0", 4),
 'D': ("0,0 0,6 2.6,6 4,4.6 4,1.4 2.6,0 0,0", 4),
 'E': ("4,6 0,6 0,0 4,0 / 0,3 3,3", 4),
 'F': ("4,6 0,6 0,0 / 0,3 3,3", 4),
 'G': ("4,6 1,6 0,5 0,1 1,0 4,0 4,3 2.2,3", 4),
 'H': ("0,0 0,6 / 4,0 4,6 / 0,3 4,3", 4),
 'I': ("0,6 2,6 / 1,6 1,0 / 0,0 2,0", 2),
 'J': ("4,6 4,1 3,0 1,0 0,1 0,2", 4),
 'K': ("0,0 0,6 / 4,6 1,3 4,0 / 0,3 1,3", 4),
 'L': ("0,6 0,0 4,0", 3.8),
 'M': ("0,0 0,6 2.4,3.4 4.8,6 4.8,0", 4.8),
 'N': ("0,0 0,6 4,0 4,6", 4),
 'O': ("1,0 0,1 0,5 1,6 3,6 4,5 4,1 3,0 1,0", 4),
 'P': ("0,0 0,6 3,6 4,5 4,3.6 3,2.6 0,2.6", 4),
 'Q': ("1,0 0,1 0,5 1,6 3,6 4,5 4,1 3,0 1,0 / 2.4,1.8 4.4,-0.5", 4.2),
 'R': ("0,0 0,6 3,6 4,5 4,3.8 3,2.8 0,2.8 / 1.8,2.8 4,0", 4),
 'S': ("4,6 1,6 0,5 0,4 1,3 3,3 4,2 4,1 3,0 0,0", 4),
 'T': ("0,6 4.2,6 / 2.1,6 2.1,0", 4.2),
 'U': ("0,6 0,1 1,0 3,0 4,1 4,6", 4),
 'V': ("0,6 0,3 2,0 4,3 4,6", 4),
 'W': ("0,6 0,0 2.4,2.6 4.8,0 4.8,6", 4.8),
 'X': ("0,0 4,6 / 0,6 4,0", 4),
 'Y': ("0,6 0,4.6 2,3 4,4.6 4,6 / 2,3 2,0", 4),
 'Z': ("0,6 4,6 0,0 4,0", 4),
 '0': ("1,0 0,1 0,5 1,6 3,6 4,5 4,1 3,0 1,0 / 2,2.5 2,3.5", 4),
 '1': ("0.6,4.6 2,6 2,0 / 0.6,0 3.4,0", 4),
 '2': ("0,6 3,6 4,5 4,4 3,3 1,3 0,2 0,0 4,0", 4),
 '3': ("0,6 3,6 4,5 4,4 3,3 1.2,3 / 3,3 4,2 4,1 3,0 0,0", 4),
 '4': ("3.2,0 3.2,6 0,2 4.2,2", 4.2),
 '5': ("4,6 0,6 0,3.4 3,3.4 4,2.4 4,1 3,0 0,0", 4),
 '6': ("3.6,6 1,6 0,5 0,1 1,0 3,0 4,1 4,2.4 3,3.4 0,3.4", 4),
 '7': ("0,6 4,6 4,5 1.6,0", 4),
 '8': ("1,3 0,4 0,5 1,6 3,6 4,5 4,4 3,3 1,3 0,2 0,1 1,0 3,0 4,1 4,2 3,3", 4),
 '9': ("0.4,0 3,0 4,1 4,5 3,6 1,6 0,5 0,3.6 1,2.6 4,2.6", 4),
 '.': ("0.3,0 0.3,0.25", 0.6), ',': ("0.7,0.4 0,-1", 0.8), ':': ("0.3,1 0.3,1.3 / 0.3,3.7 0.3,4", 0.6), ';': ("0.7,0.6 0,-0.8 / 0.6,3.6 0.6,3.9", 0.8),
 '!': ("0.3,6 0.3,2 / 0.3,0 0.3,0.25", 0.6), '?': ("0,5 1,6 2.6,6 3.6,5 3.6,4 1.8,2.6 1.8,1.8 / 1.8,0 1.8,0.25", 3.6),
 '-': ("0,3 2.4,3", 2.4), '\u2212': ("0,3 3,3", 3), '+': ("0,3 3.2,3 / 1.6,1.4 1.6,4.6", 3.2), '=': ("0,2.2 3.2,2.2 / 0,3.8 3.2,3.8", 3.2),
 '/': ("0,-0.4 2.8,6.4", 2.8), '\\': ("0,6.4 2.8,-0.4", 2.8), '|': ("0.3,-1 0.3,7", 0.6), '_': ("0,-0.6 4,-0.6", 4),
 '(': ("1.6,6.6 0,5 0,1 1.6,-0.6", 1.6), ')': ("0,6.6 1.6,5 1.6,1 0,-0.6", 1.6), '[': ("1.4,6.6 0,6.6 0,-0.6 1.4,-0.6", 1.4), ']': ("0,6.6 1.4,6.6 1.4,-0.6 0,-0.6", 1.4),
 '<': ("3,5 0,3 3,1", 3), '>': ("0,5 3,3 0,1", 3), "'": ("0.3,6.2 0.3,4.6", 0.6), '\u2019': ("0.5,6.2 0.2,4.6", 0.7), '"': ("0.3,6.2 0.3,4.6 / 1.7,6.2 1.7,4.6", 2),
 '%': ("0.2,0 3.8,6 / 0.9,4.2 0,4.9 0.5,6 1.3,5.6 0.9,4.2 / 3.1,1.8 4,1.1 3.5,0 2.7,0.4 3.1,1.8", 4),
 '&': ("4.2,0 0.8,4.4 0.8,5.4 1.4,6 2.4,6 3,5.4 3,4.6 0,2 0,1 1,0 2.4,0 4.2,2.2", 4.2), '#': ("1,0.4 1.6,5.6 / 2.6,0.4 3.2,5.6 / 0,2 3.8,2 / 0.3,4 4.1,4", 4.1),
 '*': ("1.5,1.6 1.5,4.4 / 0.2,2.3 2.8,3.7 / 0.2,3.7 2.8,2.3", 3), '\u2026': ("0.3,0 0.3,0.25 / 2.2,0 2.2,0.25 / 4.1,0 4.1,0.25", 4.4), '@': ("4,0 1,0 0,1 0,5 1,6 3,6 4,5 4,2 2,2 2,4 4,4", 4),
}
U, GAP = 112, 1.75          # font units per grid step, space between letters in grid steps

def outline(strokes, pen_w, k, dx):
    shapes = []
    for s in strokes.split('/'):
        pts = [tuple(float(v) for v in p.split(',')) for p in s.split()]
        pts = [((x * k + dx) * U, y * k * U) for x, y in pts]
        shapes.append(LineString(pts).buffer(pen_w / 2, cap_style='square' if len(pts) < 3 else 'flat' if pts[0] == pts[-1] else 'square', join_style='mitre', mitre_limit=2.5))
        if pts[0] == pts[-1]: shapes.append(LineString([pts[-2], pts[0], pts[1]]).buffer(pen_w / 2, cap_style='flat', join_style='mitre', mitre_limit=2.5))
    return unary_union(shapes)

def glyph(shape):
    pen = TTGlyphPen(None)
    for poly in (shape.geoms if isinstance(shape, MultiPolygon) else [shape]):
        rings = [(list(poly.exterior.coords)[:-1], not poly.exterior.is_ccw)] + [(list(r.coords)[:-1], r.is_ccw) for r in poly.interiors]
        for pts, right in rings:
            if not right: pts = pts[::-1]
            pen.moveTo((round(pts[0][0]), round(pts[0][1])))
            for x, y in pts[1:]: pen.lineTo((round(x), round(y)))
            pen.closePath()
    return pen.glyph()

def build(path, style, pen_w):
    order, cmap, gl, adv = ['.notdef', 'space'], {32: 'space', 160: 'space'}, {}, {}
    box = TTGlyphPen(None); gl['.notdef'] = box.glyph(); gl['space'] = TTGlyphPen(None).glyph(); adv['.notdef'] = (500, 0); adv['space'] = (int(2.9 * U), 0)
    def add(ch, strokes, w, k):
        n = 'uni%04X' % ord(ch); order.append(n); cmap[ord(ch)] = n
        gl[n] = glyph(outline(strokes, pen_w, k, GAP / 2)); adv[n] = (round((w * k + GAP) * U), 0)
    for ch, (s, w) in G.items():
        add(ch, s, w, 1)
        if ch.isalpha(): add(ch.lower(), s, w, 0.80)      # lower case is a smaller capital
    fb = FontBuilder(1000, isTTF=True); fb.setupGlyphOrder(order); fb.setupCharacterMap(cmap); fb.setupGlyf(gl)
    glyf = fb.font['glyf']; fb.setupHorizontalMetrics({n: (adv[n][0], glyf[n].xMin if hasattr(glyf[n], 'xMin') else 0) for n in order})
    fb.setupHorizontalHeader(ascent=860, descent=-190)
    fb.setupNameTable({'familyName': 'Qbot Vector', 'styleName': style, 'uniqueFontIdentifier': 'QbotVector-' + style, 'fullName': 'Qbot Vector ' + style, 'psName': 'QbotVector-' + style, 'version': 'Version 1.0'})
    fb.setupOS2(sTypoAscender=860, sTypoDescender=-190, usWinAscent=900, usWinDescent=200, sCapHeight=6 * U, sxHeight=int(4.8 * U)); fb.setupPost()
    fb.save(path)

out = sys.argv[1] if len(sys.argv) > 1 else '.'
build(out + '/QbotVector-Regular.ttf', 'Regular', 82)
build(out + '/QbotVector-Bold.ttf', 'Bold', 116)
