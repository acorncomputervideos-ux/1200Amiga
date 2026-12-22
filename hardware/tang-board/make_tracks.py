#!/usr/bin/env python3
"""Draws the tracks: tracks.txt, which make_board.py puts on the board.

  make_tracks.py hand      pairs of HDMI and USB, wide copper and planes only
  make_tracks.py keep      the same, with the autorouter's lines of last time
  make_tracks.py rough     two passes of the autorouter, as a start
  make_tracks.py more      the autorouter goes on from there
  make_tracks.py           the same, and the rest by the autorouter Freerouting
                           (set ROUTER to its command, for example "java -jar freerouting.jar")

Coordinates as in make_board.py, seen from above: x from the left end, y from the front
edge of the left part. Layers: parts and fast pairs on top, then ground, then 5 V (3.3 V around
the hub, ground above the crossing of the HDMI lanes), other lines at the bottom."""
import math, os, shlex, subprocess, sys, tempfile, uuid
import pcbnew
HERE = os.path.dirname(os.path.abspath(__file__)); O = 60; T = []; PCB = f'{HERE}/tang-board.kicad_pcb'
uid = lambda *a: uuid.uuid5(uuid.NAMESPACE_URL, 'thea1200-tang/tracks/' + repr(a))
def pads():
    b = pcbnew.LoadBoard(PCB); r = {}
    for f in b.GetFootprints():
        for p in f.Pads(): r.setdefault(f'{f.GetReference()}.{p.GetNumber()}', (p.GetPosition().x / 1e6 - O, p.GetPosition().y / 1e6 - O, p.GetNetname()))
    return r
def seg(net, w, *pts, layer='F.Cu', lock=' locked'):
    for a, b in zip(pts, pts[1:]):
        if math.dist(a, b) > .001: T.append(f'(segment{lock} (start {a[0] + O:.4f} {a[1] + O:.4f}) (end {b[0] + O:.4f} {b[1] + O:.4f}) (width {w}) (layer "{layer}") (net @{net}@) (tstamp {uid(net, a, b, layer)}))')
def via(net, *pts, size=.45, drill=.2, lock=' locked'):
    for x, y in pts: T.append(f'(via{lock} (at {x + O:.4f} {y + O:.4f}) (size {size}) (drill {drill}) (layers "F.Cu" "B.Cu") (net @{net}@) (tstamp {uid(net, x, y)}))')
ZONES = []
def zone(net, layer, pts, prio=0, gap=.2, solid=False): ZONES.append((net, layer, pts, prio, gap, solid))

SKEW = {}
def pair(name, w, pitch, a, stub_a, mid, stub_b, b):
    """from pads a = (N, P) along the middle line to pads b; stub: where the line leaves the pad's axis,
    as ('x' or 'y', value)"""
    def off(s):                                      # the middle line, moved sideways by s, corners mitred
        r = []
        for i, p in enumerate(mid):
            d = [((q[0] - o[0]) / math.dist(o, q), (q[1] - o[1]) / math.dist(o, q)) for o, q in zip(mid[max(i - 1, 0):i + 1], mid[max(i - 1, 0) + 1:i + 2])]
            d = [d[0], d[-1]]; n = [(-v, u) for u, v in d]; k = 1 + d[0][0] * d[1][0] + d[0][1] * d[1][1]
            r.append((p[0] + s * (n[0][0] + n[1][0]) / k, p[1] + s * (n[0][1] + n[1][1]) / k))
        return r
    best = None
    for sign in (1, -1):                             # the side on which N lies, from its pad
        l = [off(sign * pitch / 2), off(-sign * pitch / 2)]
        k = sum(math.dist(PAD[p][:2], l[i][0]) for i, p in enumerate(a)); best = min(best or (9e9,), (k, l))
    L = []
    for i, s in enumerate('NP'):
        net = f'{name}_{s}'; p, q = PAD[a[i]], PAD[b[i]]; assert p[2] == q[2] == net, (net, p, q)
        on = lambda p, st: (st[1], p[1]) if st[0] == 'x' else (p[0], st[1])
        pts = [p[:2], on(p, stub_a)] + best[1][i] + [on(q, stub_b), q[:2]]
        seg(net, w, *pts); L.append(sum(map(math.dist, pts, pts[1:])))
    SKEW[name] = [L[0] + SKEW.get(name, (0, 0))[0], L[1] + SKEW.get(name, (0, 0))[1]]
def link(net, a, b, *pts, w=.15):                    # two pads joined by hand
    p, q = PAD[a], PAD[b]; assert p[2] == q[2] == net, (a, b, p, q); seg(net, w, p[:2], *pts, q[:2])
    if net[-2:] in ('_N', '_P') and net[:-2] in SKEW: SKEW[net[:-2]]['NP'.index(net[-1])] += sum(map(math.dist, [p[:2], *pts], [*pts, q[:2]]))

def hand():
    W, P = .15, .30                                  # 90 ohm over ground 0.1 mm below
    # --- HDMI, 100 ohm. Both sockets face outwards, so the pairs arrive in the opposite order: they dive below J6
    # (there is ground above them in the third layer) and come up again at the protection, in the order of the TV socket
    H = .12
    #        pads P, N    vias P, N                          lane  y: along, turn     protection
    for i, (n, pp, pn, vp, vn, xl, yl, yt, u, up, un) in enumerate((
            ('HDMI_D2', 3, 5, (56.6, 10.0), (57.05, 10.55), 62.77, 9.6, 29.0, 'U3', (1, 10), (2, 9)), ('HDMI_D1', 6, 8, (60.11, 10.62), (60.11, 11.15), 62.07, 10.6, 28.4, 'U3', (4, 7), (5, 6)),
            ('HDMI_D0', 9, 11, (56.4, 11.6), (56.95, 12.07), 61.37, 11.72, 27.8, 'U4', (1, 10), (2, 9)), ('HDMI_CK', 12, 14, (60.11, 12.28), (60.11, 12.84), 60.67, None, 27.2, 'U4', (4, 7), (5, 6)))):
        q, r = PAD[f'{u}.{up[0]}'], PAD[f'{u}.{un[0]}']; P2, N2 = (q[0], 46.75), (r[0], 46.0); xc = (q[0] + r[0]) / 2; y3 = 52.28 - .57 * i; jp, jn = PAD[f'J7.{3 * i + 1}'], PAD[f'J7.{3 * i + 3}']; L = []
        for s, v1, pad, v2, a, b, j, k in (('P', vp, PAD[f'J6.{pp}'], P2, up[0], up[1], jp, 1), ('N', vn, PAD[f'J6.{pn}'], N2, un[0], un[1], jn, -1)):
            net = f'{n}_{s}'; e = .15 * k; assert pad[2] == net == j[2] == PAD[f'{u}.{a}'][2], net
            left = v1[0] < pad[0]; x0 = pad[0] + (-.45 if left else .47); d = abs(v1[1] - pad[1]); top1 = [pad[:2], (x0, pad[1])] + ([(x0 + (-d if left else d), v1[1])] if d < abs(v1[0] - x0) else []) + [v1]
            t8 = e * .4142; dx = xl - xc
            if not yl: yl = v1[1] - 9            # CK: straight down from its vias
            dy = abs(v1[1] - (yl - e)); xs = v1[0] + dy
            v0 = (v1[0] + (.34 if s == 'P' else .19), v1[1]); low = ([v1, v0, (xl + e, v0[1] + abs(xl + e - v0[0]))] if n == 'HDMI_CK' else [v1] + ([(xs, yl - e)] if xs < xl + e - .3 else []) + [(xl + e - .25, yl - e), (xl + e, yl - e + .25)]) + [(xl + e, yt + t8), (xc + e, yt + t8 + dx), (xc + e, 45.6), (v2[0], 45.6 + abs(v2[0] - xc - e)), v2]
            a, b = PAD[f'{u}.{a}'], PAD[f'{u}.{b}']; top2 = [v2, a[:2], b[:2], (b[0], y3 + e - .3), (b[0] - .3, y3 + e), (j[0] + .1, y3 + e), (j[0], y3 + e + .1), j[:2]]
            seg(net, H, *top1); via(net, v1, size=.45 if left else .4); via(net, v2); seg(net, H, *low, layer='B.Cu'); seg(net, H, *top2); L.append(sum(sum(map(math.dist, l, l[1:])) for l in (top1, low, top2)))
        SKEW[n] = L[::-1]
    zone('GND', 'In2.Cu', [(55.7, 8.9), (63.6, 8.9), (63.6, 47.5), (54.2, 47.5), (54.2, 27.8), (55.7, 27.8)], 4)
    # --- USB: Pico to hub, on the outside of all the others
    pair('USB_UP', W, P, ('R14.2', 'R13.2'), ('x', 61.2), [(61.5, 17.8), (62.5, 17.8), (63.2, 18.5), (63.2, 19.7), (63.9, 20.4), (79.3, 20.4), (80.0, 21.1), (80.0, 23.0)], ('y', 23.5), ('J3.2', 'J3.3'))
    pair('USB_UP', W, P, ('J3.2', 'J3.3'), ('y', 26.5), [(80.0, 27.0), (80.0, 38.7), (80.7, 39.4), (107.45, 39.4), (108.2, 38.65), (108.2, 33.25), (108.95, 32.5), (115.2, 32.5)], ('x', 115.4), ('U6.58', 'U6.59'))
    # --- hub to the four sockets at the back
    for i, (pin, x0, y, turn) in {1: ((1, 2), 117.0, 40.15, -1), 2: ((3, 4), 118.0, 40.9, -1), 3: ((6, 7), 119.5, 41.65, -1), 4: ((8, 9), 120.5, 41.15, 1)}.items():
        u = f'U{12 + i}'; x = PAD[u + '.5'][0]; d = .7 * turn
        pair(f'USB{i}', W, P, [f'U6.{p}' for p in pin], ('y', 36.5), [(x0, 36.7), (x0, y - .7), (x0 + d, y), (x - d * .9, y), (x, y + .63), (x, 42.4)], ('y', 43.2), (u + '.6', u + '.4'))
        for s, k, j in (('N', '1', '2'), ('P', '3', '3')):
            link(f'USB{i}_{s}', f'{u}.{6 if s == "N" else 4}', f'{u}.{k}', w=W); p, q = PAD[f'{u}.{k}'], PAD[f'J{8 + i}.{j}']; link(f'USB{i}_{s}', f'{u}.{k}', f'J{8 + i}.{j}', (p[0], 47.3), (q[0], 47.3 + abs(p[0] - q[0])), w=W)
    # --- hub to the socket inside, and to the keyboard
    pair('USB5', W, P, ('U6.53', 'U6.54'), ('x', 115.4), [(115.2, 30.0), (108.2, 30.0), (107.5, 30.7), (107.5, 35.9), (106.8, 36.6), (105.95, 36.6)], ('x', 105.15), ('U17.6', 'U17.4'))
    link('USB5_N', 'U17.6', 'U17.1', w=W); link('USB5_P', 'U17.4', 'U17.3', w=W)
    p, q = PAD['U17.1'], PAD['J13.2']; link('USB5_N', 'U17.1', 'J13.2', (q[0] + 1.2, p[1]), (q[0], p[1] - 1.2), w=W)
    p, q = PAD['U17.3'], PAD['J13.3']; link('USB5_P', 'U17.3', 'J13.3', (q[0] + 1.5, p[1]), (q[0], p[1] - 1.5), w=W)
    pair('USB6', W, P, ('U6.11', 'U6.12'), ('y', 36.5), [(122.0, 36.7), (122.0, 36.9), (122.7, 37.6), (127.9, 37.6), (128.6, 36.9), (128.6, 32.6), (129.1, 32.1), (129.35, 32.1)], ('x', 130.15), ('U18.6', 'U18.4'))
    link('USB6_N', 'U18.6', 'U18.1', w=W); link('USB6_P', 'U18.4', 'U18.3', w=W)
    for s, k, j, g in (('N', '1', '3', -1), ('P', '3', '4', 1)):
        p, q = PAD[f'U18.{k}'], PAD[f'J14.{j}']; link(f'USB6_{s}', f'U18.{k}', f'J14.{j}', (133.7, p[1]), (133.7 + abs(p[1] - q[1]), q[1]), w=W)
    # --- supply: 5 V in, through the switch Q1, to the plane and from there to the modules
    zone('VBUS_IN', 'F.Cu', [(22.95, 52.45), (24.7, 52.45), (24.7, 50.9), (26.3, 50.9), (26.3, 52.65), (29.3, 52.65), (29.3, 51.5), (31.0, 51.5), (31.0, 53.3), (33.4, 53.3), (33.4, 56.2), (32.55, 56.2), (32.55, 54.75), (28.6, 54.75), (28.6, 56.2), (27.8, 56.2), (27.8, 54.75), (22.95, 54.75)], 5, .15, True)
    p, q, d, c = PAD['J1.A4'], PAD['J1.A9'], PAD['D1.1'], PAD['C1.1']; seg('VBUS_IN', .5, p[:2], (p[0], 53.9)); seg('VBUS_IN', .5, q[:2], (q[0], 53.9)); seg('VBUS_IN', 1, (q[0], 53.9), (23.9, 53.9)); seg('VBUS_IN', 1, d[:2], (d[0], 53.9)); seg('VBUS_IN', 1, c[:2], (c[0], 53.9)); seg('VBUS_IN', .4, PAD['Q1.1'][:2], PAD['Q1.3'][:2])
    zone('+5V', 'F.Cu', [(18.2, 51.55), (22.65, 51.55), (22.65, 55.25), (18.2, 55.25)], 5, .15, True)
    via('+5V', *[(x, 51.9 + .62 * i) for x in (18.6, 19.3) for i in range(5)], *[(20.0 + .65 * i, 54.85) for i in range(4)]); seg('+5V', 1, (19.3, 53.0), PAD['Q1.5'][:2])
    via('+5V', *[(36.55, y) for y in (51.2, 51.8, 52.4, 54.0, 54.6, 55.2)]); zone('+5V', 'F.Cu', [(36.1, 50.8), (38.35, 50.8), (38.35, 55.6), (36.1, 55.6)], 5, .15, True)
    for u, y in (('U5', 31.5), ('U19', 20.1)): p = PAD[u + '.1']; seg('+5V', .4, p[:2], (p[0], y)); via('+5V', (p[0], y), (p[0] - .6, y), size=.5, drill=.25); seg('+5V', .4, (p[0], y), (p[0] - .6, y))
    N = 'TANG_5V'; link(N, 'U5.6', 'C15.1', (11.5, 32.35), (11.5, 33.95), w=.4); link(N, 'U5.3', 'C15.1', (8.55, 34.6), (12.35, 34.6), w=.4); seg(N, .5, (8.55, 34.6), (5.7, 34.6), PAD['M1.R1'][:2]); seg(N, .3, PAD['C16.1'][:2], (7.0, 34.6))
    N = 'PICO_5V'; link(N, 'U19.6', 'C10.1', (51.9, 20.95), (51.9, 22.55), w=.4); seg(N, .4, PAD['U19.3'][:2], (49.05, 23.2), (52.75, 23.2), PAD['C10.1'][:2]); link(N, 'C10.1', 'M2.39', (54.59, 23.74), w=.5); seg(N, .3, PAD['C11.1'][:2], (47.4, 23.2), (49.05, 23.2))
    for i in range(1, 6):                            # from each switch to its socket, at the bottom
        u = PAD[f'U{6 + i}.1']; j = PAD[f'J{8 + i}.1']; c = PAD[f'C{31 + 3 * (i - 1)}.1']
        xs = [u[0], j[0], c[0]]; y0, y1 = min(u[1], j[1], c[1]), max(u[1], j[1], c[1])
        zone(f'USB{i}_5V', 'B.Cu', [(min(xs) - 1.3, y0 - .5), (max(xs) + 1.3, y0 - .5), (max(xs) + 1.3, y1 + 1.3), (min(xs) - 1.3, y1 + 1.3)], 5, .2)
    # --- ground at the protection of HDMI, next to the pins, and beside the places where the lanes change layer
    for u in ('U3', 'U4'):
        p, q = PAD[u + '.3'], PAD[u + '.8']; link('GND', u + '.3', u + '.8', w=.2); seg('GND', .2, p[:2], (p[0], 47.2)); via('GND', (p[0], 47.2))
    via('GND', (62.1, 46.3), (55.65, 46.6), (58.85, 46.4))
    # all grounds of the micro socket: a comb between its two rows of pins, from shell to shell (0.1 mm wide and apart, see
    # tang-board.kicad_dru). Nothing may run below its body, so the vias stand in the strip beside the pins
    seg('GND', .1, (58.6, 9.7), (58.6, 13.9)); seg('GND', .2, (58.6, 9.6), (58.95, 9.6)); seg('GND', .2, (58.6, 14.0), (58.95, 14.0))
    seg('GND', .1, (58.6, 9.6), (58.6, 9.7)); seg('GND', .1, (58.6, 13.9), (58.6, 14.0))
    for k in (4, 7, 10, 13, 16): p = PAD[f'J6.{k}']; seg('GND', .1, p[:2], (58.6, p[1]))
    p = PAD['J6.18']; seg('HDMI_SDA', .12, p[:2], (59.75, p[1]), (60.11, 13.4)); via('HDMI_SDA', (60.11, 13.4), size=.4)
    for k, pts in ((15, [(56.5, 12.8)]), (17, [(57.15, 13.2), (57.05, 13.3)]), (19, [(57.55, 13.6), (57.05, 14.1)])): p = PAD[f'J6.{k}']; seg(p[2], .15, p[:2], *pts); via(p[2], pts[-1])
    # --- supply pins of the hub between the pairs
    for pin, c in ((5, 'C18'), (10, 'C19')):
        p, q, g = PAD[f'U6.{pin}'], PAD[c + '.1'], PAD[c + '.2']; seg('+3V3_HUB', .2, p[:2], q[:2]); via('+3V3_HUB', (p[0], 36.8)); seg('GND', .2, g[:2], (g[0], 39.2)); via('GND', (g[0], 39.2))
    for pin in (44, 46): p = PAD[f'U6.{pin}']; seg('+3V3_HUB', .2, p[:2], (p[0], 26.25)); via('+3V3_HUB', (p[0], 26.25))
    p, g = PAD['C21.1'], PAD['C21.2']; seg('+3V3_HUB', .2, p[:2], (p[0], 22.45)); via('+3V3_HUB', (p[0], 22.45)); seg('GND', .2, g[:2], (116.6, g[1])); via('GND', (116.6, g[1])); p = PAD['U6.43']; seg(p[2], .15, p[:2], (p[0], 25.8)); via(p[2], (p[0], 25.8))
    for pin, x in {30: 0, 29: 1, 28: 0, 27: 1, 26: 0, 23: 0, 22: 1, 21: 0, 20: 1}.items(): p = PAD[f'U6.{pin}']; q = (125.75 + .6 * x, p[1]); seg(p[2], .15, p[:2], q); pin in (29, 30) or via(p[2], q)
    p, c = PAD['U6.25'], PAD['C26.1']; link('HUB_1V8', 'U6.25', 'C26.1', (126.3, p[1]), w=.2); link('+3V3_HUB', 'U6.24', 'C20.1', (126.3, PAD['U6.24'][1]), w=.2)
    link('P7_OFF', 'U6.55', 'R16.2', (112.46, 30.75)); seg('P7_OFF', .15, (115.8, 30.75), (115.8, 31.25))
    for x, y in ((132.2, 22.5), (132.2, 23.3), (135.1, 22.4), (135.1, 23.3)): seg('+3V3_HUB', .5, (133.65, y), (x, y)); via('+3V3_HUB', (x, y), size=.5, drill=.25)
    for x in (126.9, 127.8): seg('+5V', .5, (x, 25.6), (x, 26.45)); via('+5V', (x, 26.45), size=.5, drill=.25)
    link('+3V3_HUB', 'U6.52', 'C22.1', (115.0, 29.25), w=.2); via('+3V3_HUB', (115.0, 29.25)); link('+3V3_HUB', 'U6.57', 'C23.1', (115.05, 31.75), w=.2); via('+3V3_HUB', (115.05, 31.75))
    p = PAD['C46.2']; seg('GND', .3, p[:2], (p[0], 40.5)); via('GND', (p[0], 40.5))
    for u, x in (('U7', 1.14), ('U8', 1.14), ('U9', 1.14), ('U10', 1.14), ('U11', -1.14)): p = PAD[u + '.2']; seg('GND', .2, p[:2], (p[0] + x, p[1])); via('GND', (p[0] + x, p[1]))
    for c, x in (('C45.2', 129.1), ('C47.2', 132.75)): p = PAD[c]; seg('GND', .2, p[:2], (x, p[1])); via('GND', (x, p[1]))
    p = PAD['U12.2']; seg('GND', .2, p[:2], (129.4, p[1])); via('GND', (129.4, p[1]))
    for pin, q, pts in ((48, 'RN1.8', [(116.75, 26.3), (115.75, 25.3)]), (49, 'RN1.7', [(115.65, 27.75), (115.25, 27.35)]), (50, 'RN1.6', [(115.6, 28.25), (115.3, 27.95), (115.0, 27.95), (114.75, 27.7)]), (51, 'RN1.5', [(115.6, 28.75), (115.15, 28.3), (114.5, 28.3), (114.25, 28.05)]),
                        (47, 'RN2.5', [(117.25, 25.5), (117.95, 24.8)]), (45, 'RN2.6', [(118.25, 25.9), (118.8, 25.35), (119.1, 25.35), (119.3, 25.15)]), (42, 'RN2.7', [(119.75, 25.6), (119.8, 25.55)]), (41, 'RN2.8', [(120.25, 25.6), (120.3, 25.55)]),
                        (40, 'RN3.5', [(120.75, 26.0), (121.15, 25.6), (122.9, 25.6), (123.25, 25.25)]), (34, 'RN3.6', []), (33, 'RN3.7', []), (31, 'RN3.8', [(125.35, 28.25), (125.6, 28.0), (125.6, 25.9), (124.75, 25.05)]), (17, 'RN4.7', [(125.6, 35.25), (125.9, 35.55)]), (15, 'RN4.8', [(123.75, 36.6), (124.0, 36.85), (125.7, 36.85), (126.5, 36.05)])): link(PAD[q][2], f'U6.{pin}', q, *pts)
    for pin, x in ((39, 121.2), (38, 121.85), (35, 123.2)): p = PAD[f'U6.{pin}']; seg(p[2], .15, p[:2], (p[0], 26.4), (x, 26.2)); via(p[2], (x, 26.2))
    for q in ('RN4.1', 'RN4.2'): p = PAD[q]; seg('GND', .2, p[:2], (127.95, 35.8))
    via('GND', (127.95, 35.8))
    seg('GND', .3, (26.25, 55.55), PAD['J1.A1'][:2]); seg('GND', .5, (26.25, 56.12), (26.25, 60.3))         # the legs of the USB-C socket: too little room for the plane to reach the upper one
    p = PAD['J7.17']; seg('GND', .2, p[:2], (p[0], 55.0)); via('GND', (p[0], 55.0))
    # --- planes
    edge = board_edge()
    zone('GND', 'In1.Cu', edge, 0); zone('+5V', 'In2.Cu', edge, 0); zone('GND', 'F.Cu', edge, 0); zone('GND', 'B.Cu', edge, 0)
    zone('+3V3_HUB', 'In2.Cu', [(109.2, 22.0), (137.4, 22.0), (137.4, 24.2), (126.0, 24.2), (126.0, 28.0), (127.4, 28.0), (127.4, 33.2), (126.0, 33.2), (126.0, 38.7), (109.2, 38.7)], 3)

def board_edge():
    b = pcbnew.LoadBoard(PCB); s = pcbnew.SHAPE_POLY_SET(); b.GetBoardPolygonOutlines(s); s.Deflate(300000, pcbnew.CORNER_STRATEGY_ROUND_ALL_CORNERS, 5000)
    c = s.Outline(0); return [(c.CPoint(i).x / 1e6 - O, c.CPoint(i).y / 1e6 - O) for i in range(c.PointCount())]
def write(fills={}, zones=ZONES):
    r = list(T)
    for k, (net, layer, pts, prio, gap, solid) in enumerate(zones):
        poly = lambda l: '(pts ' + ' '.join(f'(xy {x + O:.4f} {y + O:.4f})' for x, y in l) + ')'
        r.append(f'(zone (net @{net}@) (net_name @@) (layer "{layer}") (tstamp {uid("zone", k)}) (hatch edge 0.5) (priority {prio}) (connect_pads{" yes" if solid else ""} (clearance {gap})) (min_thickness 0.15) (filled_areas_thickness no) (fill yes (thermal_gap 0.2) (thermal_bridge_width 0.25)) (polygon {poly(pts)})'
                 + ''.join(f' (filled_polygon (layer "{layer}") {poly(f)})' for f in fills.get(k, [])) + ')')
    open(f'{HERE}/tracks.txt', 'w').write('\n'.join(r) + '\n'); subprocess.run([sys.executable, f'{HERE}/make_board.py'], check=True, stdout=subprocess.DEVNULL)
def fill():
    write(); b = pcbnew.LoadBoard(PCB); pcbnew.ZONE_FILLER(b).Fill(b.Zones()); r = {}
    ids = {str(uid('zone', k)): k for k in range(len(ZONES))}
    for z in b.Zones():
        k = ids[z.m_Uuid.AsString()]; s = z.GetFilledPolysList(z.GetLayer()).CloneDropTriangulation(); s.Fracture()
        r[k] = [[(c.CPoint(i).x / 1e6 - O, c.CPoint(i).y / 1e6 - O) for i in range(c.PointCount())] for c in (s.Outline(j) for j in range(s.OutlineCount()))]
    write(r)
def stitch():
    """vias that join the ground at top and bottom to the plane: one for every piece, and one every 4 mm"""
    write(); b = pcbnew.LoadBoard(PCB); pcbnew.ZONE_FILLER(b).Fill(b.Zones()); mm = pcbnew.FromMM; new = []
    items = [(i, l) for l in (pcbnew.F_Cu, pcbnew.B_Cu) for i in list(b.GetTracks()) + list(b.GetPads()) if i.IsOnLayer(l) or (i.Type() == pcbnew.PCB_PAD_T and i.GetDrillSizeX())]
    other = [z for z in b.Zones() if z.GetNetname() not in ('GND',) and z.GetLayer() in (pcbnew.F_Cu, pcbnew.B_Cu)]
    keep = [z for f in b.GetFootprints() for z in f.Zones()]; own = [p for p in b.GetPads() if p.GetNetname() == 'GND' and p.GetDrillSizeX()] + [v for v in b.GetTracks() if v.Type() == pcbnew.PCB_VIA_T and v.GetNetname() == 'GND']
    rim = pcbnew.SHAPE_POLY_SET(); b.GetBoardPolygonOutlines(rim); rim.Deflate(mm(.5), pcbnew.CORNER_STRATEGY_ROUND_ALL_CORNERS, 5000)
    def free(x, y):
        v = pcbnew.VECTOR2I(mm(x + O), mm(y + O)); c = pcbnew.SHAPE_CIRCLE(v, mm(.225))
        if not rim.Contains(v) or any(math.dist((x, y), q) < .5 for q in new) or any(z.Outline().Collide(v, mm(.45)) for z in other) or any(z.Outline().Collide(v, mm(.3)) for z in keep): return False
        for i, l in items:
            if i.GetBoundingBox().Distance(v) > mm(.6) if hasattr(i.GetBoundingBox(), 'Distance') else False: continue
            same = i.GetNetname() == 'GND'
            if same and i.Type() == pcbnew.PCB_TRACE_T: continue
            if i.GetEffectiveShape(l).Collide(c, mm(.05 if same else .16)): return False
            if i.Type() == pcbnew.PCB_PAD_T and i.GetDrillSizeX() and i.GetEffectiveHoleShape().Collide(c, mm(.27)): return False
        return True
    for l in (pcbnew.F_Cu, pcbnew.B_Cu):
        for z in b.Zones():
            if z.GetNetname() != 'GND' or z.GetLayer() != l: continue
            s = z.GetFilledPolysList(l)
            for j in range(s.OutlineCount()):
                o = pcbnew.SHAPE_POLY_SET(s.Outline(j)); o.ClearArcs()
                for h in range(s.HoleCount(j)): o.AddHole(s.Hole(j, h), 0)
                x0, y0, x1, y1 = [v / 1e6 - O for v in (o.BBox().GetLeft(), o.BBox().GetTop(), o.BBox().GetRight(), o.BBox().GetBottom())]
                inside = lambda x, y: o.Contains(pcbnew.VECTOR2I(mm(x + O), mm(y + O)), -1, -mm(.05))
                has = any(o.Contains(p.GetPosition(), -1, mm(.3)) for p in own) or any(inside(*q) for q in new); big = (x1 - x0) * (y1 - y0) > 30
                step = .2 if not has and not big else .4; n, m = int((x1 - x0) / step), int((y1 - y0) / step)
                for x, y in ((x0 + step * i, y0 + step * k) for i in range(1, n + 1) for k in range(1, m + 1)):
                    if has and not big: break
                    if any(math.dist((x, y), q) < 4 for q in new) and has: continue
                    if inside(x, y) and free(x, y): new.append((round(x, 3), round(y, 3))); has = True
    via('GND', *new); print(len(new), 'vias for ground')
def route():
    """the other lines"""
    d = tempfile.mkdtemp(); write(); b = pcbnew.LoadBoard(PCB); old = {t.m_Uuid.AsString() for t in b.GetTracks()}
    pcbnew.ExportSpecctraDSN(b, f'{d}/b.dsn'); subprocess.run(shlex.split(os.environ['ROUTER']) + ['-de', f'{d}/b.dsn', '-do', f'{d}/b.ses', '-mp', os.environ.get('PASSES', '30')], check=True)
    pcbnew.ImportSpecctraSES(b, f'{d}/b.ses'); T[:] = [l for l in T if ' locked' in l]
    for t in b.GetTracks():
        n = t.GetNetname(); p = lambda v: (round(v.x / 1e6 - O, 4), round(v.y / 1e6 - O, 4))
        if t.IsLocked(): continue
        if t.Type() == pcbnew.PCB_VIA_T: via(n, p(t.GetPosition()), size=t.GetWidth(pcbnew.F_Cu) / 1e6, drill=t.GetDrillValue() / 1e6, lock='')
        else: seg(n, t.GetWidth() / 1e6, p(t.GetStart()), p(t.GetEnd()), layer=b.GetLayerName(t.GetLayer()), lock='')

def trim():
    """loose ends of the autorouter's lines go, if nothing hangs on them"""
    key = lambda l: l.split('(tstamp ')[1][:36]; gone = 0
    area = {z[0] for z in ZONES}                    # these end in copper areas, which are not filled yet
    def look():
        write(); b = pcbnew.LoadBoard(PCB); b.BuildConnectivity(); c = b.GetConnectivity()
        return c.GetUnconnectedCount(False), {t.m_Uuid.AsString() for t in b.GetTracks() if not t.IsLocked() and t.GetNetname() not in area and c.TestTrackEndpointDangling(t, False)}
    n, loose = look(); tried = set()
    while loose - tried and len(tried) < 25:
        k = min(loose - tried); tried.add(k); old = T[:]; T[:] = [l for l in T if key(l) != k]; m, now = look()
        if m > n: T[:] = old
        else: loose = now; gone += 1
    print('trim:', gone, 'loose pieces')
def finish():
    """what the autorouter left open: the cheapest way on a grid of 0.1 mm, which may push the autorouter's
    lines aside (they are then drawn again), but never a pair, a pad or anything else drawn by hand"""
    import heapq, itertools, cv2, numpy as np
    G = 10; NX, NY = 1414, 616; LAY = (pcbnew.F_Cu, pcbnew.B_Cu); PLANES = {'GND', '+5V', '+3V3_HUB', 'VBUS_IN'}
    past = np.zeros((2, NY, NX), np.float32); power = ('USB1_5V', 'USB2_5V', 'USB3_5V', 'USB4_5V', 'USB5_5V', 'USB6_5V', 'TANG_5V', 'PICO_5V', 'LED_COM', 'LED_SUP')
    def mask(items, l, grow):
        m = np.zeros((NY, NX), np.uint8)
        for i in items:
            s = pcbnew.SHAPE_POLY_SET()
            if l is None: h = i.GetEffectiveHoleShape(); a, c = h.GetSeg().A, h.GetSeg().B; w = h.GetWidth() / 2e6 + grow; cv2.line(m, *[tuple(int(((v[k] / 1e6 - O) * G) * 16) for k in (0, 1)) for v in (a, c)], 1, max(1, round(2 * w * G)), shift=4); continue
            (i.Outline().CloneDropTriangulation() if 0 else i).TransformShapeToPolygon(s, l, int(grow * 1e6), 5000, pcbnew.ERROR_OUTSIDE)
            for j in range(s.OutlineCount()):
                q = s.Outline(j); cv2.fillPoly(m, [np.array([((q.CPoint(k).x / 1e6 - O) * G * 16, (q.CPoint(k).y / 1e6 - O) * G * 16) for k in range(q.PointCount())]).round().astype(np.int32)], 1, shift=4)
        return m.astype(bool)
    write(); b = pcbnew.LoadBoard(PCB); tracks = list(b.GetTracks()); bad = set()     # lines of last time that now touch something drawn by hand
    for t in tracks:
        if not t.IsLocked() and any(t.IsOnLayer(l) and i.IsOnLayer(l) and i.GetNetname() != t.GetNetname() and i.GetEffectiveShape(l).Collide(t.GetEffectiveShape(l), 148000) for i in tracks + list(b.GetPads()) if i.Type() == pcbnew.PCB_PAD_T or i.IsLocked() for l in LAY): bad.add(t.m_Uuid.AsString())
    T[:] = [l for l in T if l.split('(tstamp ')[1][:36] not in bad]
    skip = set()
    for turn in range(40):
        write(); b = pcbnew.LoadBoard(PCB); tracks = list(b.GetTracks()); pads = list(b.GetPads()); rim = np.zeros((NY, NX), np.uint8)
        cv2.fillPoly(rim, [np.array([(x * G, y * G) for x, y in board_edge()]).round().astype(np.int32)], 1); rim = cv2.erode(rim, np.ones((5, 5), np.uint8)) == 0
        todo = None
        for net in sorted({p.GetNetname() for p in pads}):
            its = [i for i in pads + tracks if i.GetNetname() == net]
            if net in ('GND', 'VBUS_IN') or net in skip or not net or len([i for i in its if i.Type() == pcbnew.PCB_PAD_T]) < 2: continue
            par = list(range(len(its)))
            def root(i):
                while par[i] != i: i = par[i]
                return i
            for (i, a), (j, c) in itertools.combinations(enumerate(its), 2):
                if any(a.IsOnLayer(l) and c.IsOnLayer(l) and a.GetEffectiveShape(l).Collide(c.GetEffectiveShape(l), 0) for l in LAY): par[root(i)] = root(j)
            if net in PLANES:                                # what reaches the plane with a hole is joined
                isle = pcbnew.SHAPE_POLY_SET(); isle.NewOutline()
                for x, y in next(z[2] for z in ZONES if z[0] == '+3V3_HUB'): isle.Append(pcbnew.FromMM(x + O), pcbnew.FromMM(y + O))
                k = [i for i, a in enumerate(its) if (a.Type() == pcbnew.PCB_VIA_T or a.Type() == pcbnew.PCB_PAD_T and a.GetDrillSizeX()) and isle.Contains(a.GetPosition()) == (net == '+3V3_HUB')]
                for i in k[1:]: par[root(i)] = root(k[0])
            groups = {root(i) for i in range(len(its))}
            if len(groups) > 1: todo = (net, its, [root(i) for i in range(len(its))]); break
        if not todo: print('finish:', turn, 'changes, no way for:', ', '.join(skip) or 'none'); return
        net, its, roots = todo; w = .3 if net in power else .15; h = w / 2 + .16; v = .225 + .16
        hard = [i for i in pads + tracks if i.GetNetname() != net and (i.Type() == pcbnew.PCB_PAD_T or i.IsLocked() or i.GetNetname() in PLANES)]; soft = [t for t in tracks if t.GetNetname() != net and not t.IsLocked() and t.GetNetname() not in PLANES]
        on = lambda s, l: [i for i in s if i.IsOnLayer(l)]; holes = [p for p in pads if p.GetDrillSizeX()]
        block = np.stack([mask(on(hard, l), l, h) | mask(holes if net == '' else [p for p in holes if p.GetNetname() != net], None, w / 2 + .26) | rim for l in LAY]); push = np.stack([mask(on(soft, l), l, h) for l in LAY])
        for f in b.GetFootprints():
            for z in f.Zones(): q = z.GetBoundingBox(); block[0][int((q.GetTop() / 1e6 - O - w / 2) * G):int((q.GetBottom() / 1e6 - O + w / 2) * G) + 2, int((q.GetLeft() / 1e6 - O - w / 2) * G):int((q.GetRight() / 1e6 - O + w / 2) * G) + 2] = True
        vb = np.logical_or(*[mask(on(hard, l), l, v) for l in LAY]) | rim | mask([p for p in pads if p.GetNetname() == net], pcbnew.F_Cu, .26) | mask(holes, None, .225 + .27); vp = np.logical_or(*[mask(on(soft, l), l, v) for l in LAY])
        area = np.zeros((2, NY, NX), np.float32)
        for z in ZONES:
            if z[1] in ('F.Cu', 'B.Cu') and z[0] not in (net, 'GND'): m = np.zeros((NY, NX), np.uint8); cv2.fillPoly(m, [np.array([(x * G, y * G) for x, y in z[2]]).round().astype(np.int32)], 1); area[('F.Cu', 'B.Cu').index(z[1])] += 6 * m
        cost = 1 + 25 * push + past + area; vcost = 12 + 60 * vp
        a = roots[0]; src = np.stack([mask(on([i for i, q in zip(its, roots) if q == a], l), l, -.05) for l in LAY]); dst = np.stack([mask(on([i for i, q in zip(its, roots) if q != a], l), l, -.05) for l in LAY])
        block &= ~(src | dst); D = {}; prev = {}; heap = []
        ty, tx = np.nonzero(dst.any(0)); bx = (tx.min(), tx.max(), ty.min(), ty.max()); est = lambda x, y: max(bx[0] - x, x - bx[1], bx[2] - y, y - bx[3], 0)
        for l, y, x in zip(*np.nonzero(src)): n = (int(l), int(y), int(x)); D[n] = 0; heap.append((est(x, y), 0, n))
        heapq.heapify(heap); end = None
        while heap:
            _, d, n = heapq.heappop(heap)
            if d > D[n]: continue
            l, y, x = n
            if dst[n]: end = n; break
            for dy, dx, k in ((0, 1, 1), (1, 0, 1), (0, -1, 1), (-1, 0, 1), (1, 1, 1.415), (1, -1, 1.415), (-1, 1, 1.415), (-1, -1, 1.415)):
                m = (l, y + dy, x + dx)
                if not (0 <= m[1] < NY and 0 <= m[2] < NX) or block[m]: continue
                e = d + k * float(cost[m])
                if e < D.get(m, 9e9) - 1e-6: D[m] = e; prev[m] = n; heapq.heappush(heap, (e + est(m[2], m[1]), e, m))
            m = (1 - l, y, x)
            if not vb[y, x] and not block[m]:
                e = d + float(vcost[y, x])
                if e < D.get(m, 9e9) - 1e-6: D[m] = e; prev[m] = n; heapq.heappush(heap, (e + est(x, y), e, m))
        if end is None: skip.add(net); continue
        path = [end]
        while path[-1] in prev: path.append(prev[path[-1]])
        new = len(T); run = [path[0]]; f = lambda n: (n[2] / G, n[1] / G); name = ('F.Cu', 'B.Cu')
        for n in path[1:]:
            if n[0] != run[-1][0]: seg(net, w, f(run[0]), f(run[-1]), layer=name[run[-1][0]], lock=''); via(net, f(n), lock=''); run = [n]; continue
            if len(run) > 1 and (n[1] - run[-1][1], n[2] - run[-1][2]) != (run[1][1] - run[0][1], run[1][2] - run[0][2]): seg(net, w, f(run[0]), f(run[-1]), layer=name[n[0]], lock=''); run = [run[-1]]
            run.append(n)
        if len(run) > 1: seg(net, w, f(run[0]), f(run[-1]), layer=name[run[-1][0]], lock='')
        hit = set()                                      # lines in the way go, and are drawn again in a later turn
        for t in soft:
            isv = t.Type() == pcbnew.PCB_VIA_T
            for l in LAY:
                if t.IsOnLayer(l) and any(n[0] == l // 2 and 0 for n in ()): pass
            m = [mask([t], l, h) if t.IsOnLayer(l) else None for l in LAY]; mv = mask([t], t.GetLayer() if not isv else LAY[0], v)
            if any(m[n[0]] is not None and m[n[0]][n[1], n[2]] for n in path) or any(p[0] != q[0] and mv[p[1], p[2]] for p, q in zip(path, path[1:])): hit.add(t.m_Uuid.AsString())
        for n in path: past[n[0], max(n[1] - 2, 0):n[1] + 3, max(n[2] - 2, 0):n[2] + 3] += 4
        T[:] = [l for l in T if l.split('(tstamp ')[1][:36] not in hit]; print('finish:', net, len(path) / G, 'mm,', len(hit), 'pieces pushed aside', flush=True)

if __name__ == '__main__':
    only = 'hand' in sys.argv; kept = [l for l in open(f'{HERE}/tracks.txt').read().split('\n') if l.startswith(('(segment (', '(via ('))] if {'keep', 'more'} & set(sys.argv) else []
    if os.path.exists(f'{HERE}/tracks.txt'): os.remove(f'{HERE}/tracks.txt')
    subprocess.run([sys.executable, f'{HERE}/make_board.py'], check=True, stdout=subprocess.DEVNULL); PAD = pads(); hand()
    T.extend(kept)
    if 'keep' in sys.argv: pass
    elif not only: route()
    if not {'rough', 'hand'} & set(sys.argv): finish(); trim()
    stitch(); fill()
    for n, (a, b) in SKEW.items(): print(f'{n:8} {a:6.1f} {b:6.1f} mm, difference {abs(a - b):.2f}')
