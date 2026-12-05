# Rebuild remix/cb2remix_mods.json.gz: re-runs every module's ops() / merge() on top of the stored package.
# Run it after ANY change in remix/*.py. usage: CB2_CHD=/path/pal.chd python3 tools/dev/build_package.py
import os, sys
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, 'tools')); sys.path.insert(0, os.path.join(ROOT, 'remix'))
CHD = os.environ.get('CB2_CHD', '/home/user/work/cb2/pal.chd')          # the player's original PAL disc (never in the repo)
import cb2disc, modular, crew, rear
O = cb2disc.Disc(CHD)
P = os.path.join(ROOT, 'remix', 'cb2remix_mods.json.gz')
pkg = modular.load(P)
import boardmax; print('maxfix', boardmax.fix_label_y(pkg['ops']['max']))
print('maxdown', boardmax.fix_down(pkg['ops']['max']))
# v81: no rider MAX in the Big Air Master (TM.BIN; OMT.BIN is the Big Air contest: its hook back)
_omt = ['w', '/OMT.BIN', 0x80063c58 - 0x8005AEA8, 0x00431021, 0x0C00A576]
if not any(op[0] == 'w' and op[1] == '/OMT.BIN' and op[2] == _omt[2] for op in pkg['ops']['max']): pkg['ops']['max'].append(_omt); print('max OMT rétabli')
_n = len(pkg['ops']['max']); pkg['ops']['max'] = [op for op in pkg['ops']['max'] if not (op[0] == 'w' and op[1] == '/TM.BIN' and op[2] == 0x80063c38 - 0x8005AEA8)]
print('max sans TM', _n - len(pkg['ops']['max']))
import maxanim; pkg['ops']['max'] = maxanim.merge(O, pkg['ops']['max']); print('maxanim ok')
import bamstop; pkg['ops']['bam'] = bamstop.merge(O, pkg['ops']['bam']); print('bamstop ok')
import bamlive; pkg['ops']['bam'] = bamlive.merge(O, pkg['ops']['bam']); print('bamlive ok')
import bamjump; pkg['ops']['bam'] = bamjump.merge(O, pkg['ops']['bam']); print('bamjump ok')
import maxlabel; pkg['ops']['max'] = maxlabel.merge(O, pkg['ops']['max']); print('maxlabel ok')
import skipq
pkg['ops']['skipq'] = [op for op in pkg['ops']['skipq'] if not (op[0]=='w' and op[2]+0x8000F800 in skipq.SELECT_SITES)] + skipq.select_ops(O.read_file('/SCES_009.92'))
pkg['ops']['skipq'] = [op for op in pkg['ops']['skipq'] if not (op[0] == 'w' and (skipq.TX <= op[2] + 0x8000F800 < skipq.TX_END or op[2] + 0x8000F800 == skipq.TX_SITE))] + skipq.text_ops(O.read_file('/SCES_009.92'))
pkg['ops']['skipq'] = [op for op in pkg['ops']['skipq'] if not (op[0] == 'w' and op[1] == '/SBC1.BIN' and (skipq.SK2 <= op[2] + 0x8005AEA8 < skipq.SK2_END or op[2] + 0x8005AEA8 in [skipq.SK2_SITE, skipq.SK2_SITE2]))] + skipq.try2_ops(O.read_file('/SBC1.BIN')); print('skipq', len(pkg['ops']['skipq']))
import snowtod; pkg['ops']['riders'] = snowtod.merge(O, pkg['ops']['riders']); print('snow', sum(1 for op in pkg['ops']['riders'] if op[0]=='sec'))
import voices; pkg['ops']['riders'] = voices.merge(O, pkg['ops']['riders']); print('voices', sum(1 for op in pkg['ops']['riders'] if op[0]=='sec'))
import endvoice; pkg['ops']['riders'] = endvoice.merge(O, pkg['ops']['riders']); print('endvoice', sum(1 for op in pkg['ops']['riders'] if op[0]=='sec'))
c = crew.ops(O); print('crew ops', len(c))
import bossout; pkg['ops']['riders'] = bossout.tex_merge(O, pkg['ops']['riders']); print('tex ok')
pkg['ops']['crew'] = c
pkg['ops']['rear'] = rear.ops(O)
import news; pkg['ops']['news'] = news.ops(O); print('news', len(pkg['ops']['news']))
import hplive; pkg['ops']['hplive'] = hplive.ops(O); print('hplive', len(pkg['ops']['hplive']))
import struct
for op in pkg['ops']['progress']:
    if op[0] == 'append':
        bb = bytearray.fromhex(op[2]); i = bb.find(struct.pack('<I', 0x36D62000))
        if i >= 0: struct.pack_into('<I', bb, i, 0x36D64000); op[2] = bb.hex(); print('progress buffer moved')
import wearprev   # v79: the hidden outfits' preview buffers moved off the switches' block
for op in pkg['ops']['outfits']:
    if op[0] == 'append' and op[1] == '/MAIN_SEL.BIN':
        _old = bytes.fromhex(op[2]); _wb, _ = wearprev.block(); assert len(_old) == 2 + len(_wb); op[2] = (_old[:2] + _wb).hex(); print('wearprev', hex(wearprev.BUF[0]))
import radar; pkg['ops']['radar'] = radar.ops(O, crew.ALIASV, crew.BASEV, crew.MODESV, crew.FBD, crew.ICON_X, crew.ICON_Y, crew.ICON_CLUT_X, crew.ICON_CLUT_Y, [crew.face_op(), crew.icons_op()]); print('radar', len(pkg['ops']['radar']))
import speedo; pkg['ops']['speedo'] = speedo.ops(O); print('speedo', len(pkg['ops']['speedo']))
import camview; pkg['ops']['camview'] = camview.ops(O); print('camview', len(pkg['ops']['camview']))
import ridersel; pkg['ops']['ridersel'] = ridersel.ops(O); print('ridersel', len(pkg['ops']['ridersel']))
import boardlist; pkg['ops']['boardlist'] = boardlist.ops(O); print('boardlist', len(pkg['ops']['boardlist']))
import touches; pkg['ops']['touches'] = touches.ops(O); print('touches', len(pkg['ops']['touches']))
import options; pkg['ops']['options'] = options.ops(O, pkg); print('options', len(pkg['ops']['options']))
import titlesign; pkg['ops']['sign'], pkg['ops']['sign_r'] = titlesign.ops(O, pkg); print('sign', len(pkg['ops']['sign']), len(pkg['ops']['sign_r']))
pkg['features'] = [{'id': f, 'fr': a, 'en': b, 'dfr': cc, 'den': d} for f, a, b, cc, d in modular.FEATURES]
modular.save(pkg, P); print(len(pkg['ops']['rear']))
