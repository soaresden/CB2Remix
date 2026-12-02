# Build a test disc for the emulator: data track patched with the chosen features, audio tracks from pal.bin.
# usage: python3 tools/dev/mkcfg.py TAG unlock,special,...,options,radar   -> $CB2_WORK/m_TAG.bin/.cue
# needs in $CB2_WORK: pal_t1.bin (data track of the original, raw 2352), pal.bin + pal.cue (original bin/cue)
import os, sys
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, 'tools')); sys.path.insert(0, os.path.join(ROOT, 'remix'))
CHD = os.environ.get('CB2_CHD', '/home/user/work/cb2/pal.chd')          # the player's original PAL disc (never in the repo)
WORK = os.environ.get('CB2_WORK', '/home/user/work/cb2')
# usage: mkcfg.py tag feat,feat,...   -> /home/user/work/cb2/m_<tag>.bin/.cue (data track patched, audio from pal.bin)
import cb2disc, modular
tag, feats = sys.argv[1], [f for f in sys.argv[2].split(',') if f]
O = cb2disc.Disc(CHD); pkg = modular.load(os.path.join(ROOT, 'remix', 'cb2remix_mods.json.gz'))
m = modular.apply(O, pkg, feats)
T = cb2disc.Disc(os.path.join(WORK, 'pal_t1.bin')); cb2disc.write_patched(T, m, os.path.join(WORK, f'm_{tag}.bin'))
cue = open(os.path.join(WORK, 'pal.cue')).read().split('\n')
out = [f'FILE "m_{tag}.bin" BINARY'] + cue[1:3] + ['FILE "pal.bin" BINARY'] + cue[3:]
open(os.path.join(WORK, f'm_{tag}.cue'), 'w').write('\n'.join(out)); print(tag, len(m), 'secteurs')
