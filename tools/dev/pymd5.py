# JS = Python check, Python side: md5 of the patched sectors for 3 feature sets (compare with jsmods.js)
import os, sys
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, 'tools')); sys.path.insert(0, os.path.join(ROOT, 'remix'))
CHD = os.environ.get('CB2_CHD', '/home/user/work/cb2/pal.chd')          # the player's original PAL disc (never in the repo)
import hashlib
import cb2disc, modular
O=cb2disc.Disc(CHD); pkg=modular.load(os.path.join(ROOT, 'remix', 'cb2remix_mods.json.gz'))
for feats in [['unlock','special','hardmirror','riders','outfits','max','air','ramming','bam','progress','skipq','crew','rear','news','hplive','options','radar','speedo','camview','ridersel','boardlist','touches','sign'], ['crew','rear','news','hplive','options','radar','speedo','camview','ridersel','boardlist','touches','sign'], ['unlock','special','hardmirror','riders','outfits','max','air','ramming','bam','progress','skipq']]:
    m=modular.apply(O,pkg,feats); h=hashlib.md5()
    for k in sorted(m): v=m[k]; h.update(v[1] if isinstance(v,tuple) else v)
    print('+'.join(feats), len(m), h.hexdigest())
