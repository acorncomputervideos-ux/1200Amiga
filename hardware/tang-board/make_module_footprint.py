#!/usr/bin/env python3
"""Writes own.pretty: the two plug-in modules, each on two 20-pin sockets (2.54 mm).
Seen from above with the module's USB-C or micro-USB socket at the top. Origin: middle of the board.

Pico: Raspberry Pi's drawing (51 x 21, rows 17.78 apart). Tang Nano 20K: 54.04 x 22.55, the rows
(20.32 apart) and the place of the first pin measured in Sipeed's own picture of the board.

SPDX-License-Identifier: MIT
"""
import os
HERE = os.path.dirname(os.path.abspath(__file__))
def module(name, descr, length, width, rows, first, number):
    o = [f'(footprint "{name}" (version 20221018) (generator pcbnew)', '(layer "F.Cu")', f'(descr "{descr}")', '(attr through_hole)',
         '(fp_text reference "REF**" (at 0 -3) (layer "F.SilkS") (effects (font (size 1 1) (thickness 0.15))))', f'(fp_text value "{name}" (at 0 0) (layer "F.Fab") (effects (font (size 1 1) (thickness 0.15))))']
    rect = lambda a, b, c, d, l, w: o.append(f'(fp_rect (start {a:.3f} {b:.3f}) (end {c:.3f} {d:.3f}) (stroke (width {w}) (type solid)) (fill none) (layer "{l}"))')
    rect(-width / 2, -length / 2, width / 2, length / 2, 'F.Fab', .1); y0 = -length / 2 + first
    for s in (-1, 1):
        rect(s * rows / 2 - 1.27, y0 - 1.27, s * rows / 2 + 1.27, y0 + 49.53, 'F.SilkS', .12); rect(s * rows / 2 - 1.27, y0 - 1.27, s * rows / 2 + 1.27, y0 + 49.53, 'F.CrtYd', .05)   # the sockets: small parts may be between them
    rect(-4, -length / 2, 4, -length / 2 + 3, 'F.SilkS', .12)                       # its USB socket: which way round
    for i in range(20):
        for s in (-1, 1): o.append(f'(pad "{number(i, s)}" thru_hole {"rect" if i == 0 and s < 0 else "oval"} (at {s * rows / 2:.2f} {y0 + 2.54 * i:.2f}) (size 1.7 1.7) (drill 1) (layers "*.Cu" "*.Mask"))')
    open(f'{HERE}/own.pretty/{name}.kicad_mod', 'w').write('\n'.join(o) + '\n)\n')
module('Pico_Socket', 'Raspberry Pi Pico with pins, on two 1x20 sockets', 51, 21, 17.78, 1.37, lambda i, s: i + 1 if s < 0 else 40 - i)
module('TangNano20K_Socket', 'Sipeed Tang Nano 20K with pins, on two 1x20 sockets. L and R: left and right row, counted from its USB-C socket', 54.04, 22.55, 20.32, 2.6, lambda i, s: f'{"L" if s < 0 else "R"}{i + 1}')
