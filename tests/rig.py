"""rig.py - load Aphex's real dsp.so (x86 build, tests/build.sh) and drive it like the Schwung host: 44.1 kHz, 128 frames, int16 stereo.
    from rig import *; s = Synth('/s/classic.so'); s.set('lpf_cut', 0.8); s.on(60, 100); y = s.render(200)    # blocks -> float [n,2]
One process per variant of the module. Line-in: s.audio_in = float array, fed block by block.   Author: Filliformes, MIT"""
import ctypes as C, numpy as np, os, math
FS, N = 44100, 128
HP = [('api_version',C.c_uint32),('sample_rate',C.c_int),('frames',C.c_int),('mem',C.POINTER(C.c_uint8)),('out_off',C.c_int),('in_off',C.c_int)]
LOG=C.CFUNCTYPE(None,C.c_char_p); SEND=C.CFUNCTYPE(C.c_int,C.POINTER(C.c_uint8),C.c_int); CLK=C.CFUNCTYPE(C.c_int); BPM=C.CFUNCTYPE(C.c_float)
RCV=C.CFUNCTYPE(C.c_int,C.c_void_p); POS=C.CFUNCTYPE(C.c_double)
class Host(C.Structure):
    _fields_=HP+[('log',LOG),('msi',SEND),('mse',SEND),('clk',CLK),('m1',C.c_void_p),('m2',C.c_void_p),('m3',C.c_void_p),('get_bpm',BPM),('inj',SEND),('rcv',RCV),('pos',POS),('pad',C.c_void_p*16)]
VP,CP,IP=C.c_void_p,C.c_char_p,C.POINTER(C.c_int16)
class SynApi(C.Structure):
    _fields_=[('v',C.c_uint32),('create',C.CFUNCTYPE(VP,CP,CP)),('destroy',C.CFUNCTYPE(None,VP)),('midi',C.CFUNCTYPE(None,VP,CP,C.c_int,C.c_int)),('set',C.CFUNCTYPE(None,VP,CP,CP)),
              ('get',C.CFUNCTYPE(C.c_int,VP,CP,C.c_char_p,C.c_int)),('err',C.CFUNCTYPE(C.c_int,VP,C.c_char_p,C.c_int)),('render',C.CFUNCTYPE(None,VP,IP,C.c_int))]
class _Mod:
    def __init__(self, so, mdir, sym, api, cfg='{}', bpm=120.0, quiet=True):
        self.mem=(C.c_uint8*65536)(); self.bpm=bpm; self.audio_in=None; self._pos=0; h=self.host=Host(); h.api_version=2; h.sample_rate=FS; h.frames=N
        h.mem=C.cast(self.mem,C.POINTER(C.c_uint8)); h.out_off=256; h.in_off=2304
        h.log=LOG(lambda m: None if quiet else print('log', m)); h.msi=SEND(lambda p,n:n); h.mse=SEND(lambda p,n:n); h.clk=CLK(lambda:0); h.get_bpm=BPM(lambda:self.bpm); h.inj=SEND(lambda p,n:n); h.rcv=RCV(lambda p:0); h.pos=POS(lambda:0.0)
        self.lib=C.CDLL(so); fn=getattr(self.lib,sym); fn.restype=C.POINTER(api); fn.argtypes=[C.POINTER(Host)]; self.api=fn(C.byref(h)).contents
        self.i=self.api.create(mdir.encode(), cfg.encode()); assert self.i, 'create_instance returned NULL'
        self.buf=(C.c_int16*(2*N))()
    def set(self,k,v): self.api.set(self.i,k.encode(),(v if isinstance(v,str) else repr(float(v)) if isinstance(v,float) else str(v)).encode())
    def get(self,k,n=65536):
        b=C.create_string_buffer(n); r=self.api.get(self.i,k.encode(),b,n); return b.value.decode(errors='replace') if r>=0 else None
    def midi(self,*b,source=0): self.api.midi(self.i,bytes(b),len(b),source)
    def on(self,n,v=100,ch=0): self.midi(0x90|ch,n,v)
    def off(self,n,ch=0): self.midi(0x80|ch,n,0)
    def _in(self):
        if self.audio_in is None: return
        x=np.zeros((N,2)); s=np.asarray(self.audio_in[self._pos:self._pos+N]); s=s if s.ndim==2 else np.stack([s,s],1); x[:len(s)]=s; self._pos+=N
        a=(np.clip(x,-1,1)*32767).astype(np.int16).tobytes(); C.memmove(C.addressof(self.mem)+2304,a,len(a))
class Synth(_Mod):
    def __init__(self,so,mdir='/tmp',**k): super().__init__(so,mdir,'move_plugin_init_v2',SynApi,**k)
    def render(self,blocks):
        out=np.empty((blocks*N,2))
        for b in range(blocks): self._in(); C.memset(self.buf,0,4*N); self.api.render(self.i,self.buf,N); out[b*N:(b+1)*N]=np.frombuffer(self.buf,np.int16).reshape(N,2)/32768.0
        return out
# ---- signals and measures
def sine(f,sec,amp=0.5): return amp*np.sin(2*np.pi*f*np.arange(int(sec*FS))/FS)
def noise(sec,amp=0.3,seed=1): return amp*np.random.default_rng(seed).uniform(-1,1,int(sec*FS))
def db(v): return 20*np.log10(np.maximum(np.abs(v),1e-12))
def rms(x): return float(np.sqrt(np.mean(np.square(x))))
def spectrum(x): w=np.blackman(len(x)); return np.fft.rfftfreq(len(x),1/FS), 2*np.abs(np.fft.rfft(x*w))/w.sum()
def level_at(x,f,bw=3):
    F,S=spectrum(x); i=int(round(f*len(x)/FS)); return float(S[max(0,i-bw):i+bw+1].max())
def harmonics(x,f0,n=9): return [float(db(level_at(x,f0*k)/level_at(x,f0))) for k in range(1,n+1) if f0*k<FS/2]
def inharmonic(x,f0,lo=20,hi=20000):
    """strongest line that is not a multiple of f0, dB re the strongest harmonic, and its frequency"""
    F,S=spectrum(x); k=np.round(F/f0); near=np.abs(F-k*f0)<6*FS/len(x); m=(~near)&(F>lo)&(F<hi); i=np.argmax(np.where(m,S,0)); return float(db(S[i]/S[(F>lo)].max())), float(F[i])
def pitch(x,lo=30,hi=5000):
    F,S=spectrum(x); m=(F>=lo)&(F<=hi); i=np.argmax(np.where(m,S,0)); a,b,c=np.log(S[i-1:i+2]+1e-20); return float((i+.5*(a-c)/(a-2*b+c))*FS/len(x))
def clicks(x):
    """largest second difference, and where: compare with the same signal without the event"""
    d=np.abs(np.diff(x if x.ndim==1 else x[:,0],2)); i=int(np.argmax(d)); return float(d[i]), i
def cents(a,b): return 1200*math.log2(a/b)
