#!/usr/bin/env python3
"""Draws the board's shape: screw holes, ports and the place of the module.

  make_outline.py [folder with KiCad's footprints]

Writes cm4-board.kicad_pcb and the paper template in docs/images. All sizes are
in the table below; to correct one, change it and run this again. Once parts are
placed or tracks drawn in KiCad, do not run it again: it overwrites the board.

SPDX-License-Identifier: MIT
"""
import os, re, sys, uuid

HERE = os.path.dirname(os.path.abspath(__file__))
FP = sys.argv[1] if len(sys.argv) > 1 else '/usr/share/kicad/footprints'

# ---- sizes in mm. x from the left end, d from the back edge, seen from above with
# the ports towards you. Measured in a photo, with the original's own parts as
# rulers (USB pins 7.00, memory chips 0.800): expect 0.3 mm error, more at the button.
WIDTH, DEPTH_L, DEPTH_R = 141.3, 61.5, 42.8     # whole width; depth of the left and of the right part
LEFT = 64.5                                     # width of the deep left part
RECESS, RECESS_D = 20.5, 3.35                   # step in the back edge at the button
SCREWS = [(2.55, 5.4), (6.65, 58.5), (60.55, 58.4), (68.3, 17.1), (121.2, 17.2)]
PINS = [(2.6, 10.65), (55.4, 58.4), (72.35, 17.1), (117.2, 17.2)]   # plastic pins of the case go through these
SCREW_HOLE, PIN_HOLE = 2.7, 2.4                 # original about 2.5 and 2.1
BUTTON, USBC, HDMI = 13.1, 30.57, 51.55         # centres
USB = [75.5, 93.95, 112.7, 131.35]
USB_IN = 99.05                                  # the one inside, facing the front
FACE = 1.4                                      # how far the ports stick out at the back
MODULE = (5.0, 7.8)                             # corner of the 55 x 40 module, from the left and FRONT edge
KEYBOARD_D, LIGHTS = 29.4, 47.0                 # middle of the plugs: at the right edge, at the front edge
# --------------------------------------------------------------------------------

Y = lambda d: round(DEPTH_L - d, 3)             # in the file y runs from the front edge to the back
OX, OY = 60, 60                                 # place on the page
uid = lambda *a: str(uuid.uuid5(uuid.UUID('6f1d3c52-0000-4000-8000-000000001201'), '/'.join(map(str, a))))
out = []

def outline():
    """corners with their radius; the two inside ones are what a router bit can do"""
    s, r = Y(DEPTH_R), Y(RECESS_D)
    return [(0, 0, .5), (LEFT, 0, .5), (LEFT, s, 1), (WIDTH, s, .5), (WIDTH, DEPTH_L, .5), (RECESS, DEPTH_L, .5), (RECESS, r, 1), (0, r, .5)]
def edges():
    P = outline(); n = len(P); unit = lambda a, b: ((b[0] > a[0]) - (b[0] < a[0]), (b[1] > a[1]) - (b[1] < a[1]))
    ends = []
    for i, (x, y, r) in enumerate(P):
        u, v = unit(P[i], P[i - 1]), unit(P[i], P[(i + 1) % n])
        a, b = (x + u[0] * r, y + u[1] * r), (x + v[0] * r, y + v[1] * r); c = (x + (u[0] + v[0]) * r, y + (u[1] + v[1]) * r); k = 2 ** -.5
        ends.append((a, (c[0] - (u[0] + v[0]) * r * k, c[1] - (u[1] + v[1]) * r * k), b))
    for i in range(n): yield 'arc', ends[i]; yield 'line', (ends[i][2], ends[(i + 1) % n][0])

pt = lambda p: f'{p[0] + OX:.4f} {p[1] + OY:.4f}'
def line(a, b, layer, w=.15): out.append(f'(gr_line (start {pt(a)}) (end {pt(b)}) (stroke (width {w}) (type default)) (layer "{layer}") (tstamp {uid(layer, a, b)}))')
def rect(a, b, layer, w=.15): out.append(f'(gr_rect (start {pt(a)}) (end {pt(b)}) (stroke (width {w}) (type dash)) (fill none) (layer "{layer}") (tstamp {uid(layer, a, b)}))')
def text(t, x, y, layer='Cmts.User', size=1.5, just=''):
    t = t.replace('\n', '\\n')
    out.append(f'(gr_text "{t}" (at {pt((x, y))}) (layer "{layer}") (tstamp {uid("t", t, x, y)}) (effects (font (size {size} {size}) (thickness {size * .13:.3f})){just}))')
def dim(a, b, h, vertical=False):
    v = abs(b[1] - a[1]) if vertical else abs(b[0] - a[0]); m = ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2)
    tx = (a[0] + h - 1.6, m[1]) if vertical else (m[0], a[1] + h - 1.6)
    out.append(f'(dimension (type orthogonal) (layer "Cmts.User") (tstamp {uid("d", a, b, h)}) (pts (xy {pt(a)}) (xy {pt(b)})) (height {h}) (orientation {int(vertical)})'
               f'(gr_text "{v:.2f}" (at {pt(tx)}{" 90" if vertical else ""}) (layer "Cmts.User") (tstamp {uid("dt", a, b, h)}) (effects (font (size 1.5 1.5) (thickness 0.2))))'
               '(format (prefix "") (suffix "") (units 3) (units_format 0) (precision 2)) (style (thickness 0.12) (arrow_length 1) (text_position_mode 0) (extension_height 0.5) (extension_offset 0.5) keep_text_aligned))')

def circuit():
    """reference -> (path, footprint, value) from the schematic, so that KiCad knows these are the same parts"""
    r = {}
    for f in ('power', 'module', 'hdmi-sd', 'usb-hub', 'usb-ports'):
        for s in re.split(r'\n(?=\(symbol \(lib_id)', open(f'{HERE}/{f}.kicad_sch').read())[1:]:
            g = lambda k: re.search(k, s)
            r[g(r'"Reference" "([^"]*)"')[1]] = ('/' + g(r'\(path "/[^/]*/([^"]*)"')[1] + '/' + g(r'\(uuid ([^)]*)\)')[1], g(r'"Footprint" "([^"]*)"')[1], g(r'"Value" "([^"]*)"')[1])
    return r
PARTS = circuit()
def place(ref, x, y, rot=0, fp=None, value='', drill=None):
    path, f, v = PARTS.get(ref, ('', fp, value)); lib, name = f.split(':')
    t = open(f'{FP}/{lib}.pretty/{name}.kicad_mod').read()
    t = re.sub(r'\(tstamp [^)]*\)', lambda m, c=iter(range(9999)): f'(tstamp {uid(ref, next(c))})', t); t = re.sub(r'\s*\(tedit [^)]*\)', '', t)
    t = re.sub(r'^\(footprint "[^"]*"\s*(\(version \d+\))?\s*(\(generator \w+\))?\s*\(layer "F.Cu"\)', '', t.strip())
    t = t.replace('"REF**"', f'"{ref}"', 1).replace(f'fp_text value "{name}"', f'fp_text value "{v}"', 1)
    if drill: t = re.sub(r'\(size [\d.]+ [\d.]+\) \(drill [\d.]+\)', f'(size {drill} {drill}) (drill {drill})', t)
    out.append(f'(footprint "{f}" (layer "F.Cu") (tstamp {uid("fp", ref)}) (at {pt((x, y))} {rot})' + (f' (path "{path}")' if path else '') + t)

def board():
    for k, p in edges():
        if k == 'line': line(*p, 'Edge.Cuts', .1)
        else: out.append(f'(gr_arc (start {pt(p[0])}) (mid {pt(p[1])}) (end {pt(p[2])}) (stroke (width 0.1) (type default)) (layer "Edge.Cuts") (tstamp {uid("arc", p[1])}))')
    for i, (x, d) in enumerate(SCREWS): place(f'H{i + 1}', x, Y(d), fp='MountingHole:MountingHole_2.7mm_M2.5', value='case screw', drill=SCREW_HOLE)
    for i, (x, d) in enumerate(PINS): place(f'H{i + 6}', x, Y(d), fp='MountingHole:MountingHole_2.5mm', value='case pin', drill=PIN_HOLE)
    # each port so that its front is FACE outside the edge; the numbers are the footprints' own
    place('SW1', BUTTON + 2.25, Y(RECESS_D) - 2.8, 180)
    place('J1', USBC, DEPTH_L + FACE - 3.675)
    place('J7', HDMI, DEPTH_L + FACE - 4.5)
    for i, x in enumerate(USB): place(f'J{9 + i}', x - 3.5, DEPTH_L + FACE - 12.99)
    place('J13', USB_IN + 3.5, Y(DEPTH_R) + 13.0, 180)
    mx, my = MODULE; rect((mx, my), (mx + 55, my + 40), 'Dwgs.User')
    for i, (a, b) in enumerate(((3.5, 3.5), (51.5, 3.5), (3.5, 36.5), (51.5, 36.5))): place(f'H{i + 10}', mx + a, my + b, fp='MountingHole:MountingHole_2.7mm_M2.5', value='module screw')
    # the module's two plugs, pins 1-100 towards the front, 101-200 (HDMI, USB) towards the back
    for y, n in ((3.04, '1-100'), (36.96, '101-200')): rect((mx + 14.9, my + y - 1.7), (mx + 35.1, my + y + 1.7), 'Dwgs.User', .1); text(f'pins {n}', mx + 25, my + (8 if y < 20 else 33), 'Dwgs.User', 1.2)
    text('Compute Module 4', mx + 27.5, my + 20, 'Dwgs.User', 2)
    kx, ky = WIDTH, Y(KEYBOARD_D); rect((kx - 7, ky - 5), (kx, ky + 5), 'Dwgs.User'); text('keyboard\nplug: J14', kx - 13, ky, 'Dwgs.User', 1.2)
    rect((LIGHTS - 6, .4), (LIGHTS + 6, 6.6), 'Dwgs.User'); text('lights: J5', LIGHTS, 3.5, 'Dwgs.User', 1.2)
    b = DEPTH_L
    for i, x in enumerate([BUTTON, USBC, HDMI] + USB): dim((0, b), (x, b), 6 + 3.5 * i)
    dim((0, b), (WIDTH, b), 30.5); dim((0, 0), (LEFT, 0), -5); dim((0, 0), (0, b), -5, True); dim((WIDTH, Y(DEPTH_R)), (WIDTH, b), 6, True)
    text('DRAFT: shape only, measured in photos. Not for ordering.\nBack of the case is at the bottom.', LEFT + 5, 5, 'Cmts.User', 2, ' (justify left)')
    names = [(0, 'F.Cu', 'signal'), (1, 'In1.Cu', 'power'), (2, 'In2.Cu', 'power'), (31, 'B.Cu', 'signal'), (32, 'B.Adhes', 'user'), (33, 'F.Adhes', 'user'), (34, 'B.Paste', 'user'), (35, 'F.Paste', 'user'), (36, 'B.SilkS', 'user'), (37, 'F.SilkS', 'user'), (38, 'B.Mask', 'user'), (39, 'F.Mask', 'user'),
             (40, 'Dwgs.User', 'user'), (41, 'Cmts.User', 'user'), (44, 'Edge.Cuts', 'user'), (45, 'Margin', 'user'), (46, 'B.CrtYd', 'user'), (47, 'F.CrtYd', 'user'), (48, 'B.Fab', 'user'), (49, 'F.Fab', 'user')]
    layers = '\n'.join(f'({n} "{l}" {t})' for n, l, t in names)
    open(f'{HERE}/cm4-board.kicad_pcb', 'w').write('(kicad_pcb (version 20221018) (generator pcbnew)\n(general (thickness 1.6))\n(paper "A4")\n(title_block (title "Board outline") (date "2026-12-22") (rev "draft 1") (company "Compute Module 4 board for the THEA1200 case"))\n'
        f'(layers\n{layers}\n)\n(setup (pad_to_mask_clearance 0) (aux_axis_origin {OX} {OY}) (grid_origin {OX} {OY}))\n(net 0 "")\n' + '\n'.join(out) + '\n)\n')

def template():
    """A4, real size: a strip for the back of the case, and the board"""
    o = []; t = lambda s, x, y, a='': o.append(f'<text x="{x:.2f}" y="{y:.2f}" {a}>{s}</text>'); L = 20
    t('THEA1200 board, real size, second version', L, 14, 'font-size="5.5" font-weight="bold"'); t('Throw the first version away: it was up to 4 mm too wide. For a paper test only.', L, 21)
    o.append('<path d="M20 28H120M20 25.5V30.5M120 25.5V30.5M70 26.5V29.5" stroke="#000" stroke-width=".3" fill="none"/>'); t('Print at 100 % on A4, landscape. This line must be 100 mm long.', 123, 29.3)
    t('1. Strip for the back of the case', L, 42, 'font-weight="bold"'); t('Cut along the dashed line and hold it under the openings: does each mark meet the middle of its opening?', L, 47)
    o.append(f'<rect x="{L}" y="52" width="{WIDTH}" height="20" fill="none" stroke="#000" stroke-width=".25" stroke-dasharray="2 1"/>')
    ports = [(BUTTON, 'ON/OFF', 6), (USBC, 'POWER IN', 9), (HDMI, 'TV', 15)] + [(x, f'USB {i + 1}', 13.1) for i, x in enumerate(USB)]
    for x, n, w in ports: o.append(f'<path d="M{L + x:.2f} 52V57" stroke="#c00" stroke-width=".3"/><rect x="{L + x - w / 2:.2f}" y="57" width="{w}" height="5" fill="#dde3ea" stroke="#000" stroke-width=".25"/>'); t(n, L + x, 69, 'text-anchor="middle"')
    t('2. The board, seen from above', L, 85, 'font-weight="bold"'); t('Only for when the case is open anyway: lay it on the board and compare screws, pins and ports.', L, 90)
    T = 95; o.append('<polygon points="%s" fill="none" stroke="#000" stroke-width=".3"/>' % ' '.join(f'{L + x:.2f},{T + y:.2f}' for x, y, _ in outline()))
    o.append(f'<rect x="{L + MODULE[0]}" y="{T + MODULE[1]}" width="55" height="40" fill="none" stroke="#36c" stroke-width=".25" stroke-dasharray="1.5 1"/>'); t('Compute Module 4', L + MODULE[0] + 27.5, T + MODULE[1] + 21, 'text-anchor="middle" fill="#36c"')
    for l, h in ((SCREWS, SCREW_HOLE), (PINS, PIN_HOLE)):
        for x, d in l: o.append(f'<circle cx="{L + x:.2f}" cy="{T + Y(d):.2f}" r="{h / 2}" fill="none" stroke="#c00" stroke-width=".25"/>')
    for x, n, w in ports: y = T + Y(RECESS_D if x < RECESS else 0); o.append(f'<path d="M{L + x:.2f} {y:.2f}v-5" stroke="#c00" stroke-width=".3"/>'); t(n, L + x, T + DEPTH_L + 5, 'text-anchor="middle"')
    t('Measured in photos, using the original parts as rulers. Not for ordering a board.', L, T + DEPTH_L + 14)
    open(f'{HERE}/../../docs/images/cm4-board-template.svg', 'w').write('<svg xmlns="http://www.w3.org/2000/svg" width="297mm" height="210mm" viewBox="0 0 297 210" font-family="sans-serif" font-size="3.6">\n<rect width="297" height="210" fill="#fff"/>\n' + '\n'.join(o) + '</svg>\n')

board(); template(); print('ON/OFF to USB 4: %.1f, POWER IN to USB 4: %.1f' % (USB[3] - BUTTON, USB[3] - USBC))
