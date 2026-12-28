#!/usr/bin/env python3
"""Draws the makers toolbar icons: resources/images/maker_<id>.svg and maker_<id>_dark.svg.
Same look as the main toolbar: 40x40, grey outline, one purple accent."""
import os
OUT = os.path.join(os.path.dirname(__file__), '..', 'resources', 'images')
G = '{g}'; A = '{a}'
def s(d, c=G, w=1.6): return f'<path d="{d}" fill="none" stroke="{c}" stroke-width="{w}" stroke-linecap="round" stroke-linejoin="round"/>'
def circ(x, y, r, c=G, fill=False): return f'<circle cx="{x}" cy="{y}" r="{r}" fill="{c if fill else "none"}" stroke="{c}" stroke-width="1.6"/>'
def star(cx, cy, R, r, c=A):
    import math
    pts = []
    for i in range(10):
        a = -math.pi/2 + i*math.pi/5; rr = R if i % 2 == 0 else r
        pts.append(f'{cx+rr*math.cos(a):.1f},{cy+rr*math.sin(a):.1f}')
    return s('M' + 'L'.join(pts) + 'Z', c)
ICONS = {
 'building-blocks': s('M6 20h28v12H6z') + s('M6 20l4-4h28l-4 4M34 20l4-4v12l-4 4') + ''.join(circ(x, 17.5, 1.8, A) for x in (13, 21, 29)),
 'christmas-ornaments': s('M20 4v5M17 9h6v3h-6z') + circ(20, 23, 11) + s('M10 21q10 4 20 0', A) + s('M10.5 27q9.5 4 19 0', A),
 'earrings-pendants': circ(20, 7, 3) + s('M20 10v4') + s('M20 14l9 10-9 12-9-12z') + s('M20 19l4 5-4 6-4-6z', A),
 'fabric-bookmarks': s('M12 4h16v32l-8-6-8 6z') + s('M12 10h16M12 16h16M12 22h16M17 4v26M23 4v26', A, 1),
 'hanukkah-dreidels': s('M20 3v6') + s('M12 9h16v14l-8 13-8-13z') + s('M16 14h8M20 14v6M16 20h5', A),
 'key-chains': circ(13, 13, 7) + circ(13, 13, 2.5, A) + s('M18 18l15 15M27 27l3-3M30 30l3-3'),
 'thermoform-shapes': s('M6 26q14-18 28 0') + s('M6 26h28') + s('M11 26q9-12 18 0M15 26q5-6 10 0', A, 1.2) + s('M20 4v6M17 7l3 3 3-3', A),
 'wall-art': s('M5 6h30v28H5z') + s('M5 20h30M20 6v28', G, 1) + s('M9 28q6-12 11-4t11-8', A),
 'box-maker': s('M5 14l15-7 15 7v14l-15 7-15-7z') + s('M5 14l15 7 15-7M20 21v14') + s('M12 10.5l15 7', A),
 'bag-maker': s('M8 15h24l-2 20H10z') + s('M14 15v-4a6 6 0 0 1 12 0v4') + s('M13 22l3 3 3-3 3 3 3-3 3 3', A),
 'stamp-maker': s('M16 4h8v4h-8zM18 8v6h4V8') + s('M8 14h24v7H8z') + s('M6 21h28v5H6z') + s('M11 32h18', A),
 'star-map': circ(20, 20, 15) + star(14, 15, 3.6, 1.5) + ''.join(circ(x, y, 0.9, A, True) for x, y in ((26, 12), (28, 22), (20, 27), (12, 26), (24, 30))) + s('M26 12l2 10-8 5', A, 0.8),
 'picture-frame': s('M5 5h30v30H5z') + s('M10 10h20v20H10z') + s('M12 27l6-8 4 5 3-3 4 6', A) + circ(25, 15, 2, A),
 'mask': s('M4 15q16-6 32 0q0 13-10 12-6-1-6-5 0 4-6 5Q4 28 4 15z') + s('M10 18q3-3 6 0-3 3-6 0zM24 18q3-3 6 0-3 3-6 0z', A),
 'card-embosser': s('M8 8h24v8H8z') + s('M11 8v8M15 8v8M19 8v8M23 8v8M27 8v8', A, 1) + s('M4 22h32v12H4z') + s('M8 28h6M17 28h12', A),
 'tulle-card': s('M7 9h26v22H7z') + s('M7 15h26M7 21h26M7 27h26M13 9v22M20 9v22M27 9v22', G, 0.7) + s('M10 18q5-6 10 0t10 0', A),
 'phone-case': s('M12 3h16a3 3 0 0 1 3 3v28a3 3 0 0 1-3 3H12a3 3 0 0 1-3-3V6a3 3 0 0 1 3-3z') + circ(15, 9, 2) + s('M14 22l6 6 6-6-6-6z', A),
 'lightbox': s('M6 8h28v26H6z') + s('M6 30h28') + s('M14 14l6 10 6-10', A) + s('M20 3v2M9 4l1.5 2M31 4l-1.5 2', A),
 'lampshade': s('M20 3v5') + s('M13 8h14l6 18H7z') + s('M17 26v6h6v-6M14 34h12') + s('M11 15h18M9 21h22', A, 1.2),
 'lithophane': s('M6 6h22v28H6z') + s('M28 12l6-2v20l-6-2', G, 1.2) + s('M9 28l6-8 4 5 3-3 4 6', A) + circ(20, 13, 2.5, A),
 'menorah': s('M20 6v6M8 12v8a12 10 0 0 0 24 0v-8M14 12v8a6 5 0 0 0 12 0v-8') + s('M20 12v20M13 36h14M16 32h8') + ''.join(circ(x, 9.5, 1.3, A, True) for x in (8, 14, 26, 32)) + circ(20, 3.5, 1.3, A, True),
 'block-figures': s('M17 3h6v3h-6z') + s('M14 6h12v8H14z') + s('M12 15h16v10H12zM8 15h3v8H8zM29 15h3v8h-3z') + s('M12 26h7v10h-7zM21 26h7v10h-7z') + circ(17.5, 10, 0.8, A, True) + circ(22.5, 10, 0.8, A, True),
 'flutes': s('M5 29L29 5l6 6L11 35z') + s('M25 9l6 6') + ''.join(circ(x, 40 - x, 1.4, A, True) for x in (12, 16, 20, 24)) + s('M30 26v7M30 26l5-1.5v7', A),
 'horns': s('M7 33a13 13 0 0 1 26 0') + s('M11.5 23.5C3 20 3 10 9 4c-1 7 2 11 9 15') + s('M28.5 23.5C37 20 37 10 31 4c1 7-2 11-9 15') + s('M6.5 15l5-2.500M8.500 19.500l5-4M33.500 15l-5-2.500M31.500 19.500l-5-4', A),
 'cat-hands': s('M10 21V9.500a2 2 0 0 1 4 0V19M14 18V6.500a2 2 0 0 1 4 0V18M18 18V5.500a2 2 0 0 1 4 0V18M22 18V7.500a2 2 0 0 1 4 0V20') + s('M26 21l3.500-4a2 2 0 0 1 3.200 2.400L28 27.500C26.500 30 24.500 30.500 23 30.500H14.500C12 30.500 10 27 10 21') + s('M12 31v5M25 31v5M9 36h19', A),
 # Not makers: the row's scroll arrows and the main toolbar button that shows or hides the row.
 'arrow-left': s('M24 10L14 20l10 10', A, 2.4),
 'arrow-right': s('M16 10l10 10-10 10', A, 2.4),
 'row-toggle': s('M5 6h30v10H5z') + s('M9 11h4M17 11h4M25 11h4', G, 1.2) + s('M12 23l8 8 8-8', A, 2),
 'get-more': s('M20 5v18M13 16l7 7 7-7', A, 2) + s('M7 25v8h26v-8'),
 'get-more-update': s('M20 5v18M13 16l7 7 7-7', '#F5A623', 2.4) + s('M7 25v8h26v-8', '#F5A623', 2) + circ(32, 8, 3.5, '#F5A623', True),
 'generic': s('M8 8h10v10H8zM22 8h10v10H22zM8 22h10v10H8z') + s('M27 22v10M22 27h10', A),
}
for name, body in ICONS.items():
    for suffix, g in (('', '#2b3436'), ('_dark', '#b6b6b6')):
        svg = f'<svg xmlns="http://www.w3.org/2000/svg" width="40" height="40" viewBox="0 0 40 40">{body.replace(G, g).replace(A, "#5B5BD6")}</svg>\n'
        open(os.path.join(OUT, f'maker_{name}{suffix}.svg'), 'w').write(svg)
print(len(ICONS), 'icons')
