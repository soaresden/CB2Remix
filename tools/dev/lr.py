# Minimal libretro front end (Beetle PSX) used to test the Remix: Emu().load(cue), run(frames, buttons, buttons2), shot(png),
# save/loadst(state), ram_bytes(e), ram_write(e, [(addr, bytes)]), e.rec = [] to record audio. Env: CB2_CORE, CB2_EMU.
# minimal libretro frontend for testing
import ctypes as C, os, sys
from PIL import Image
import numpy as np
CORE=os.environ.get('CB2_CORE','/usr/lib/x86_64-linux-gnu/libretro/mednafen_psx_libretro.so')   # libretro Beetle PSX (mednafen_psx)
class GameInfo(C.Structure): _fields_=[('path',C.c_char_p),('data',C.c_void_p),('size',C.c_size_t),('meta',C.c_char_p)]
class Var(C.Structure): _fields_=[('key',C.c_char_p),('value',C.c_char_p)]
ENV=C.CFUNCTYPE(C.c_bool,C.c_uint,C.c_void_p)
VID=C.CFUNCTYPE(None,C.c_void_p,C.c_uint,C.c_uint,C.c_size_t)
AUD=C.CFUNCTYPE(None,C.c_int16,C.c_int16)
AUDB=C.CFUNCTYPE(C.c_size_t,C.c_void_p,C.c_size_t)
POLL=C.CFUNCTYPE(None)
INP=C.CFUNCTYPE(C.c_int16,C.c_uint,C.c_uint,C.c_uint,C.c_uint)
LOGF=C.CFUNCTYPE(None,C.c_int,C.c_char_p)
# joypad ids
B,Y,SELECT,START,UP,DOWN,LEFT,RIGHT,A,X,L,R,L2,R2=0,1,2,3,4,5,6,7,8,9,10,11,12,13
# PSX: B=Cross, A=Circle, Y=Square, X=Triangle
CROSS,CIRCLE,SQUARE,TRIANGLE,L1,R1=B,A,Y,X,L,R
class Emu:
    def __init__(s,opts=None):
        s.lib=C.CDLL(CORE)
        s.fmt=0; s.frame=None; s.buttons=set(); s.buttons2=set()
        s.opts={}
        if opts: s.opts.update(opts)
        s._keep=[]
        EMU=os.environ.get('CB2_EMU','/home/user/work/emu').encode(); s.sysdir=C.c_char_p(EMU+b'/sys'); s.savedir=C.c_char_p(EMU+b'/save')   # sys: PSX BIOS (scph5502.bin)
        def env(cmd,data):
            cmd&=0xffff
            if cmd==9: C.cast(data,C.POINTER(C.c_char_p))[0]=s.sysdir.value; return True
            if cmd==31: C.cast(data,C.POINTER(C.c_char_p))[0]=s.savedir.value; return True
            if cmd==10: s.fmt=C.cast(data,C.POINTER(C.c_int))[0]; return True
            if cmd==15:
                v=C.cast(data,C.POINTER(Var))[0]
                if v.key in s.opts: v.value=s.opts[v.key]; C.cast(data,C.POINTER(Var))[0]=v; return True
                return False
            if cmd==3: C.cast(data,C.POINTER(C.c_bool))[0]=True; return True
            return False
        def vid(data,w,h,pitch):
            if not data: return
            if s.fmt==1:
                a=np.ctypeslib.as_array(C.cast(data,C.POINTER(C.c_uint8)),(h*pitch,)).reshape(h,pitch)[:, :w*4].reshape(h,w,4)
                s.frame=a[:,:,[2,1,0]].copy()
            else:
                a=np.ctypeslib.as_array(C.cast(data,C.POINTER(C.c_uint16)),(h*pitch//2,)).reshape(h,pitch//2)[:,:w].astype(np.uint32)
                r=((a>>11)&31)<<3; g=((a>>5)&63)<<2; b=(a&31)<<3
                s.frame=np.stack([r,g,b],-1).astype(np.uint8)
        def inp(port,dev,idx,id):
            bs = s.buttons if port==0 else (s.buttons2 if port==1 else set())
            if dev==1:
                if id==256: return sum(1<<k for k in bs)
                return 1 if id in bs else 0
            return 0
        s.rec=None
        def audb(d,n):
            if s.rec is not None: s.rec.append(bytes(C.string_at(d,n*4)))
            return n
        s.cbs=[ENV(env),VID(vid),AUD(lambda l,r:None),AUDB(audb),POLL(lambda:None),INP(inp)]
        L=s.lib
        L.retro_set_environment(s.cbs[0]); L.retro_init()
        L.retro_set_video_refresh(s.cbs[1]); L.retro_set_audio_sample(s.cbs[2]); L.retro_set_audio_sample_batch(s.cbs[3])
        L.retro_set_input_poll(s.cbs[4]); L.retro_set_input_state(s.cbs[5])
        L.retro_get_memory_data.restype=C.c_void_p; L.retro_get_memory_size.restype=C.c_size_t
        L.retro_serialize_size.restype=C.c_size_t
    def load(s,path):
        gi=GameInfo(path.encode(),None,0,None)
        ok=s.lib.retro_load_game(C.byref(gi)); assert ok,'load failed'
        s.lib.retro_set_controller_port_device(0,1); s.lib.retro_set_controller_port_device(1,1)
    def run(s,n=1,buttons=(),buttons2=()):
        s.buttons=set(buttons); s.buttons2=set(buttons2)
        for _ in range(n): s.lib.retro_run()
        s.buttons=set(); s.buttons2=set()
    def press(s,b,hold=3,after=12):
        s.run(hold,[b] if isinstance(b,int) else b); s.run(after)
    def ram(s):
        p=s.lib.retro_get_memory_data(2); n=s.lib.retro_get_memory_size(2)
        return (C.c_uint8*n).from_address(p)
    def r32(s,a): m=s.ram(); a&=0x1fffff; return int.from_bytes(bytes(m[a:a+4]),'little')
    def r16(s,a): m=s.ram(); a&=0x1fffff; return int.from_bytes(bytes(m[a:a+2]),'little')
    def r8(s,a): return s.ram()[a&0x1fffff]
    def w8(s,a,v): s.ram()[a&0x1fffff]=v
    def w16(s,a,v): m=s.ram(); a&=0x1fffff; m[a]=v&255; m[a+1]=v>>8&255
    def w32(s,a,v): m=s.ram(); a&=0x1fffff; m[a:a+4]=list(v.to_bytes(4,'little'))
    def shot(s,fn):
        if s.frame is not None: Image.fromarray(s.frame).save(fn)
    def save(s,fn):
        n=s.lib.retro_serialize_size(); b=(C.c_uint8*n)(); assert s.lib.retro_serialize(b,C.c_size_t(n)); open(fn,'wb').write(bytes(b))
    def loadst(s,fn):
        d=open(fn,'rb').read(); b=(C.c_uint8*len(d)).from_buffer_copy(d); assert s.lib.retro_unserialize(b,C.c_size_t(len(d)))
def vram_png(e,fn,mode='4'):
    """dump VRAM as 1024x512 16bit image"""
    p=e.lib.retro_get_memory_data(3); n=e.lib.retro_get_memory_size(3)
    a=np.ctypeslib.as_array(C.cast(p,C.POINTER(C.c_uint16)),(512*1024,)).reshape(512,1024).astype(np.uint32)
    r=(a&31)<<3; g=((a>>5)&31)<<3; b=((a>>10)&31)<<3
    Image.fromarray(np.stack([r,g,b],-1).astype(np.uint8)).save(fn)
    return a
# ---- RAM through save states (this core does not expose its RAM to the frontend)
def _state(e):
    n = e.lib.retro_serialize_size(); b = (C.c_uint8 * n)(); assert e.lib.retro_serialize(b, C.c_size_t(n)); return bytearray(b)
def _ramoff(st):
    k = st.find(bytes([13]) + b'MainRAM.data8'); return k + 1 + 13 + 4
def ram_bytes(e):
    st = _state(e); o = _ramoff(st); return bytes(st[o:o + 0x200000])
def ram_write(e, writes):
    """writes: [(addr, bytes)] -> applied through a save state"""
    st = _state(e); o = _ramoff(st)
    for a, b in writes: st[o + (a & 0x1fffff):o + (a & 0x1fffff) + len(b)] = b
    buf = (C.c_uint8 * len(st)).from_buffer(st); assert e.lib.retro_unserialize(buf, C.c_size_t(len(st)))
def r16s(m, a): return int.from_bytes(m[a & 0x1fffff:(a & 0x1fffff) + 2], 'little')
