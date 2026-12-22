#!/usr/bin/env python3
"""Writes own.pretty/CM4_Module.kicad_mod: the two sockets, four screws and the
outline of a Compute Module 4, from the sizes in its datasheet. Pins 1-100 at the
top, 101-200 at the bottom; origin is the upper left screw.

SPDX-License-Identifier: MIT
"""
import os
o = ['(footprint "CM4_Module" (version 20221018) (generator pcbnew)', '(layer "F.Cu")',
     '(descr "Raspberry Pi Compute Module 4 on two Hirose DF40C-100DS-0.4V sockets, 1.5 mm high: nothing may be under it")', '(attr smd)',
     '(fp_text reference "REF**" (at 24 14) (layer "F.SilkS") (effects (font (size 1 1) (thickness 0.15))))', '(fp_text value "CM4_Module" (at 24 17) (layer "F.Fab") (effects (font (size 1 1) (thickness 0.15))))']
rect = lambda a, b, c, d, l, w: o.append(f'(fp_rect (start {a} {b}) (end {c} {d}) (stroke (width {w}) (type solid)) (fill none) (layer "{l}"))')
rect(-3.5, -3.5, 51.5, 36.5, 'F.Fab', .1); rect(-3.5, -3.5, 51.5, 36.5, 'F.CrtYd', .05); rect(-3.5, -3.5, 51.5, 36.5, 'F.SilkS', .12)
o.append('(fp_circle (center 32.6 -3) (end 32.8 -3) (stroke (width 0.2) (type solid)) (fill solid) (layer "F.SilkS"))')   # at pin 1
for x in (0, 48):
    for y in (0, 33): o.append(f'(pad "" np_thru_hole circle (at {x} {y}) (size 2.7 2.7) (drill 2.7) (layers "*.Cu" "*.Mask"))')
for n in range(1, 201):
    k = (n - 1) % 100; x = 31.3 - .4 * (k // 2); y = (-2 if n % 2 else 1.08) + (33.92 if n > 100 else 0)
    o.append(f'(pad "{n}" smd rect (at {x:.2f} {y:.2f}) (size 0.2 0.7) (layers "F.Cu" "F.Paste" "F.Mask"))')
open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'own.pretty', 'CM4_Module.kicad_mod'), 'w').write('\n'.join(o) + '\n)\n')
