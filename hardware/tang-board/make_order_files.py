#!/usr/bin/env python3
"""Makes the folder pcbway/: board files, parts list and placement, to ask for a price. ONE populated board."""
import csv, os, shutil, subprocess, zipfile
H = os.path.dirname(os.path.abspath(__file__)); O = f'{H}/pcbway'; G = f'{O}/gerbers'; B = f'{H}/tang-board.kicad_pcb'
os.makedirs(G, exist_ok=True)
run = lambda *a: subprocess.run(['kicad-cli', 'pcb', 'export', *a, B], check=True, stdout=subprocess.DEVNULL)
run('gerbers', '-l', 'F.Cu,In1.Cu,In2.Cu,B.Cu,F.Mask,B.Mask,F.Paste,F.Silkscreen,B.Silkscreen,Edge.Cuts', '--subtract-soldermask', '--use-drill-file-origin', '-o', G + '/')
run('drill', '--format', 'excellon', '--excellon-units', 'mm', '--excellon-separate-th', '--drill-origin', 'plot', '-o', G + '/')
with zipfile.ZipFile(f'{O}/tang-board-gerbers.zip', 'w', zipfile.ZIP_DEFLATED) as z:
    for f in sorted(os.listdir(G)): z.write(f'{G}/{f}', f)
shutil.rmtree(G)
# value -> (maker, number, may an equal part be used)
P = {'10u 16V': ('Samsung', 'CL21A106KOQNNNE', 1), '10u': ('Samsung', 'CL21A106KOQNNNE', 1), '1u': ('Samsung', 'CL05A105KA5NQNC', 1), '100n': ('Samsung', 'CL05B104KO5NNNC', 1),
     '330n': ('Murata', 'GRM155R61A334KE15D', 1), '100u 10V': ('Murata', 'GRM31CR61A107ME05L', 1), '22u': ('Samsung', 'CL21A226KOQNNNE', 1), '27p, to suit Y1': ('Murata', 'GRM1555C1H270JA01D', 1),
     '5.1k 1%': ('Yageo', 'RC0402FR-075K1L', 1), '100k': ('Yageo', 'RC0402FR-07100KL', 1), '10k': ('Yageo', 'RC0402FR-0710KL', 1), '470R': ('Yageo', 'RC0402FR-07470RL', 1),
     '27R': ('Yageo', 'RC0402FR-0727RL', 1), '12k 1%': ('Yageo', 'RC0402FR-0712KL', 1), '1M': ('Yageo', 'RC0402FR-071ML', 1), '4x 10k': ('Yageo', 'YC124-JR-0710KL', 1),
     '24 MHz': ('Abracon', 'ABM8-24.000MHZ-B2-T', 0), '100 mA': ('Bel Fuse', '0ZCM0010FF2G', 1), 'SMF5.0CA': ('any', 'SMF5.0CA', 1), 'USB-C, 5 V 3 A in': ('GCT', 'USB4105-GF-A', 0),
     'Lights, 1.25 mm': ('Molex', '53261-0571', 0), 'Micro HDMI, from the Tang Nano': ('Molex', '46765-0001', 0), 'HDMI (TV)': ('Amphenol', '10029449-111RLF', 0),
     'USB-A socket': ('Molex', '67643-0910', 0), 'Keyboard ribbon, 6 x 1.0 mm': ('TE', '84952-6', 0), 'DMP3013SFV': ('Diodes', 'DMP3013SFV-7', 0), 'ON/OFF': ('C&K', 'PTS645VL58-2 LFS', 0),
     'LTC2954CTS8-2': ('Analog Devices', 'LTC2954CTS8-2#TRMPBF', 0), 'AZ1117CH-3.3': ('Diodes', 'AZ1117CH-3.3TRG1', 0), 'TPD4E05U06DQA': ('TI', 'TPD4E05U06DQAR', 0), 'LM66100DCK': ('TI', 'LM66100DCKR', 0),
     'USB2517-JZX': ('Microchip', 'USB2517-JZX', 0), 'TPS2051CDBV': ('TI', 'TPS2051CDBVR', 0), 'USBLC6-2SC6': ('ST', 'USBLC6-2SC6', 0), '74LVC86APW': ('TI', 'SN74LVC86APWR', 1)}
HEAD = {'J3': 4, 'J4': 2, 'J15': 3, 'J16': 2}
rows = []
for r in csv.DictReader(open(f'{H}/parts-list.csv')):
    ref = r['References'].split(); n = int(r['Quantity'])
    if ref[0] in ('M1', 'M2'): continue                       # the modules: bought and plugged in by the owner
    if ref[0] in HEAD: m = ('any', f"pin header 1x{HEAD[ref[0]]}, 2.54 mm, straight", 1)
    else: m = P[r['Value']]
    note = {'J9': 'PROVISIONAL: height to be confirmed', 'SW1': 'PROVISIONAL: plunger length to be confirmed', 'J6': 'confirm: 0x01 version that fits the footprint'}.get(ref[0], '')
    rows.append([n, ' '.join(ref), r['Value'], r['Footprint'], *m[:2], 'yes' if m[2] else 'ask first', note])
rows.append([4, 'M1 M2', 'socket strip 1x20 (two under each module)', 'TangNano20K_Socket, Pico_Socket', 'any', 'socket strip 1x20, 2.54 mm, straight, 8.5 mm high', 'yes', 'solder the sockets only; modules are NOT supplied'])
with open(f'{O}/parts-one-board.csv', 'w', newline='') as f:
    w = csv.writer(f); w.writerow(['Quantity', 'References', 'Value', 'Footprint', 'Maker', 'Part number', 'Equal part allowed', 'Note']); w.writerows(rows)
run('pos', '--format', 'csv', '--units', 'mm', '--side', 'front', '--use-drill-file-origin', '-o', f'{O}/placement.csv')
have = {x['Ref'] for x in csv.DictReader(open(f'{O}/placement.csv'))}; want = {a for r in rows for a in r[1].split()}
print('parts', sum(r[0] for r in rows), 'kinds', len(rows), '| in the list, not placed:', sorted(want - have), '| placed, not in the list:', sorted(have - want))
