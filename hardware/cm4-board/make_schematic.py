#!/usr/bin/env python3
"""Draws the circuit of the CM4 board for the THEA1200 case as a KiCad project.

  make_schematic.py [folder with KiCad 7's symbol libraries]

Writes *.kicad_sch and cm4-board.kicad_pro next to itself. The parts and nets
are the lists below. Once somebody edits the drawing in KiCad, that is the
original and this script has done its work.

SPDX-License-Identifier: MIT
"""
import json, os, re, sys, uuid

HERE = os.path.dirname(os.path.abspath(__file__))
LIBS = sys.argv[1] if len(sys.argv) > 1 else '/usr/share/kicad/symbols'
NAME = 'cm4-board'
uid = lambda *a: str(uuid.uuid5(uuid.UUID('6f1d3c52-0000-4000-8000-000000001200'), '/'.join(map(str, a))))
ROOT = uid('root')

# ---- symbols: from KiCad's libraries, and three of our own -------------------

def block(t, i):
    d = q = 0
    for j in range(i, len(t)):
        c = t[j]
        if c == '"' and t[j - 1] != '\\': q ^= 1
        if q: continue
        d += (c == '(') - (c == ')')
        if d == 0: return t[i:j + 1]
def pins_of(s):
    r = []
    for m in re.finditer(r'\(pin (\w+) \w+', s):
        b = block(s, m.start())
        x, y, a = re.search(r'\(at ([-\d.]+) ([-\d.]+) ([-\d.]+)\)', b).groups()
        r.append((re.search(r'\(number "([^"]*)"', b)[1], float(x), float(y), int(float(a)), m[1], re.search(r'\(name "([^"]*)"', b)[1]))
    return r
SYM = {}
def lib(name):
    """'Device:R' -> (text for the file, pins, positions of reference and value)"""
    if name in SYM: return SYM[name]
    l, n = name.split(':')
    if l == 'own': s = own(n)
    else:
        t = open(f'{LIBS}/{l}.kicad_sym').read()
        s = block(t, t.index(f'(symbol "{n}"'))
        m = re.search(r'\(extends "([^"]+)"\)', s)
        if m:                                       # a variant: the parent with this one's properties
            p = block(t, t.index(f'(symbol "{m[1]}"'))
            for q in re.finditer(r'\(property "([^"]+)"', s):
                new = block(s, q.start()); i = p.find(f'(property "{q[1]}"')
                if i >= 0: p = p.replace(block(p, i), new)
            s = p.replace(f'"{m[1]}_', f'"{n}_').replace(f'(symbol "{m[1]}"', f'(symbol "{n}"')
    s = s.replace(f'(symbol "{n}"', f'(symbol "{name}"', 1)
    at = {k: re.search(r'\(at ([-\d.]+) ([-\d.]+) ([-\d.]+)\)', block(s, s.index(f'(property "{k}"'))).groups() for k in ('Reference', 'Value')}
    just = {k: (re.search(r'\(justify (\w+)', block(s, s.index(f'(property "{k}"'))) or [0, ''])[1] for k in at}
    if name == 'Device:R': at, just = {'Reference': ('2.54', '1.27', '0'), 'Value': ('2.54', '-1.27', '0')}, {'Reference': 'left', 'Value': 'left'}
    units = {1: pins_of(s)}
    if name == 'own:CM4_Lite': units = {u: pins_of(block(s, s.index(f'(symbol "CM4_Lite_{u}_1"'))) for u in (1, 2)}
    SYM[name] = (s, units, at, just)
    return SYM[name]

def ic(name, ref, left, right, width, bottom=(), hidden=(), unit=1):
    """A box. left, right: (number, name, type) or None for a gap; hidden: more numbers in bottom's place"""
    h = max(len(left), len(right)) * 2.54 / 2 + 1.27
    h = round(h / 2.54 + .49) * 2.54
    w = width / 2
    out = [f'(symbol "{name}" (in_bom yes) (on_board yes)',
           f'(property "Reference" "{ref}" (at {-w} {h + 1.27} 0) (effects (font (size 1.27 1.27)) (justify left)))',
           f'(property "Value" "{name}" (at {-w} {-h - 1.9} 0) (effects (font (size 1.27 1.27)) (justify left)))',
           '(property "Footprint" "" (at 0 0 0) (effects (font (size 1.27 1.27)) hide))', '(property "Datasheet" "" (at 0 0 0) (effects (font (size 1.27 1.27)) hide))',
           f'(symbol "{name}_{unit}_1" (rectangle (start {-w} {h}) (end {w} {-h}) (stroke (width 0.254) (type default)) (fill (type background)))']
    def pin(n, nm, ty, x, y, a, hide=''):
        out.append(f'(pin {ty} line (at {x} {y} {a}) (length 2.54){hide} (name "{nm}" (effects (font (size 1.27 1.27)))) (number "{n}" (effects (font (size 1.27 1.27)))))')
    for side, x, a in ((left, -w - 2.54, 0), (right, w + 2.54, 180)):
        for i, p in enumerate(side):
            if p: pin(*p, x, round(h - 2.54 * (i + 1), 2), a)
    for i, p in enumerate(bottom): pin(*p, 0, -h - 2.54, 90)
    for n in hidden: pin(n, bottom[0][1], 'passive', 0, -h - 2.54, 90, ' hide')
    return '\n'.join(out) + '))'

CM4 = dict(l.split(' ', 1) for l in open(f'{HERE}/cm4_pins.txt').read().splitlines() if l[0] != '#')
CM4_GND = [n for n, s in CM4.items() if s == 'GND']
CM4_L = [77, 79, 81, 83, 85, 87, 0, 84, 86, 78, 0, 99, 92, 93, 100, 0, 57, 62, 63, 67, 69, 61, 75]
CM4_R = [170, 172, 176, 178, 182, 184, 188, 190, 200, 199, 151, 153, 0, 105, 103, 101, 0, 55, 51, 50, 48, 46, 47, 45, 41]
def own(n):
    if n == 'CM4_Lite':                             # one part, two halves: used pins, and the rest
        ty = {77: 'power_in', 84: 'power_out', 78: 'power_in'}
        for p in (79, 81, 83, 85, 87): ty[p] = 'power_in'
        f = lambda l: [(p, CM4[str(p)], ty.get(p, 'passive')) if p else None for p in l]
        a = ic(n, 'M', f(CM4_L), f(CM4_R), 45.72, [(CM4_GND[0], 'GND', 'power_in')], CM4_GND[1:])
        rest = [p for p in CM4 if int(p) not in CM4_L + CM4_R and p not in CM4_GND]
        k = (len(rest) + 1) // 2
        f = lambda l: [(p, CM4[p], 'passive') for p in l]
        b = ic(n, 'M', f(rest[:k]), f(rest[k:]), 45.72, unit=2)
        return a[:-1] + '\n' + block(b, b.index(f'(symbol "{n}_2_1"')) + ')'
    if n == 'LTC2954-2':
        return ic(n, 'U', [(1, 'VIN', 'power_in'), None, (2, '~{PB}', 'input'), None, (8, '~{KILL}', 'input')],
                  [(6, '~{EN}', 'open_collector'), None, (5, '~{INT}', 'open_collector'), None, (3, 'ONT', 'passive'), (7, 'PDT', 'passive')], 20.32, [(4, 'GND', 'power_in')])
    if n == 'USB2517':
        L = [(5, 'VDDA33', 'power_in'), (10, 'VDDA33', 'power_in'), (52, 'VDDA33', 'power_in'), (57, 'VDDA33', 'power_in'), (64, 'VDD33PLL', 'power_in'),
             (46, 'VDD33', 'power_in'), (24, 'VDD33CR', 'power_in'), (62, 'VDD18PLL', 'passive'), (25, 'VDD18', 'passive'), None,
             (59, 'USBUP_DP', 'bidirectional'), (58, 'USBUP_DM', 'bidirectional'), (44, 'VBUS_DET', 'input'), (43, 'RESET_N', 'input'), None,
             (61, 'XTAL1/CLKIN', 'passive'), (60, 'XTAL2', 'passive'), (63, 'RBIAS', 'passive'), (19, 'TEST', 'input'), None,
             (13, 'CFG_SEL2', 'input'), (42, 'HS_IND/CFG_SEL1', 'bidirectional'), (41, 'SCL/CFG_SEL0', 'bidirectional'),
             (40, 'SDA/NON_REM1', 'bidirectional'), (45, 'SUSP/NON_REM0', 'bidirectional'),
             (34, 'LED_B3_N/GANG_EN', 'bidirectional'), (48, 'LED_B2_N/BOOST1', 'bidirectional'), (50, 'LED_B1_N/BOOST0', 'bidirectional')]
        dm = {1: 1, 2: 3, 3: 6, 4: 8, 5: 11, 6: 53, 7: 55}; pw = {1: 29, 2: 26, 3: 23, 4: 20, 5: 30, 6: 39, 7: 36}; oc = {1: 28, 2: 27, 3: 22, 4: 21, 5: 35, 6: 38, 7: 37}
        R = []
        for i in range(1, 8): R += [(dm[i] + 1, f'USBDN{i}_DP', 'bidirectional'), (dm[i], f'USBDN{i}_DM', 'bidirectional'), (pw[i], f'PRTPWR{i}', 'output'), (oc[i], f'OCS{i}_N', 'passive')]   # OCS: pull-up inside
        R += [None] + [(p, f'LED_A{i + 1}_N/PRT_SWP{i + 1}', 'bidirectional') for i, p in enumerate((51, 49, 47, 33, 31, 17, 15))]
        R += [(p, f'LED_B{i + 4}_N', 'bidirectional') for i, p in enumerate((32, 18, 16, 14))]
        return ic(n, 'U', L, R, 60.96, [(65, 'VSS (pad)', 'power_in')])
    raise KeyError(n)

# ---- drawing ---------------------------------------------------------------------

SM = {'R': 'Resistor_SMD:R_0402_1005Metric', 'C': 'Capacitor_SMD:C_0402_1005Metric', 'C8': 'Capacitor_SMD:C_0805_2012Metric', 'C12': 'Capacitor_SMD:C_1206_3216Metric'}
class Sheet:
    def __init__(s, name, title, paper='A3'):
        s.name, s.title, s.paper, s.o, s.used, s.id = name, title, paper, [], set(), uid('sheet', name)
        s.npwr = 0
    def sym(s, ref, lb, value, x, y, fp='', note='', dnp=False, unit=1):
        x, y = round(round(x / 1.27) * 1.27, 2), round(round(y / 1.27) * 1.27, 2)
        _, _, at, just = lib(lb); s.used.add(lb)
        if unit == 2: at = {'Reference': ('-22.86', '69.85', '0'), 'Value': ('-15.24', '69.85', '0')}
        def prop(k, v, i, hide=''):
            if k in at: px, py, a = map(float, at[k]); j = f' (justify {just[k]})' if just[k] else ''
            else: px = py = a = 0; j = ''
            v = v.replace('"', "'")
            return f'(property "{k}" "{v}" (at {round(x + px, 2)} {round(y - py, 2)} {a:g}) (effects (font (size 1.27 1.27)){j}{hide}))'
        power = lb.startswith('power:')
        s.o.append('\n'.join([f'(symbol (lib_id "{lb}") (at {x} {y} 0) (unit {unit}) (in_bom {"no" if power or ref[:2] == "TP" else "yes"}) (on_board yes) (dnp {"yes" if dnp else "no"})', f'(uuid {uid("sym", s.name, ref, unit)})',
            prop('Reference', ref, 0, ' hide' if power else ''), prop('Value', value, 1, ' hide' if lb == 'power:PWR_FLAG' else ''), prop('Footprint', fp, 2, ' hide'), prop('Datasheet', '', 3, ' hide')]
            + ([prop('Note', note, 4, ' hide')] if note else [])
            + [f'(instances (project "{NAME}" (path "/{ROOT}/{s.id}" (reference "{ref}") (unit {unit})))))']))
        return x, y
    def power(s, kind, x, y):
        s.npwr += 1; s.sym(f'#PWR{s.name}{s.npwr}' if kind != 'PWR_FLAG' else f'#FLG{s.name}{s.npwr}', f'power:{kind}', kind, x, y)
    def wire(s, a, b): s.o.append(f'(wire (pts (xy {a[0]:g} {a[1]:g}) (xy {b[0]:g} {b[1]:g})) (stroke (width 0) (type default)) (uuid {uid("w", s.name, a, b)}))')
    def label(s, net, x, y, a):
        j = {0: 'left', 90: 'left', 180: 'right', 270: 'right'}[a]
        s.o.append(f'(global_label "{net}" (shape passive) (at {x:g} {y:g} {a}) (effects (font (size 1.27 1.27)) (justify {j})) (uuid {uid("l", s.name, net, x, y)}))')
    def text(s, t, x, y, size=1.8, bold=False):
        t = t.replace('"', "'").replace('\n', '\\n')
        s.o.append(f'(text "{t}" (at {x} {y} 0) (effects (font (size {size} {size}){" bold" if bold else ""}) (justify left top)) (uuid {uid("t", s.name, x, y)}))')
    def part(s, ref, lb, value, x, y, nets, fp='', note='', dnp=False, stub=2.54, unit=1):
        """nets: pin number -> net. None: not connected. Every pin must be named."""
        x, y = s.sym(ref, lb, value, x, y, fp, note, dnp, unit)
        pins = lib(lb)[1][unit]; nets = {str(k): v for k, v in nets.items()}
        assert {p[0] for p in pins} == set(nets), (ref, {p[0] for p in pins} ^ set(nets))
        PARTS[ref] = (value, fp, {**(PARTS[ref][2] if ref in PARTS else {}), **nets})
        done = {}
        for n, px, py, a, ty, nm in pins:
            at = (round(x + px, 2), round(y - py, 2)); net = nets[n]
            if at in done: assert done[at] == net, (ref, n, net, done[at]); continue
            done[at] = net
            if net is None:
                s.o.append(f'(no_connect (at {at[0]:g} {at[1]:g}) (uuid {uid("nc", s.name, *at)}))'); continue
            dx, dy = {0: (-1, 0), 180: (1, 0), 90: (0, 1), 270: (0, -1)}[a]
            if net == 'GND' and dy == 1: s.power('GND', *at); continue
            end = (round(at[0] + dx * stub, 2), round(at[1] + dy * stub, 2)); s.wire(at, end)
            s.label(net, *end, {(-1, 0): 180, (1, 0): 0, (0, 1): 270, (0, -1): 90}[dx, dy])
    def r(s, ref, value, x, y, a, b, fp=None, **k): s.part(ref, 'Device:R', value, x, y, {1: a, 2: b}, fp or SM['R'], **k)
    def c(s, ref, value, x, y, a, b='GND', fp=None, **k): s.part(ref, 'Device:C', value, x, y, {1: a, 2: b}, fp or SM['C'], **k)
    def flag(s, net, x, y):
        x, y = round(round(x / 1.27) * 1.27, 2), round(round(y / 1.27) * 1.27, 2)
        s.power('PWR_FLAG', x, y); s.wire((x, y), (x, y + 2.54))
        if net == 'GND': s.power('GND', x, round(y + 2.54, 2))
        else: s.label(net, x, round(y + 2.54, 2), 270)
    def write(s, page):
        syms = '\n'.join(lib(n)[0] for n in sorted(s.used))
        open(f'{HERE}/{s.name}.kicad_sch', 'w').write(f'(kicad_sch (version 20230121) (generator eeschema)\n(uuid {uid("file", s.name)})\n(paper "{s.paper}")\n'
            + title(s.title) + f'(lib_symbols\n{syms}\n)\n' + '\n'.join(s.o) + '\n)\n')
PARTS = {}
def title(t): return (f'(title_block (title "{t}") (date "2026-12-22") (rev "draft 1") (company "Compute Module 4 board for the THEA1200 case")\n'
                      '(comment 1 "DRAFT, never built. To be checked by a CM4 expert before ordering."))\n')

# ---- 1 power -----------------------------------------------------------------------
P = Sheet('power', 'Power: USB-C, on/off button, 3.3 V for the hub')
P.part('J1', 'Connector:USB_C_Receptacle_USB2.0_16P', 'USB-C, 5 V 3 A in', 45, 75, {**{p: 'VBUS_IN' for p in ('A4', 'A9', 'B4', 'B9')}, **{p: 'GND' for p in ('A1', 'A12', 'B1', 'B12', 'S1')},
       'A5': 'CC1', 'B5': 'CC2', 'A6': None, 'A7': None, 'B6': None, 'B7': None, 'A8': None, 'B8': None}, 'Connector_USB:USB_C_Receptacle_GCT_USB4105-xx-A_16P_TopMnt_Horizontal')
P.r('R1', '5.1k 1%', 90, 80, 'CC1', 'GND'); P.r('R2', '5.1k 1%', 102, 80, 'CC2', 'GND')
P.part('D1', 'Device:D_TVS', 'SMF5.0CA', 126, 80, {1: 'VBUS_IN', 2: 'GND'}, 'Diode_SMD:D_SMF')
P.c('C1', '10u 16V', 148, 80, 'VBUS_IN', fp=SM['C8'])
P.flag('VBUS_IN', 162, 76); P.flag('GND', 172, 76)
P.part('U1', 'own:LTC2954-2', 'LTC2954CTS8-2', 210, 75, {1: 'VBUS_IN', 2: 'PWR_BTN', 3: None, 4: 'GND', 5: 'PWR_INT_N', 6: 'PWR_EN_N', 7: 'PDT', 8: 'KILL_N'}, 'Package_TO_SOT_SMD:TSOT-23-8')
P.part('SW1', 'Switch:SW_Push', 'ON/OFF', 268, 70, {1: 'PWR_BTN', 2: 'GND'}, 'Button_Switch_THT:SW_Tactile_SPST_Angled_PTS645Vx58-2LFS')
P.c('C4', '330n', 300, 80, 'PDT'); P.r('R5', '100k', 314, 80, 'VBUS_IN', 'KILL_N'); P.r('R7', '10k', 328, 80, '+3V3', 'PWR_INT_N')
P.part('Q2', 'Transistor_FET:BSS138', 'BSS138', 352, 80, {1: 'PWR_OFF', 2: 'GND', 3: 'KILL_N'}, 'Package_TO_SOT_SMD:SOT-23')
P.r('R6', '100k', 376, 80, 'PWR_OFF', 'GND')
P.part('Q1', 'Transistor_FET:DMP3013SFV', 'DMP3013SFV', 60, 170, {1: 'VBUS_IN', 2: 'VBUS_IN', 3: 'VBUS_IN', 4: 'GATE', 5: '+5V'}, 'Package_SON:Diodes_PowerDI3333-8')
P.r('R3', '100k', 92, 170, 'VBUS_IN', 'GATE'); P.r('R4', '10k', 104, 170, 'GATE', 'PWR_EN_N')
P.c('C2', '1u', 116, 170, 'VBUS_IN', 'GATE'); P.c('C3', '100n', 128, 170, '+5V', 'GATE')
P.c('C5', '100u 10V', 148, 170, '+5V', fp=SM['C12']); P.c('C6', '100u 10V', 160, 170, '+5V', fp=SM['C12']); P.c('C7', '100n', 172, 170, '+5V'); P.flag('+5V', 184, 166)
P.part('U2', 'Regulator_Linear:AMS1117-3.3', 'AMS1117-3.3', 230, 170, {1: 'GND', 2: '+3V3_HUB', 3: '+5V'}, 'Package_TO_SOT_SMD:SOT-223-3_TabPin2')
P.c('C8', '10u', 262, 172, '+5V', fp=SM['C8']); P.c('C9', '22u', 274, 172, '+3V3_HUB', fp=SM['C8'])
P.part('TP1', 'Connector:TestPoint', '5V', 300, 172, {1: '+5V'}, 'TestPoint:TestPoint_Pad_D1.5mm'); P.part('TP2', 'Connector:TestPoint', '3V3 hub', 316, 172, {1: '+3V3_HUB'}, 'TestPoint:TestPoint_Pad_D1.5mm'); P.part('TP3', 'Connector:TestPoint', 'GND', 332, 172, {1: 'GND'}, 'TestPoint:TestPoint_Pad_D1.5mm')
P.text('5 V in, and the button', 20, 25, 3, True)
P.text('U1 remembers "on" and "off". One press: PWR_EN_N goes low and Q1 lets 5 V through.\nTwo seconds: off, whatever the software does (C4: 6.4 s per uF).\nA press while running also pulls PWR_INT_N low: Pi4000 can finish writing to the card, then set PWR_OFF high,\nwhich switches off at once (that software is still to be written).\nPlugging in the cable alone does not switch on. SW1: its pins fit the original board; length of the plunger to be measured.', 180, 28)
P.text('The switch for the whole board', 20, 125, 3, True)
P.text('C2, C3 and R4 make Q1 open slowly (about 3 V per ms), \nso that the empty capacitors do not pull the 5 V down.', 20, 133)
P.text('3.3 V for the USB hub only', 200, 125, 3, True)
P.text('The module makes its own 3.3 V (net +3V3), but gives at most 0.6 A. \nU2 gets warm (0.8 W at most): needs copper around its tab.', 200, 133)

# ---- 2 module -----------------------------------------------------------------------
M = Sheet('module', 'Compute Module 4 Lite, lights, test points')
n = {p: '+5V' for p in (77, 79, 81, 83, 85, 87)}; n.update({84: '+3V3', 86: '+3V3', 78: 'GPIO_VREF', 99: 'GLOBAL_EN', 92: 'RUN_PG', 93: 'RPIBOOT_N', 100: 'EXTRST_N', 101: 'GND'})
n.update({57: 'SD_CLK', 62: 'SD_CMD', 63: 'SD_DAT0', 67: 'SD_DAT1', 69: 'SD_DAT2', 61: 'SD_DAT3', 75: 'SD_PWR_ON'})
n.update({170: 'HDMI_D2_P', 172: 'HDMI_D2_N', 176: 'HDMI_D1_P', 178: 'HDMI_D1_N', 182: 'HDMI_D0_P', 184: 'HDMI_D0_N', 188: 'HDMI_CK_P', 190: 'HDMI_CK_N', 200: 'HDMI_SCL', 199: 'HDMI_SDA', 151: 'HDMI_CEC', 153: 'HDMI_HPD'})
n.update({105: 'USB_UP_P', 103: 'USB_UP_N', 55: 'UART_TX', 51: 'UART_RX', 50: 'PWR_OFF', 48: 'PWR_INT_N', 46: None, 47: 'LED1_IO', 45: 'LED2_IO', 41: 'LED3_IO'})
n.update({p: 'GND' for p in CM4_GND})
M.part('M1', 'own:CM4_Lite', 'Compute Module 4 Lite', 85, 75, n, 'own:CM4_Module', note='2x Hirose DF40C-100DS-0.4V(51)')
M.part('M1', 'own:CM4_Lite', 'Compute Module 4 Lite', 85, 202, {p[0]: None for p in lib('own:CM4_Lite')[1][2]}, 'own:CM4_Module', note='2x Hirose DF40C-100DS-0.4V(51)', unit=2)
M.r('R8', '0R', 175, 75, '+3V3', 'GPIO_VREF'); M.c('C10', '10u', 187, 75, '+5V', fp=SM['C8']); M.c('C11', '100n', 199, 75, '+5V'); M.c('C12', '10u', 211, 75, '+3V3', fp=SM['C8']); M.c('C13', '100n', 223, 75, '+3V3')
M.flag('GPIO_VREF', 235, 71)
M.part('J2', 'Connector_Generic:Conn_01x03', 'Serial: GND TX RX (3.3 V)', 280, 72, {1: 'GND', 2: 'UART_TX', 3: 'UART_RX'}, 'Connector_PinHeader_2.54mm:PinHeader_1x03_P2.54mm_Vertical')
M.part('J3', 'Connector_Generic:Conn_01x02', 'RPIBOOT: join to load over USB', 330, 72, {1: 'RPIBOOT_N', 2: 'GND'}, 'Connector_PinHeader_2.54mm:PinHeader_1x02_P2.54mm_Vertical')
M.part('J4', 'Connector_Generic:Conn_01x02', 'Fan 5 V', 380, 72, {1: '+5V', 2: 'GND'}, 'Connector_PinHeader_2.54mm:PinHeader_1x02_P2.54mm_Vertical')
for i, (net, v) in enumerate((('GLOBAL_EN', 'GLOBAL_EN'), ('RUN_PG', 'RUN_PG'))): M.part(f'TP{4 + i}', 'Connector:TestPoint', v, 300 + 24 * i, 100, {1: net}, 'TestPoint:TestPoint_Pad_D1.5mm')
M.part('J5', 'Connector_Generic:Conn_01x05', 'Lights, 1.25 mm', 215, 172, {5: 'LED1', 4: 'LED2', 3: 'LED3', 2: 'GND', 1: 'LED_COM'}, 'Connector_Molex:Molex_PicoBlade_53261-0571_1x05-1MP_P1.25mm_Horizontal', note='type to be checked')
for i in (1, 2, 3): M.r(f'R{8 + i}', '470R', 250 + 12 * i, 172, f'LED{i}_IO', f'LED{i}')
M.r('R12', '0R', 300, 172, '+3V3', 'LED_COM', dnp=True)
M.text('The computer', 20, 20, 3, True)
M.text('HDMI 0, the one USB 2 port (USB_OTG_ID to ground: host), the SD pins of the Lite version.\nPower 5 V on all six pins; the module makes +3V3.', 20, 28)
M.text('Its pins that are not used', 30, 121, 2)
M.text('For testing', 170, 40, 3, True)
M.text('The three lights of the case', 200, 135, 3, True)
M.text('Order as printed on the original board, from the left: LED1, LED2, LED3, GND and a supply (label hard to read, probably 3.3 V).\nR12 stays empty until that supply is measured. Pin 1 of this plug is on the right.\nThe pins give or take a few mA, so the software can suit either kind of wiring.', 200, 142)
M.text('HOME button', 200, 200, 3, True)
M.text('Nothing needed here: its plug (CON3) is on the board of the keyboard.\nWhich key it sends over USB is still to be found out.', 200, 207)

# ---- 3 HDMI and card ------------------------------------------------------------------
H = Sheet('hdmi-sd', 'HDMI and microSD card')
H.part('J7', 'Connector:HDMI_A_1.4', 'HDMI (TV)', 320, 90, {1: 'HDMI_D2_P', 3: 'HDMI_D2_N', 4: 'HDMI_D1_P', 6: 'HDMI_D1_N', 7: 'HDMI_D0_P', 9: 'HDMI_D0_N', 10: 'HDMI_CK_P', 12: 'HDMI_CK_N', 13: 'HDMI_CEC', 14: None,
       15: 'HDMI_SCL', 16: 'HDMI_SDA', 18: 'HDMI_5V', 19: 'HDMI_HPD', 2: 'GND', 5: 'GND', 8: 'GND', 11: 'GND', 17: 'GND', 'SH': 'GND'}, 'Connector_HDMI:HDMI_A_Amphenol_10029449-x01xLF_Horizontal')
for u, x, (a, b) in (('U3', 70, ('D2', 'D1')), ('U4', 165, ('D0', 'CK'))):
    H.part(u, 'Power_Protection:TPD4E05U06DQA', 'TPD4E05U06DQA', x, 85, {1: f'HDMI_{a}_P', 10: f'HDMI_{a}_P', 2: f'HDMI_{a}_N', 9: f'HDMI_{a}_N', 4: f'HDMI_{b}_P', 7: f'HDMI_{b}_P', 5: f'HDMI_{b}_N', 6: f'HDMI_{b}_N', 3: 'GND', 8: 'GND'}, 'Package_SON:USON-10_2.5x1.0mm_P0.5mm')
H.part('F1', 'Device:Polyfuse', '0.5A', 230, 85, {1: '+5V', 2: 'HDMI_5V'}, 'Fuse:Fuse_1812_4532Metric'); H.c('C14', '100n', 245, 85, 'HDMI_5V'); H.flag('HDMI_5V', 257, 81)
H.part('J8', 'Connector:Micro_SD_Card_Det_Hirose_DM3AT', 'microSD', 290, 215, {1: 'SD_DAT2', 2: 'SD_DAT3', 3: 'SD_CMD', 4: 'SD_VDD', 5: 'SD_CLK', 6: 'GND', 7: 'SD_DAT0', 8: 'SD_DAT1', 9: None, 10: None, 11: 'GND'}, 'Connector_Card:microSD_HC_Hirose_DM3AT-SF-PEJM5')
H.part('U5', 'Power_Management:AP2171W', 'AP2171W', 80, 215, {1: 'SD_VDD', 2: 'GND', 3: None, 4: 'SD_PWR_ON', 5: '+3V3'}, 'Package_TO_SOT_SMD:SOT-23-5')
H.r('R15', '10k', 125, 215, '+3V3', 'SD_PWR_ON'); H.c('C15', '10u', 150, 215, 'SD_VDD', fp=SM['C8']); H.c('C16', '100n', 162, 215, 'SD_VDD'); H.c('C17', '1u', 174, 215, '+3V3')
H.text('HDMI', 20, 25, 3, True)
H.text('Straight from the module. U3, U4 protect against static; the lines run through them (pin 1 to 10, 2 to 9, 4 to 7, 5 to 6).\nBoard: pairs of 100 ohm, equal within 0.15 mm in a pair, shorter than 25 mm difference between pairs.', 20, 33)
H.text('microSD card', 20, 160, 3, True)
H.text('R15 switches the card on before any software runs. Without it the module cannot start from the card.\nThe holder sits at the front edge of the right part: the card can be changed with the case open.', 20, 168)

# ---- 4 hub ------------------------------------------------------------------------------
U = Sheet('usb-hub', 'USB hub with 7 ports')
# the socket inside is on port 6 of the chip and the keyboard on its port 5: so no pair crosses another on the board
dm = {1: 1, 2: 3, 3: 6, 4: 8, 5: 53, 6: 11, 7: 55}; pw = {1: 29, 2: 26, 3: 23, 4: 20, 5: 39, 6: 30, 7: 36}; oc = {1: 28, 2: 27, 3: 22, 4: 21, 5: 38, 6: 35, 7: 37}
n = {p: '+3V3_HUB' for p in (5, 10, 52, 57, 64, 46, 24, 44)}
n.update({62: 'HUB_1V8_PLL', 25: 'HUB_1V8', 59: 'USB_UP_P', 58: 'USB_UP_N', 43: 'EXTRST_N', 61: 'XTAL1', 60: 'XTAL2', 63: 'RBIAS', 19: 'GND', 13: 'GND', 65: 'GND', 32: None, 18: None, 16: None, 14: None})
for i in range(1, 7): n.update({dm[i]: f'USB{i}_N', dm[i] + 1: f'USB{i}_P', pw[i]: f'USB{i}_PWR', oc[i]: f'USB{i}_OC_N'})
n.update({55: 'P7_OFF', 56: 'P7_OFF', 36: None, 37: None})
straps = [48, 49, 50, 51, 41, 42, 45, 47, 31, 33, 34, 40, 15, 17]
for i, p in enumerate(straps): n[p] = f'STRAP{i + 1}'
U.part('U6', 'own:USB2517', 'USB2517-JZX', 110, 120, n, 'Package_DFN_QFN:QFN-64-1EP_9x9mm_P0.5mm_EP7.15x7.15mm_ThermalVias', note='pad size to be checked against the datasheet')
for i in range(4):
    a = [f'STRAP{4 * i + k}' if 4 * i + k <= 14 else None for k in (1, 2, 3, 4)]
    U.part(f'RN{i + 1}', 'Device:R_Pack04', '4x 10k', 235 + 40 * i, 75, {8: a[0], 7: a[1], 6: a[2], 5: a[3], 1: 'GND' if a[0] else None, 2: 'GND' if a[1] else None, 3: 'GND' if a[2] else None, 4: 'GND' if a[3] else None}, 'Resistor_SMD:R_Array_Convex_4x0402')
U.r('R16', '10k', 385, 75, '+3V3_HUB', 'P7_OFF')
for i in range(7): U.c(f'C{18 + i}', '100n', 225 + 12 * i, 145, '+3V3_HUB')
U.c('C25', '10u', 309, 145, '+3V3_HUB', fp=SM['C8']); U.c('C26', '1u', 335, 145, 'HUB_1V8'); U.c('C27', '1u', 347, 145, 'HUB_1V8_PLL')
U.r('R17', '12k 1%', 225, 205, 'RBIAS', 'GND')
U.part('Y1', 'Device:Crystal_GND24', '24 MHz', 265, 205, {1: 'XTAL1', 2: 'GND', 3: 'XTAL2', 4: 'GND'}, 'Crystal:Crystal_SMD_3225-4Pin_3.2x2.5mm')
U.c('C28', '27p, to suit Y1', 300, 205, 'XTAL1'); U.c('C29', '27p, to suit Y1', 325, 205, 'XTAL2')
U.text('One USB port of the module becomes six', 20, 20, 3, True)
U.text('Ports 1 to 4: sockets at the back. USB 5: inside, on port 6 of the chip. USB 6: keyboard, on port 5. Port 7 is switched off by R16.\nBoard: every D+/D- pair 90 ohm, equal within 0.15 mm.', 20, 28)
U.text('Settings, read by the chip at the start: all low', 215, 35, 3, True)
U.text('Low means: built-in settings, nothing fixed, each port with its own power switch, normal signal strength, D+ and D- not swapped.', 215, 43)
U.text('Supply. One 100n at each supply pin, 1u right at pins 25 and 62', 215, 115, 3, True)
U.text('Bias and clock', 215, 175, 3, True)

# ---- 5 sockets -----------------------------------------------------------------------------
K = Sheet('usb-ports', 'USB sockets and keyboard')
names = {1: 'USB 1', 2: 'USB 2', 3: 'USB 3', 4: 'USB 4', 5: 'USB inside', 6: 'Keyboard'}
for i in range(1, 7):
    y = 45 + 40 * (i - 1)
    v = f'USB{i}_5V'
    K.part(f'U{6 + i}', 'Power_Management:TPS2051CDBV', 'TPS2051CDBV', 65, y, {1: v, 2: 'GND', 3: f'USB{i}_OC_N', 4: f'USB{i}_PWR', 5: '+5V'}, 'Package_TO_SOT_SMD:SOT-23-5')
    K.c(f'C{30 + 3 * (i - 1)}', '1u', 112, y, '+5V'); K.c(f'C{31 + 3 * (i - 1)}', '100u 10V', 126, y, v, fp=SM['C12']); K.c(f'C{32 + 3 * (i - 1)}', '100n', 146, y, v)
    K.part(f'U{12 + i}', 'Power_Protection:USBLC6-2SC6', 'USBLC6-2SC6', 195, y, {1: f'USB{i}_N', 6: f'USB{i}_N', 3: f'USB{i}_P', 4: f'USB{i}_P', 2: 'GND', 5: v}, 'Package_TO_SOT_SMD:SOT-23-6')
    if i < 6: K.part(f'J{8 + i}', 'Connector:USB_A', names[i], 262, y, {1: v, 2: f'USB{i}_N', 3: f'USB{i}_P', 4: 'GND', 5: 'GND'}, 'Connector_USB:USB_A_Molex_67643_Horizontal', note='exact type once the height is measured')
    else: K.part('J14', 'Connector_Generic:Conn_01x06', 'Keyboard ribbon, 6 x 1.0 mm', 262, y, {1: v, 2: v, 3: 'USB6_N', 4: 'USB6_P', 5: 'GND', 6: 'GND'}, 'Connector_FFC-FPC:Molex_200528-0060_1x06-1MP_P1.00mm_Horizontal', note='type depends on the side of the contacts')
K.text('Each socket has its own switch: 0.5 A at most,\na short circuit in one device does not stop the computer.', 300, 28, 1.8)
K.text('The supply gives 3 A for everything: the module takes\nabout 1.4 A, so the sockets cannot all have 0.5 A at once.', 300, 40, 1.8)
K.text('Order as printed on the board of the keyboard (CON4):\n5V, 5V, D-, D+, GND, GND. Contact 1 (5V) towards the\nback of the case, as on the original main board.\nTHE WRONG WAY ROUND IT CAN DESTROY THE KEYBOARD:\ncheck contacts and side of the ribbon before ordering.', 300, 235, 2, True)

# ---- the first page -------------------------------------------------------------------------
SHEETS = [P, M, H, U, K]
for i, s in enumerate(SHEETS): s.write(i + 2)
box = {'power': (30, 60, 'USB-C 5 V, on/off button'), 'module': (110, 60, 'the computer, lights'), 'hdmi-sd': (190, 60, 'picture and sound, card'), 'usb-hub': (110, 110, '1 port -> 6'), 'usb-ports': (190, 110, '4 at the back, 1 inside, keyboard')}
o = []
for i, s in enumerate(SHEETS):
    x, y, t = box[s.name]
    o.append(f'''(sheet (at {x} {y}) (size 55 25) (fields_autoplaced) (stroke (width 0.2) (type solid)) (fill (color 235 242 250 1)) (uuid {s.id})
(property "Sheetname" "{i + 1} {s.name}" (at {x} {y - .7} 0) (effects (font (size 2 2)) (justify left bottom)))
(property "Sheetfile" "{s.name}.kicad_sch" (at {x} {y + 25.6} 0) (effects (font (size 1.27 1.27)) (justify left top)))
(instances (project "{NAME}" (path "/{ROOT}" (page "{i + 2}")))))
(text "{t}" (at {x + 3} {y + 13} 0) (effects (font (size 1.8 1.8)) (justify left)) (uuid {uid('bt', s.name)}))''')
def text(t, x, y, size, bold=''): o.append('(text "%s" (at %g %g 0) (effects (font (size %g %g)%s) (justify left top)) (uuid %s))' % (t.replace('\n', '\\n'), x, y, size, size, bold, uid('rt', x, y)))
text('A Compute Module 4 in the THEA1200 case', 30, 25, 5, ' bold')
text('Circuit, draft 1. Nets with the same name are connected, on all pages.', 30, 38, 2)
for a, b in (((85, 72), (110, 72)), ((165, 72), (190, 72)), ((137, 88.5), (137, 105)), ((165, 122), (190, 122))): o.append(f'(polyline (pts (xy {a[0]} {a[1]}) (xy {b[0]} {b[1]})) (stroke (width 0.6) (type solid)) (uuid {uid("pl", a)}))')
text('Still to be measured or found out before a board is made:\n- keyboard ribbon: contacts on its top or underside (page 6)\n- lights: voltage of the fifth wire (page 3)\n- height and place of button, sockets and card holder\n- everything checked by somebody who has built a CM4 board', 30, 150, 2.4)
open(f'{HERE}/{NAME}.kicad_sch', 'w').write(f'(kicad_sch (version 20230121) (generator eeschema)\n(uuid {ROOT})\n(paper "A4")\n' + title('Overview') + '(lib_symbols)\n' + '\n'.join(o) + '\n(sheet_instances (path "/" (page "1")))\n)\n')
ours = '\n'.join(own(n) for n in ('CM4_Lite', 'LTC2954-2', 'USB2517'))
open(f'{HERE}/own.kicad_sym', 'w').write(f'(kicad_symbol_lib (version 20220914) (generator kicad_symbol_editor)\n{ours}\n)\n')
open(f'{HERE}/sym-lib-table', 'w').write('(sym_lib_table\n  (version 7)\n  (lib (name "own")(type "KiCad")(uri "${KIPRJMOD}/own.kicad_sym")(options "")(descr "CM4, USB2517, LTC2954"))\n)\n')
open(f'{HERE}/fp-lib-table', 'w').write('(fp_lib_table\n  (version 7)\n  (lib (name "own")(type "KiCad")(uri "${KIPRJMOD}/own.pretty")(options "")(descr "CM4"))\n)\n')
json.dump({'board': {'design_settings': {'rules': {'min_copper_edge_clearance': .25, 'min_through_hole_diameter': .2, 'min_hole_to_hole': .25, 'min_clearance': .1, 'min_track_width': .1, 'min_via_diameter': .4, 'min_resolved_spokes': 1}}}, 'libraries': {}, 'meta': {'filename': f'{NAME}.kicad_pro', 'version': 1}, 'net_settings': {'classes': [{'name': 'Default', 'clearance': .15, 'track_width': .15, 'via_diameter': .45, 'via_drill': .2}, {'name': 'Power', 'clearance': .15, 'track_width': .3, 'via_diameter': .5, 'via_drill': .25}], 'netclass_patterns': [{'netclass': 'Power', 'pattern': p} for p in ('+5V', 'VBUS_IN', 'USB?_5V', 'HDMI_5V', 'SD_VDD', '+3V3', 'LED_COM')], 'meta': {'version': 3}},
           'schematic': {}, 'sheets': [], 'text_variables': {}}, open(f'{HERE}/{NAME}.kicad_pro', 'w'), indent=1)
if os.environ.get('PARTS'): json.dump(PARTS, open(os.environ['PARTS'], 'w'))
print(len(PARTS), 'parts')
