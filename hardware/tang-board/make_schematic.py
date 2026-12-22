#!/usr/bin/env python3
"""Draws the circuit of the Tang Nano 20K board for the THEA1200 case as a KiCad project.

  make_schematic.py [folder with KiCad 7's symbol libraries]

Writes *.kicad_sch and tang-board.kicad_pro next to itself. The parts and nets
are the lists below. Once somebody edits the drawing in KiCad, that is the
original and this script has done its work.

SPDX-License-Identifier: MIT
"""
import json, os, re, sys, uuid

HERE = os.path.dirname(os.path.abspath(__file__))
LIBS = sys.argv[1] if len(sys.argv) > 1 else '/usr/share/kicad/symbols'
NAME = 'tang-board'
uid = lambda *a: str(uuid.uuid5(uuid.UUID('6f1d3c52-0000-4000-8000-000000001220'), '/'.join(map(str, a))))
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

# the modules' pins, in the order of the rows, from the end with the USB socket (Sipeed's and Raspberry Pi's pin pictures)
TANG_L = '73 74 75 85 77 15 16 27 28 25 26 29 30 31 17 20 19 18 3V3 GND'.split()
TANG_R = '5V GND 76 80 42 41 56 54 51 48 55 49 86 79 GND 3V3 72 71 53 52'.split()
PICO = 'GP0 GP1 GND GP2 GP3 GP4 GP5 GND GP6 GP7 GP8 GP9 GND GP10 GP11 GP12 GP13 GND GP14 GP15 GP16 GP17 GND GP18 GP19 GP20 GP21 GND GP22 RUN GP26 GP27 AGND GP28 ADC_VREF 3V3 3V3_EN GND VSYS VBUS'.split()
def own(n):
    if n == 'Tang_Nano_20K':
        f = lambda c, l: [(f'{c}{i + 1}', s if not s.isdigit() else f'pin {s}', 'passive') for i, s in enumerate(l)]
        return ic(n, 'M', f('L', TANG_L), f('R', TANG_R), 30.48)
    if n == 'Pico':
        f = lambda a, b, d: [(p, PICO[p - 1], 'passive') for p in range(a, b, d)]
        return ic(n, 'M', f(1, 21, 1), f(40, 20, -1), 30.48)
    if n == 'LM66100':
        return ic(n, 'U', [(1, 'VIN', 'power_in'), None, (3, '~{CE}', 'input')], [(6, 'VOUT', 'power_out'), None, (5, 'ST', 'open_collector'), (4, 'NC', 'passive')], 15.24, [(2, 'GND', 'power_in')])
    if n == '74LVC86':
        return ic(n, 'U', [(1, '1A', 'input'), (2, '1B', 'input'), None, (4, '2A', 'input'), (5, '2B', 'input'), None, (9, '3A', 'input'), (10, '3B', 'input'), None, (12, '4A', 'input'), (13, '4B', 'input'), None, (14, 'VCC', 'power_in')],
                  [(3, '1Y = 1A xor 1B', 'output'), None, None, (6, '2Y', 'output'), None, None, (8, '3Y', 'output'), None, None, (11, '4Y', 'output')], 25.4, [(7, 'GND', 'power_in')])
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
def title(t): return (f'(title_block (title "{t}") (date "2026-12-22") (rev "draft 1") (company "Tang Nano 20K board for the THEA1200 case")\n'
                      '(comment 1 "DRAFT, never built. To be checked by an expert before ordering."))\n')

# ---- 1 power -----------------------------------------------------------------------
P = Sheet('power', 'Power: USB-C, on/off button, 3.3 V for the hub')
P.part('J1', 'Connector:USB_C_Receptacle_USB2.0_16P', 'USB-C, 5 V 3 A in', 45, 75, {**{p: 'VBUS_IN' for p in ('A4', 'A9', 'B4', 'B9')}, **{p: 'GND' for p in ('A1', 'A12', 'B1', 'B12', 'S1')},
       'A5': 'CC1', 'B5': 'CC2', 'A6': None, 'A7': None, 'B6': None, 'B7': None, 'A8': None, 'B8': None}, 'Connector_USB:USB_C_Receptacle_GCT_USB4105-xx-A_16P_TopMnt_Horizontal')
P.r('R1', '5.1k 1%', 90, 80, 'CC1', 'GND'); P.r('R2', '5.1k 1%', 102, 80, 'CC2', 'GND')
P.part('D1', 'Device:D_TVS', 'SMF5.0CA', 126, 80, {1: 'VBUS_IN', 2: 'GND'}, 'Diode_SMD:D_SMF')
P.c('C1', '10u 16V', 148, 80, 'VBUS_IN', fp=SM['C8'])
P.flag('VBUS_IN', 162, 76); P.flag('GND', 172, 76)
P.part('U1', 'own:LTC2954-2', 'LTC2954CTS8-2', 210, 75, {1: 'VBUS_IN', 2: 'PWR_BTN', 3: None, 4: 'GND', 5: None, 6: 'PWR_EN_N', 7: 'PDT', 8: 'KILL_N'}, 'Package_TO_SOT_SMD:TSOT-23-8')
P.part('SW1', 'Switch:SW_Push', 'ON/OFF', 268, 70, {1: 'PWR_BTN', 2: 'GND'}, 'Button_Switch_THT:SW_Tactile_SPST_Angled_PTS645Vx58-2LFS')
P.c('C4', '330n', 300, 80, 'PDT'); P.r('R5', '100k', 314, 80, 'VBUS_IN', 'KILL_N')
P.part('Q1', 'Transistor_FET:DMP3013SFV', 'DMP3013SFV', 60, 170, {1: 'VBUS_IN', 2: 'VBUS_IN', 3: 'VBUS_IN', 4: 'GATE', 5: '+5V'}, 'Package_SON:Diodes_PowerDI3333-8')
P.r('R3', '100k', 92, 170, 'VBUS_IN', 'GATE'); P.r('R4', '10k', 104, 170, 'GATE', 'PWR_EN_N')
P.c('C2', '1u', 116, 170, 'VBUS_IN', 'GATE'); P.c('C3', '100n', 128, 170, '+5V', 'GATE')
P.c('C5', '100u 10V', 148, 170, '+5V', fp=SM['C12']); P.c('C6', '100u 10V', 160, 170, '+5V', fp=SM['C12']); P.c('C7', '100n', 172, 170, '+5V'); P.flag('+5V', 184, 166)
P.part('U2', 'Regulator_Linear:AMS1117-3.3', 'AZ1117CH-3.3', 230, 170, {1: 'GND', 2: '+3V3_HUB', 3: '+5V'}, 'Package_TO_SOT_SMD:SOT-223-3_TabPin2')
P.c('C8', '10u', 262, 172, '+5V', fp=SM['C8']); P.c('C9', '22u', 274, 172, '+3V3_HUB', fp=SM['C8'])
P.part('TP1', 'Connector:TestPoint', '5V', 300, 172, {1: '+5V'}, 'TestPoint:TestPoint_Pad_D1.5mm'); P.part('TP2', 'Connector:TestPoint', '3V3 hub', 316, 172, {1: '+3V3_HUB'}, 'TestPoint:TestPoint_Pad_D1.5mm'); P.part('TP3', 'Connector:TestPoint', 'GND', 332, 172, {1: 'GND'}, 'TestPoint:TestPoint_Pad_D1.5mm')
P.text('5 V in, and the button', 20, 25, 3, True)
P.text('U1 remembers "on" and "off". One press: PWR_EN_N goes low and Q1 lets 5 V through.\nHeld for two seconds: off (C4: 6.4 s per uF). Before that, let the Amiga finish writing to the card.\nPlugging in the cable alone does not switch on. SW1: its pins fit the original board; length of the plunger to be measured.', 180, 28)
P.text('The switch for the whole board', 20, 125, 3, True)
P.text('C2, C3 and R4 make Q1 open slowly (about 3 V per ms), \nso that the empty capacitors do not pull the 5 V down.', 20, 133)
P.text('3.3 V for the USB hub and the lights', 200, 125, 3, True)
P.text('Both modules make their own 3.3 V.\nU2 gets warm (about 0.5 W, more with the lights): needs copper around its tab.', 200, 133)

# ---- 2 modules ----------------------------------------------------------------------
M = Sheet('modules', 'Tang Nano 20K, Raspberry Pi Pico, lights')
n = {f'L{i + 1}': None for i in range(20)}; n.update({f'R{i + 1}': None for i in range(20)})
n.update({'L20': 'GND', 'R1': 'TANG_5V', 'R2': 'GND', 'R15': 'GND', 'R5': 'SPI_MISO', 'R6': 'SPI_MOSI', 'R7': 'SPI_CS_N', 'R8': 'SPI_CLK', 'R9': 'SPI_IRQ_N', 'L6': 'LED2_IO', 'L7': 'LED3_IO'})
M.part('M1', 'own:Tang_Nano_20K', 'Tang Nano 20K', 75, 90, n, 'own:TangNano20K_Socket', note='buy it with pins; two 1x20 sockets, 8.5 mm high')
n = {p: 'GND' if PICO[p - 1] in ('GND', 'AGND') else None for p in range(1, 41)}
n.update({39: 'PICO_5V', 4: 'PICO_DP', 5: 'PICO_DM', 21: 'SPI_MISO', 22: 'SPI_CS_N', 24: 'SPI_CLK', 25: 'SPI_MOSI', 29: 'SPI_IRQ_N'})
M.part('M2', 'own:Pico', 'Raspberry Pi Pico H', 190, 90, n, 'own:Pico_Socket', note='the one with pins (H), with RP2040; two 1x20 sockets, 8.5 mm high')
M.r('R13', '27R', 260, 75, 'PICO_DP', 'USB_UP_P'); M.r('R14', '27R', 280, 75, 'PICO_DM', 'USB_UP_N')
M.part('J3', 'Connector_Generic:Conn_01x04', 'USB from the Pico: - D- D+ GND', 330, 72, {1: None, 2: 'USB_UP_N', 3: 'USB_UP_P', 4: 'GND'}, 'Connector_PinHeader_2.54mm:PinHeader_1x04_P2.54mm_Vertical', note='second way: a cable from micro-USB to 4-pin plug. Contact 1 (5 V) stays free')
for u, y, net, c in (('U5', 190, 'TANG_5V', 15), ('U19', 230, 'PICO_5V', 10)):
    M.part(u, 'own:LM66100', 'LM66100DCK', 60, y, {1: '+5V', 2: 'GND', 3: net, 4: None, 5: None, 6: net}, 'Package_TO_SOT_SMD:SOT-363_SC-70-6')
    M.c(f'C{c}', '10u', 110, y, net, fp=SM['C8']); M.c(f'C{c + 1}', '100n', 125, y, net)
M.part('J4', 'Connector_Generic:Conn_01x02', 'Fan 5 V', 380, 72, {1: '+5V', 2: 'GND'}, 'Connector_PinHeader_2.54mm:PinHeader_1x02_P2.54mm_Vertical')
M.part('J5', 'Connector_Generic:Conn_01x05', 'Lights, 1.25 mm', 215, 190, {5: 'LED1', 4: 'LED2', 3: 'LED3', 2: 'GND', 1: 'LED_COM'}, 'Connector_Molex:Molex_PicoBlade_53261-0571_1x05-1MP_P1.25mm_Horizontal', note='size, distance and place agree with photos')
M.r('R9', '470R', 262, 190, 'LED1_DRV', 'LED1'); M.r('R10', '470R', 274, 190, 'LED2_DRV', 'LED2'); M.r('R11', '470R', 286, 190, 'LED3_DRV', 'LED3')
M.part('U20', 'own:74LVC86', '74LVC86APW', 345, 200, {1: 'GND', 2: 'LED_POL', 3: 'LED1_DRV', 4: 'LED2_IO', 5: 'LED_POL', 6: 'LED2_DRV', 9: 'LED3_IO', 10: 'LED_POL', 8: 'LED3_DRV', 12: 'GND', 13: 'GND', 11: None, 7: 'GND', 14: '+3V3_HUB'}, 'Package_SO:TSSOP-14_4.4x5mm_P0.65mm')
M.c('C48', '100n', 385, 200, '+3V3_HUB'); M.r('R12', '10k', 385, 225, 'LED_POL', 'GND')
M.part('J16', 'Connector_Generic:Conn_01x02', 'Lights the other way round', 345, 235, {1: '+3V3_HUB', 2: 'LED_POL'}, 'Connector_PinHeader_2.54mm:PinHeader_1x02_P2.54mm_Vertical', note='push-on jumper, at first without')
M.part('J15', 'Connector_Generic:Conn_01x03', 'Lights: 3.3 V or 5 V', 215, 225, {1: '+3V3_HUB', 2: 'LED_SUP', 3: '+5V'}, 'Connector_PinHeader_2.54mm:PinHeader_1x03_P2.54mm_Vertical', note='push-on jumper, at first without')
M.part('F1', 'Device:Polyfuse', '100 mA', 262, 225, {1: 'LED_SUP', 2: 'LED_COM'}, 'Fuse:Fuse_0603_1608Metric')
M.text('The Amiga', 20, 20, 3, True)
M.text('M1 runs NanoMig. The card with the disks goes into its own slot,\nthe picture comes out of its own HDMI socket.', 20, 28)
M.text('Keyboard, mouse and joysticks', 150, 20, 3, True)
M.text('M2 runs FPGA Companion and talks to M1 over five wires\n(M1 42, 41, 56, 54, 51 to GP16, 19, 17, 18, 22).\nUSB host on GP2 (D+) and GP3 (D-), to the hub. If its program uses the\nUSB socket of the Pico instead, a cable from there to J3 does the same; use one way, not both.', 150, 28)
M.text('5 V for the modules', 20, 160, 3, True)
M.text('U5, U19 stop 5 V from flowing back, but only above about 0.5 to 1 A. So: load the programs into\nthe modules before they are plugged in here, or at least with this board switched off.', 20, 168)
M.text('The three lights of the case', 200, 150, 3, True)
M.text('Order as printed on the original board, from the left: LED1, LED2, LED3, GND and a supply (label hard to read). Pin 1 of this plug is on the right.\nJ15 chooses its supply: 3.3 V first, 5 V if that is too little; F1 protects it. No jumper: no supply.\nJ16: without a jumper a low level lights a lamp; with one, a high level.\nLED1: on whenever the computer is on. LED2, LED3: as the lights on the Tang Nano at its pins 15 and 16.', 200, 157)

# ---- 3 HDMI ---------------------------------------------------------------------------
H = Sheet('hdmi', 'HDMI: from the Tang Nano to the back of the case')
hd = {1: 'HDMI_D2_P', 3: 'HDMI_D2_N', 4: 'HDMI_D1_P', 6: 'HDMI_D1_N', 7: 'HDMI_D0_P', 9: 'HDMI_D0_N', 10: 'HDMI_CK_P', 12: 'HDMI_CK_N', 13: 'HDMI_CEC', 14: None, 15: 'HDMI_SCL', 16: 'HDMI_SDA', 18: 'HDMI_5V', 19: 'HDMI_HPD', 2: 'GND', 5: 'GND', 8: 'GND', 11: 'GND', 17: 'GND'}
H.part('J7', 'Connector:HDMI_A_1.4', 'HDMI (TV)', 320, 90, {**hd, 'SH': 'GND'}, 'Connector_HDMI:HDMI_A_Amphenol_10029449-x01xLF_Horizontal')
D = {1: 19, 2: 14, 3: 1, 4: 2, 5: 3, 6: 4, 7: 5, 8: 6, 9: 7, 10: 8, 11: 9, 12: 10, 13: 11, 14: 12, 15: 13, 16: 17, 17: 15, 18: 16, 19: 18}      # pin of the micro socket: pin with the same signal on a big one
H.part('J6', 'Connector:HDMI_D_1.4', 'Micro HDMI, from the Tang Nano', 60, 90, {**{d: hd[a] for d, a in D.items()}, 'SH': 'GND'}, 'Connector_HDMI:HDMI_Micro-D_Molex_46765-0x01', note='pins as in the HDMI standard')
for u, x, (a, b) in (('U3', 150, ('D2', 'D1')), ('U4', 230, ('D0', 'CK'))):
    H.part(u, 'Power_Protection:TPD4E05U06DQA', 'TPD4E05U06DQA', x, 85, {1: f'HDMI_{a}_P', 10: f'HDMI_{a}_P', 2: f'HDMI_{a}_N', 9: f'HDMI_{a}_N', 4: f'HDMI_{b}_P', 7: f'HDMI_{b}_P', 5: f'HDMI_{b}_N', 6: f'HDMI_{b}_N', 3: 'GND', 8: 'GND'}, 'Package_SON:USON-10_2.5x1.0mm_P0.5mm')
H.flag('HDMI_5V', 280, 70)
H.text('HDMI', 20, 25, 3, True)
H.text('The picture leaves the Tang Nano only at its own HDMI socket. An ordinary cable, HDMI to micro HDMI,\nabout 30 cm long, thin and flexible, brings it to J6 at the front edge of the board.\nU3, U4 protect against static. Pairs of 100 ohm. The 5 V for the TV comes from the Tang Nano too.', 20, 33)

# ---- 4 hub ------------------------------------------------------------------------------
U = Sheet('usb-hub', 'USB hub with 7 ports')
# the socket inside is on port 6 of the chip and the keyboard on its port 5: so no pair crosses another on the board
dm = {1: 1, 2: 3, 3: 6, 4: 8, 5: 53, 6: 11, 7: 55}; pw = {1: 29, 2: 26, 3: 23, 4: 20, 5: 39, 6: 30, 7: 36}; oc = {1: 28, 2: 27, 3: 22, 4: 21, 5: 38, 6: 35, 7: 37}
n = {p: '+3V3_HUB' for p in (5, 10, 52, 57, 64, 46, 24, 44)}
n.update({62: 'HUB_1V8_PLL', 25: 'HUB_1V8', 59: 'USB_UP_P', 58: 'USB_UP_N', 43: 'HUB_RST_N', 61: 'XTAL1', 60: 'XTAL2', 63: 'RBIAS', 19: 'GND', 13: 'GND', 65: 'GND', 32: None, 18: None, 16: None, 14: None})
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
U.r('R7', '10k', 365, 145, '+3V3_HUB', 'HUB_RST_N'); U.c('C17', '1u', 377, 145, 'HUB_RST_N')
U.r('R17', '12k 1%', 225, 205, 'RBIAS', 'GND')
U.part('Y1', 'Device:Crystal_GND24', '24 MHz', 265, 205, {1: 'XTAL1', 2: 'GND', 3: 'XTAL2', 4: 'GND'}, 'Crystal:Crystal_SMD_3225-4Pin_3.2x2.5mm')
U.r('R18', '1M', 350, 205, 'XTAL1', 'XTAL2')     # Microchip, hardware design checklist DS00004211A, 6.1: required
U.c('C28', '27p, to suit Y1', 300, 205, 'XTAL1'); U.c('C29', '27p, to suit Y1', 325, 205, 'XTAL2')
U.text('One USB port of the Pico becomes six', 20, 20, 3, True)
U.text('Ports 1 to 4: sockets at the back. USB 5: inside, on port 6 of the chip. USB 6: keyboard, on port 5. Port 7 is switched off by R16.\nBoard: every D+/D- pair 90 ohm, equal within 4 mm.', 20, 28)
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
    else: K.part('J14', 'Connector_Generic:Conn_01x06', 'Keyboard ribbon, 6 x 1.0 mm', 262, y, {1: v, 2: v, 3: 'USB6_N', 4: 'USB6_P', 5: 'GND', 6: 'GND'}, 'Connector_FFC-FPC:TE_84952-6_1x06-1MP_P1.0mm_Horizontal', note='TE 84952-6: photos show the contacts of the ribbon below')
K.text('Each socket has its own switch: 0.5 A at most,\na short circuit in one device does not stop the computer.', 300, 28, 1.8)
K.text('The supply gives 3 A for everything: the modules take\nabout 1 A, so the sockets cannot all have 0.5 A at once.', 300, 40, 1.8)
K.text('Order as printed on the board of the keyboard (CON4):\n5V, 5V, D-, D+, GND, GND. Contact 1 (5V) towards the\nback of the case, as on the original main board.\nTHE WRONG WAY ROUND IT CAN DESTROY THE KEYBOARD:\ncheck the order with a meter before the first start.\nContacts of the ribbon are below (photos): TE 84952-6.', 300, 235, 2, True)

# ---- the first page -------------------------------------------------------------------------
SHEETS = [P, M, H, U, K]
for i, s in enumerate(SHEETS): s.write(i + 2)
box = {'power': (30, 60, 'USB-C 5 V, on/off button'), 'modules': (110, 60, 'Tang Nano, Pico, lights'), 'hdmi': (190, 60, 'picture and sound'), 'usb-hub': (110, 110, '1 port -> 6'), 'usb-ports': (190, 110, '4 at the back, 1 inside, keyboard')}
o = []
for i, s in enumerate(SHEETS):
    x, y, t = box[s.name]
    o.append(f'''(sheet (at {x} {y}) (size 55 25) (fields_autoplaced) (stroke (width 0.2) (type solid)) (fill (color 235 242 250 1)) (uuid {s.id})
(property "Sheetname" "{i + 1} {s.name}" (at {x} {y - .7} 0) (effects (font (size 2 2)) (justify left bottom)))
(property "Sheetfile" "{s.name}.kicad_sch" (at {x} {y + 25.6} 0) (effects (font (size 1.27 1.27)) (justify left top)))
(instances (project "{NAME}" (path "/{ROOT}" (page "{i + 2}")))))
(text "{t}" (at {x + 3} {y + 13} 0) (effects (font (size 1.8 1.8)) (justify left)) (uuid {uid('bt', s.name)}))''')
def text(t, x, y, size, bold=''): o.append('(text "%s" (at %g %g 0) (effects (font (size %g %g)%s) (justify left top)) (uuid %s))' % (t.replace('\n', '\\n'), x, y, size, size, bold, uid('rt', x, y)))
text('A Tang Nano 20K in the THEA1200 case', 30, 25, 5, ' bold')
text('Circuit, draft 1. Nets with the same name are connected, on all pages.', 30, 38, 2)
for a, b in (((85, 72), (110, 72)), ((165, 72), (190, 72)), ((137, 88.5), (137, 105)), ((165, 122), (190, 122))): o.append(f'(polyline (pts (xy {a[0]} {a[1]}) (xy {b[0]} {b[1]})) (stroke (width 0.6) (type solid)) (uuid {uid("pl", a)}))')
text('Still to be measured or found out before a board is made:\n- lights: which jumpers they need (page 3)\n- room for the HDMI cable in front of the board (page 4)\n- the Pico program: USB on GP2 and GP3 (page 3)\n- height and place of button and sockets\n- everything checked by an expert', 30, 150, 2.4)
open(f'{HERE}/{NAME}.kicad_sch', 'w').write(f'(kicad_sch (version 20230121) (generator eeschema)\n(uuid {ROOT})\n(paper "A4")\n' + title('Overview') + '(lib_symbols)\n' + '\n'.join(o) + '\n(sheet_instances (path "/" (page "1")))\n)\n')
ours = '\n'.join(own(n) for n in ('Tang_Nano_20K', 'Pico', 'LM66100', '74LVC86', 'LTC2954-2', 'USB2517'))
open(f'{HERE}/own.kicad_sym', 'w').write(f'(kicad_symbol_lib (version 20220914) (generator kicad_symbol_editor)\n{ours}\n)\n')
open(f'{HERE}/sym-lib-table', 'w').write('(sym_lib_table\n  (version 7)\n  (lib (name "own")(type "KiCad")(uri "${KIPRJMOD}/own.kicad_sym")(options "")(descr "Tang Nano 20K, Pico, LM66100, USB2517, LTC2954"))\n)\n')
open(f'{HERE}/fp-lib-table', 'w').write('(fp_lib_table\n  (version 7)\n  (lib (name "own")(type "KiCad")(uri "${KIPRJMOD}/own.pretty")(options "")(descr "Tang Nano 20K, Pico"))\n)\n')
json.dump({'board': {'design_settings': {'rules': {'min_copper_edge_clearance': .25, 'min_through_hole_diameter': .2, 'min_hole_to_hole': .25, 'min_clearance': .1, 'min_track_width': .1, 'min_via_diameter': .4, 'min_resolved_spokes': 1}}}, 'libraries': {}, 'meta': {'filename': f'{NAME}.kicad_pro', 'version': 1}, 'net_settings': {'classes': [{'name': 'Default', 'clearance': .15, 'track_width': .15, 'via_diameter': .45, 'via_drill': .2}, {'name': 'Power', 'clearance': .15, 'track_width': .3, 'via_diameter': .5, 'via_drill': .25}], 'netclass_patterns': [{'netclass': 'Power', 'pattern': p} for p in ('+5V', 'VBUS_IN', 'USB?_5V', 'HDMI_5V', 'TANG_5V', 'PICO_5V', '+3V3_HUB', 'LED_COM')], 'meta': {'version': 3}},
           'schematic': {}, 'sheets': [], 'text_variables': {}}, open(f'{HERE}/{NAME}.kicad_pro', 'w'), indent=1)
if os.environ.get('PARTS'): json.dump(PARTS, open(os.environ['PARTS'], 'w'))
print(len(PARTS), 'parts')
