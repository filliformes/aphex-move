"""pitch_sim.py - reference numbers for the MS-20 / MS-10 pitch section (Filliformes, MIT).

Keyboard divider, portamento and hold, CV inputs, exponential pairs, frequency modulation, saw cores, source followers.
Component values: service manuals, MS-20 page 4 (KLM-127), MS-10 pages 5 and 6. Recipe and text: docs/circuits/pitch.md.

    python -I pitch_sim.py          prints every reference number, about a minute, 4 processes
    python -I pitch_sim.py fast     closed-form part only, a few seconds

Transistor and diode parameters are assumptions (see the document): the lines marked "spread" show what they change.
"""
import math, sys, time
import numpy as np
from multiprocessing import Pool

T0K = 300.0; VT0 = 0.02585; VT = VT0; TK = T0K
LN2 = math.log(2.0)
C2, C11 = 6200e-12, 3000e-12            # MS-20 VCO 1 (and MS-10), VCO 2
C6 = 0.22e-6
PL1 = (6.3760, -6.311e-3, 1.4521e-3, 0.451e-6)    # period law of VCO 1: S0, a, b (V), t (s)
PL2 = (6.4278, -4.381e-3, 1.2911e-3, 0.308e-6)    # and of VCO 2

# ------------------------------------------------------------------ small circuit solver: node charges, TR-BDF2, own step control
G = 2 - math.sqrt(2); KG = (-3*G*G + 4*G - 2)/(12*(2 - G))
def lexp(u):
    if u>40: e=math.exp(40.0); return e*(1+u-40), e
    if u<-60: return 0.0,0.0
    e=math.exp(u); return e,e
def qj(v,cj,m,vj=0.75,fc=0.5):
    if v<fc*vj:
        a=1-v/vj; return cj*vj/(1-m)*(1-a**(1-m)), cj*a**(-m)
    a=1-fc; q0=cj*vj/(1-m)*(1-a**(1-m)); c0=cj*a**(-m); dc=c0*m/(vj*a); d=v-fc*vj
    return q0+c0*d+0.5*dc*d*d, c0+dc*d
class Net:
    def __init__(s): s.idx={}; s.fix={}; s.R=[];s.C=[];s.D=[];s.Q=[];s.J=[];s.I=[];s.O=[]; s.names=[]; s.vt=VT
    def n(s,a):
        a=str(a)
        if a not in s.idx: s.idx[a]=len(s.names); s.names.append(a)
        return s.idx[a]
    def source(s,a,f): s.fix[s.n(a)]=f
    def r(s,a,b,x): s.R.append((s.n(a),s.n(b),1.0/x))
    def c(s,a,b,x): s.C.append((s.n(a),s.n(b),x))
    def i(s,a,b,f): s.I.append((s.n(a),s.n(b),f))       # current f flows from a to b through the source
    def d(s,a,k,Is=2.52e-9,nn=1.752,cj=2e-12,tt=4e-9,rs=0.6):
        if rs: m=f"_d{len(s.D)}"; s.r(a,m,rs); a=m
        s.D.append((s.n(a),s.n(k),Is,nn*VT,cj,tt))
    def q(s,c,b,e,pnp=False,Is=1e-14,bf=200.,br=4.,ise=0.,ne=1.5,ikf=0.1,cje=13e-12,cjc=5e-12,tf=0.6e-9,tr=60e-9,rb=50.,rc=1.5,nf=1.0):
        k=len(s.Q)
        if rb: s.r(b,f"_b{k}",rb); b=f"_b{k}"
        if rc: s.r(c,f"_c{k}",rc); c=f"_c{k}"
        s.Q.append((s.n(c),s.n(b),s.n(e),-1 if pnp else 1,Is,bf,br,ise,ne*VT,ikf,cje,cjc,tf,tr,nf*VT))
    def j(s,d,g,src,idss=4e-3,vp=-1.8,lam=0.01,cgs=4e-12,cgd=2.6e-12,isg=1e-14):
        s.J.append((s.n(d),s.n(g),s.n(src),idss,vp,lam,cgs,cgd,isg))
    def op(s,p,m,o,gbw=3e6,slew=1e6,hi=13.5,lo=-13.5,ro=75.0,vos=0.0,ib=0.0):
        k=len(s.O); a=s.n(f"_o{k}"); s.O.append((s.n(p),s.n(m),s.n(o),a,2*math.pi*gbw*30e-12,slew*30e-12,hi,lo,1/ro,vos,ib))
        s.C.append((a,s.n("0"),30e-12))
    def evalf(s,x,t):
        N=len(s.names); f=[0.0]*N; q=[0.0]*N; J=np.zeros((N,N)); Cm=np.zeros((N,N))
        for a,b,g in s.R:
            i=g*(x[a]-x[b]); f[a]+=i; f[b]-=i; J[a,a]+=g;J[b,b]+=g;J[a,b]-=g;J[b,a]-=g
        for a,b,c in s.C:
            i=c*(x[a]-x[b]); q[a]+=i; q[b]-=i; Cm[a,a]+=c;Cm[b,b]+=c;Cm[a,b]-=c;Cm[b,a]-=c
        for a,b,fn in s.I:
            i=fn(t) if callable(fn) else fn; f[a]+=i; f[b]-=i
        for a,k,Is,vt,cj,tt in s.D:
            v=x[a]-x[k]; e,de=lexp(v/vt); i=Is*(e-1)+1e-13*v; g=Is*de/vt+1e-13
            Q,c=qj(v,cj,0.4); Q+=tt*Is*(e-1); c+=tt*Is*de/vt
            f[a]+=i;f[k]-=i;J[a,a]+=g;J[k,k]+=g;J[a,k]-=g;J[k,a]-=g
            q[a]+=Q;q[k]-=Q;Cm[a,a]+=c;Cm[k,k]+=c;Cm[a,k]-=c;Cm[k,a]-=c
        for c,b,e,p,Is,bf,br,ise,vte,ikf,cje,cjc,tf,tr,vt in s.Q:
            ve=p*(x[b]-x[e]); vc=p*(x[b]-x[c])
            ee,dee=lexp(ve/vt); ec,dec=lexp(vc/VT)
            If=Is*(ee-1); gf=Is*dee/vt; Ir=Is*(ec-1); gr=Is*dec/VT
            if ikf:
                sq=math.sqrt(1+4*max(If,0)/ikf); qb=0.5*(1+sq); dqb=1/(ikf*sq)*gf if If>0 else 0.0
            else: qb=1.0; dqb=0.0
            it=(If-Ir)/qb; gmf=gf/qb-(If-Ir)*dqb/(qb*qb); gmr=-gr/qb
            ib=If/bf+Ir/br; gbe=gf/bf; gbc=gr/br
            if ise:
                e2,de2=lexp(ve/vte); ib+=ise*(e2-1); gbe+=ise*de2/vte
            ic=it-Ir/br; gcf=gmf; gcr=gmr-gr/br
            g0=1e-13; ib+=g0*(ve+vc); gbe+=g0; gbc+=g0; ic-=g0*vc; gcr-=g0
            f[c]+=p*ic; f[b]+=p*ib; f[e]-=p*(ic+ib)
            J[c,b]+=gcf+gcr; J[c,e]-=gcf; J[c,c]-=gcr
            J[b,b]+=gbe+gbc; J[b,e]-=gbe; J[b,c]-=gbc
            J[e,b]-=gcf+gcr+gbe+gbc; J[e,e]+=gcf+gbe; J[e,c]+=gcr+gbc
            Qe,ce=qj(ve,cje,0.35); Qe+=tf*If; ce+=tf*gf
            Qc,cc=qj(vc,cjc,0.33); Qc+=tr*Ir; cc+=tr*gr
            q[b]+=p*(Qe+Qc); q[e]-=p*Qe; q[c]-=p*Qc
            Cm[b,b]+=ce+cc; Cm[b,e]-=ce; Cm[b,c]-=cc; Cm[e,e]+=ce; Cm[e,b]-=ce; Cm[c,c]+=cc; Cm[c,b]-=cc
        for d,g,sr,idss,vp,lam,cgs,cgd,isg in s.J:
            vds=x[d]-x[sr]; a,b,sg=(d,sr,1) if vds>=0 else (sr,d,-1)
            vds=abs(vds); vgs=x[g]-x[b]; vo=vgs-vp; be=idss/(vp*vp)
            if vo<=0: i=gm=gd=0.0
            elif vds<vo: i=be*vds*(2*vo-vds)*(1+lam*vds); gm=2*be*vds*(1+lam*vds); gd=be*(2*vo-2*vds)*(1+lam*vds)+be*vds*(2*vo-vds)*lam
            else: i=be*vo*vo*(1+lam*vds); gm=2*be*vo*(1+lam*vds); gd=be*vo*vo*lam
            f[a]+=i;f[b]-=i
            J[a,g]+=gm;J[a,b]-=gm+gd;J[a,a]+=gd;J[b,g]-=gm;J[b,b]+=gm+gd;J[b,a]-=gd
            for n_,cg in ((sr,cgs),(d,cgd)):
                v=x[g]-x[n_]; e1,de=lexp(v/VT); i=isg*(e1-1)+1e-13*v; gg=isg*de/VT+1e-13
                f[g]+=i;f[n_]-=i;J[g,g]+=gg;J[n_,n_]+=gg;J[g,n_]-=gg;J[n_,g]-=gg
                Q=cg*v; q[g]+=Q;q[n_]-=Q;Cm[g,g]+=cg;Cm[n_,n_]+=cg;Cm[g,n_]-=cg;Cm[n_,g]-=cg
        for p,m,o,a,gm,isl,hi,lo,go,vos,ib in s.O:
            u=(x[p]-x[m]+vos)*gm/isl
            th=math.tanh(max(-50,min(50,u))); dd=gm*(1-th*th)+1e-15
            f[a]-=isl*th; J[a,p]-=dd; J[a,m]+=dd
            for lim,sg in ((hi,1),(lo,-1)):
                w=sg*(x[a]-lim)
                e,de=lexp(w/0.02); f[a]+=sg*1e-6*(e-0)*1.0; J[a,a]+=1e-6*de/0.02
            f[a]+=1e-12*x[a]; J[a,a]+=1e-12
            f[o]+=go*(x[o]-x[a]); J[o,o]+=go; J[o,a]-=go
            f[p]+=ib; f[m]+=ib
        return np.array(f),np.array(q),J,Cm
    def solve(s,x,t,rhs,wf,maxit=40):
        """solve q(x)+wf*f(x)=rhs with fixed nodes"""
        x=x.copy()
        for k,fn in s.fix.items(): x[k]=fn(t) if callable(fn) else fn
        fx=list(s.fix)
        for it in range(maxit):
            f,q,J,C=s.evalf(x,t); r=q+wf*f-rhs; M=C+wf*J
            M=M/wf; r=r/wf
            for k in fx: M[k,:]=0; M[k,k]=1; r[k]=0
            M[np.diag_indices_from(M)]+=1e-14
            dx=np.linalg.solve(M,-r); m=np.max(np.abs(dx))
            if m>0.5: dx*=0.5/m
            x+=dx
            if m<1e-7: return x,f+J@dx,q+C@dx,M,it
        return None,None,None,None,maxit
    def dc(s,x0=None,t=0,gs=(1e-2,1e-3,1e-4,1e-6,1e-8,1e-10,0)):
        x=np.zeros(len(s.names)) if x0 is None else np.array(x0,float)
        for g in gs:
            for it in range(400):
                for k,fn in s.fix.items(): x[k]=fn(t) if callable(fn) else fn
                f,q,J,C=s.evalf(x,t); f=f+g*x; J=J+g*np.eye(len(x))+1e-14*np.eye(len(x))
                for k in s.fix: J[k,:]=0;J[k,k]=1;f[k]=0
                dx=np.linalg.solve(J,-f); m=np.max(np.abs(dx))
                if m>0.3: dx*=0.3/m
                x+=dx
                if m<1e-9: break
        return x
    def run(s,x,t0,t1,h0=1e-9,hmax=1e-5,hmin=1e-13,tol=1e-3,stop=None,hits=None):
        """returns arrays t, X. stop(t,x)->True ends."""
        N=len(s.names); x=np.array(x,float)
        while len(x)<N: x=np.append(x,0.0)
        t=t0; h=h0; T=[t]; X=[x.copy()]; f,q,_,_=s.evalf(x,t)
        nrej=0
        while t<t1-1e-15:
            h=min(h,t1-t,hmax)
            if hits:
                for z in hits:
                    if t<z-1e-15<t+h: h=z-t
            xg,fg,qg,_,_=s.solve(x,t+G*h,q-0.5*G*h*f,0.5*G*h)
            ok=xg is not None
            if ok:
                w=(1-G)/(2-G)*h
                x1,f1,q1,M,_=s.solve(xg+(xg-x)*(1-G)/G,t+h,qg/(G*(2-G))-q*(1-G)**2/(G*(2-G)),w)
                ok=x1 is not None
            if ok:
                e=2*KG*(f/G-fg/(G*(1-G))+f1/(1-G))*h/w
                for k in s.fix: e[k]=0
                err=np.max(np.abs(np.linalg.solve(M,e)))/tol
                if err>1 and h>hmin: ok=False; h*=max(0.2,0.85*err**(-1/3)); nrej+=1; continue
            else:
                h*=0.25
                if h<hmin: raise RuntimeError(f"step too small at {t}")
                continue
            t+=h; x,f,q=x1,f1,q1; T.append(t); X.append(x.copy())
            h*=min(3.0,0.85*max(err,1e-3)**(-1/3))
            if stop and stop(t,x): break
        return np.array(T),np.array(X)

# ------------------------------------------------------------------ circuits
def scaled(Is, n=1.0):                                   # saturation current at temperature TK
    return Is*((TK/T0K)**3*math.exp(1.12/VT0*(1 - T0K/TK)))**(1/n)
def set_temp(t):
    global TK, VT
    TK = t; VT = VT0*t/T0K
def bjt(**k):
    d = dict(Is=scaled(1e-14), ise=scaled(3e-15, 1.35), ne=1.35, bf=200*(1 + 0.006*(TK - T0K))); d.update(k); return d
def latch(c, p, rail="p", **k):
    """threshold divider, diode-wired Q2, two-transistor latch Q3/Q4, D4 (nodes m b g a s, prefixed by p)"""
    P = lambda n: p + n; q = bjt(**k)
    c.r(rail, P("m"), 427); c.r(P("m"), "0", 427)
    c.q(P("b"), P("b"), P("m"), **q); c.q(P("g"), P("b"), P("s"), **q); c.q(P("a"), P("g"), rail, pnp=True, **q)
    c.d(P("a"), P("b"), Is=scaled(2.52e-9, 1.752))
def crossings(t, v, level=10.5):
    k = np.where((v[1:] > level) & (v[:-1] <= level))[0]
    return np.array([t[i] + (level - v[i])/(v[i+1] - v[i])*(t[i+1] - t[i]) for i in k])
def start_latched(c, node="s", v=9.0):
    """dc with the saw node held: the latch comes up closed, so the run opens with a real reset"""
    k = c.idx[node]; c.fix[k] = v; x = c.dc(); del c.fix[k]; return x

def job_core(a):
    """bare core with an ideal sink: period, levels, flyback"""
    tag, I, C, temp, kw = a; set_temp(temp)
    c = Net(); c.source("0", 0.); c.source("p", 15.); c.source("p18", 18.); latch(c, "", **kw)
    c.c("p", "s", C); c.r("s", "dr", 10e3); c.i("dr", "0", I); c.c("dr", "0", 3e-12)
    c.j("p18", "s", "f"); c.r("f", "0", 10e3)
    x = start_latched(c); T0 = C*6.4/I
    t, X = c.run(x, 0, 3.4*T0, h0=1e-10, hmax=T0/50, tol=2e-3)
    s = X[:, c.idx["s"]]; tc = crossings(t, s); P = tc[-1] - tc[-2]
    n = t > tc[-2] + 0.3*P; lo, hi = s[n].min(), s[n].max()
    i0 = np.argmin(np.where(n, s, 99)); i1 = i0 + np.argmax(s[i0:]); u = np.interp([lo + .1*(hi - lo), lo + .9*(hi - lo)], s[i0:i1+1], t[i0:i1+1])
    return tag, I, C, temp, P, lo, hi, u[1] - u[0]

def job_vco(a):
    """whole VCO: op-amp, matched pair, clamp diode, cascode JFET, drain resistor, core. db = base voltage difference (pitch up)"""
    tag, cv, Rin, db, C, Rd = a; set_temp(T0K)
    c = Net(); c.source("0", 0.); c.source("p", 15.); c.source("p18", 18.); latch(c, "")
    c.c("p", "s", C); c.r("s", "dr", Rd); c.j("dr", "0", "k", idss=1e-3, vp=-0.8, lam=0.02)
    c.j("p18", "s", "f"); c.r("f", "0", 10e3)
    c.source("cv", cv); c.r("cv", "sj", Rin); c.i("0", "sj", 6.79e-9)
    c.op("0", "sj", "oa", slew=13e6, ro=100.); c.c("sj", "oa", 100e-12); c.r("oa", "e", 10e3); c.d("e", "0")
    c.r("0", "br", 98.); c.source("vo", db); c.r("vo", "bo", 98.)
    q = dict(bf=400., ikf=0.05, cje=8e-12, cjc=4e-12, rb=100., rc=5.); c.q("sj", "br", "e", **q); c.q("k", "bo", "e", **q)
    I = min(cv/Rin*math.exp(db/VT), 1.1e-3 if Rd < 2e4 else 3e-4); T0 = C*6.4/I
    x = start_latched(c, v=10.5); t, X = c.run(x, 0, 3.2*T0 + 3e-6, h0=1e-10, hmax=T0/50, tol=2e-3)
    tc = crossings(t, X[:, c.idx["s"]]); return tag, cv, Rin, db, C, Rd, (1/(tc[-1] - tc[-2]) if len(tc) > 1 else float("nan"))

def job_pull(a):
    """two cores on one +15 V rail: detuned by x, how far does one reset move the other"""
    x, esr, rreg = a; set_temp(T0K); f0 = 1046.5
    c = Net(); c.source("0", 0.); c.source("reg", 15.); c.r("reg", "p", rreg)
    for k in "AB":
        c.r("p", "u"+k, esr); c.c("u"+k, "0", 10e-6); c.r("p", "w"+k, 0.05); c.c("w"+k, "0", 0.1e-6)      # C4, C3 and C9, C10
    for k, I, C in (("A", f0/25.27*1e-6, C2), ("B", f0/51.77*1e-6/(1 + x), C11)):
        latch(c, k); c.c("p", k+"s", C); c.i(k+"s", "0", I); c.c(k+"s", "0", 6e-12)
    for k in "AB": c.fix[c.idx[k+"s"]] = 7.8
    y = c.dc()
    for k in "AB": del c.fix[c.idx[k+"s"]]
    t, X = c.run(y, 0, 1.04/f0, h0=1e-9, hmax=0.012/f0, tol=3e-4)
    g = [[q for q in crossings(t, X[:, c.idx[k+"s"]]) if q > 0.5/f0][0] for k in "AB"]
    return x, g[0], g[1], X[t > 0.5/f0, c.idx["p"]].min()

def job_sync(a):
    """100 pF from the PNP base of VCO 1's latch to the PNP base of VCO 2's: does VCO 2, at v, reset, and to what level"""
    v, dest = a; set_temp(T0K); f0 = 1046.5
    c = Net(); c.source("0", 0.); c.source("p", 15.)
    for k, I, C in (("A", f0/25.27*1e-6, C2), ("B", f0/51.77*1e-6, C11)):
        latch(c, k); c.c("p", k+"s", C); c.i(k+"s", "0", I); c.c(k+"s", "0", 6e-12)
    c.c("Ag", "cx", 100e-12); c.r("cx", "B"+dest, 100.); kB = c.idx["Bs"]
    for k in "AB": c.fix[c.idx[k+"s"]] = 7.8
    y = c.dc()
    for k in "AB": del c.fix[c.idx[k+"s"]]
    t, X = c.run(y, 0, 0.9/f0, h0=1e-9, hmax=0.02/f0, tol=2e-3); y = X[-1].copy(); v0 = y[kB]; t0 = t[-1]
    c.fix[kB] = lambda q: v0 + (v - v0)*min(1, (q - t0)/2e-5)
    t, X = c.run(y, t0, t0 + 3e-5, h0=1e-9, hmax=2e-6, tol=2e-3); del c.fix[kB]
    t, X = c.run(X[-1], t[-1], 1.06/f0, h0=1e-9, hmax=3e-6, tol=1e-3)
    z = crossings(t, X[:, c.idx["As"]])[0]; g = lambda q: float(np.interp(q, t, X[:, kB]))
    return v, dest, g(z - 1e-6), g(z + 4e-6)

def job_key(a):
    """trigger detector, hold gate, portamento capacitor. ev = list of (time, volts at node 1); held = start voltage of C6"""
    name, ev, held, T, VR10 = a; set_temp(T0K)
    def drive(t):
        v = ev[0][1]
        for z, b in ev:
            if t >= z: v = b if t > z + 1e-6 else v + (b - v)*(t - z)/1e-6
        return v
    c = Net(); c.source("0", 0.); c.source("p", 15.); c.source("n", -15.); c.source("1", drive)
    c.r("1", "i4", 2940.); c.r("i4", "0", 4270.); c.op("i4", "o4", "o4"); c.r("o4", "48", 680.); c.r("48", "49", VR10)
    c.j("49", "g23", "cv"); c.c("cv", "0", C6); c.r("48", "g23", 10e6); c.c("g23", "0", 100e-12)
    c.q("g23", "20", "e13", bf=200.); c.r("20", "e13", 100e3); c.r("e13", "0", 4700.); c.r("e13", "n", 6800.)
    c.c("1", "x", 1e-9); c.r("x", "b16", 68e3); c.r("b16", "c16", 3.3e6); c.c("b16", "c16", 22e-12); c.r("c16", "p", 6800.)
    c.q("c16", "b16", "0", bf=250.); c.c("c16", "b15", 22e-9); c.r("b15", "0", 100e3)
    c.r("p", "e15", 100e3); c.r("p", "e14", 100e3); c.c("e15", "e14", 1e-6)
    c.q("31", "b15", "e15", pnp=True); c.q("32", "0", "e14", pnp=True); c.r("31", "n", 47e3); c.r("32", "n", 47e3); c.d("32", "20"); c.d("31", "20")
    c.r("1", "m13", 100e3); c.c("m13", "0", 5e-12); c.r("p", "ref", 33e3); c.r("ref", "0", 1e3)
    c.op("ref", "m13", "o13"); c.r("o13", "y", 47e3); c.d("y", "20")
    c.r("o13", "17", 1e6); c.c("17", "0", 10e-9); c.r("17", "q5", 1e6); c.op("q5", "0", "trg"); c.r("trg", "q5", 10e6); c.c("q5", "0", 5e-12)
    c.d("trg", "z"); c.r("z", "21", 4300.); c.r("21", "0", 2700.)
    x = c.dc(t=-1.0); x[c.idx["cv"]] = held; hits = [e[0] for e in ev[1:]] + [e[0] + 1e-6 for e in ev[1:]]
    t, X = c.run(x, -2e-3, T, h0=1e-8, hmax=2.5e-4, tol=1.5e-2, hits=hits)
    v = X[:, c.idx["cv"]]; trg = X[:, c.idx["21"]] > 2.5; st = float(np.interp(0, t, v)); tgt = ev[-1][1]*4270/7210
    k = np.where(trg[1:] != trg[:-1])[0]; edges = [(round(float(t[i])*1e3, 2), "up" if trg[i+1] else "down") for i in k if t[i] > 0]
    if tgt < 0.5: return name, "after release the held pitch moves %.2f cents" % (1200*math.log2(v[-1]/st)), edges
    j = np.where(np.abs(v - st) > 0.05*abs(tgt - st) + 1e-3)[0]; j = j[t[j] > 0]; e = np.where(np.abs(v/tgt - 1) > 0.003)[0]
    return name, ("pitch leaves at %.1f ms" % (t[j[0]]*1e3) if len(j) else "same pitch") + (", within 5 cents at %.1f ms" % (t[e[-1]+1]*1e3) if len(e) and e[-1]+1 < len(t) else ""), edges

def run_job(a): return a[0](a[1])

# ------------------------------------------------------------------ closed forms and the recipe itself
def cents(a, b): return 1200*math.log2(a/b)
def taper_a(x): return x/3 if x <= 0.6 else 0.2 + 2*(x - 0.6)
def ladder(VR4, rs=None, sh=None, n=37, V=15.0, first=403.):
    """KBD CV for each key when it is the highest one down. first = 403 (MS-20) or 427 (MS-10, 32 keys)"""
    if rs is None: rs = [first if k % 2 == 1 else 830. - first for k in range(1, n)] + [403.]
    par = 0 if first == 403. else 1; sh = sh if sh is not None else [61900.]*(n + 1)
    Z = 1/(1/(VR4 + 68e3) + 1/(2940. + 4270.)); att = V*4270/7210; out = [0.]*n
    for k in range(n, 0, -1):
        att *= Z/(rs[k-1] + Z); out[k-1] = att; Z += rs[k-1]
        if k % 2 == par and k > 1: Z = Z*sh[k]/(Z + sh[k])
    return np.array(out)
def solve2(f, x, d=(1.0, 1e-3)):
    x = np.array(x, float)
    for _ in range(30):
        r = np.array(f(x)); J = np.zeros((2, 2))
        for i in range(2): y = x.copy(); y[i] += d[i]; J[:, i] = (np.array(f(y)) - r)/d[i]
        dx = np.linalg.solve(J, -r); x += dx
        if np.max(np.abs(dx/np.array(d))) < 1e-6: break
    return x
def cal_keyboard(rs=None, sh=None):
    """service procedure 7-3: VR4 and VR3 so that C4 = 2 C3 and C4 = 8 C1"""
    f = lambda q: (lambda v: [(v[36] + q[1])/(v[24] + q[1]) - 2, (v[36] + q[1])/(v[0] + q[1]) - 8])(ladder(q[0]*1e3, rs, sh))
    q = solve2(f, [45., 0.]); return q[0]*1e3, q[1]
def f_of_I(I, C, P):
    L = math.log2(max(I, 1e-9)/42e-6); return I/(C*(P[0] + L*(P[1] + P[2]*L)) + P[3]*I)
def f_vco(cv, R, other, vos, trim, C, P, Ioff=6.79e-9):
    return f_of_I(((cv*(1 - 100*(1/R + 1/other)) - vos)/R + Ioff)*2**trim, C, P)
KEYF = [130.8128*2**(k/12) for k in range(37)]                   # what the 37 keys give at 8'
def cal_vco(cv, R, other, C, P, Ioff=6.79e-9):
    """service procedure 7-2: high C and low C exact at 8'"""
    f = lambda q: [cents(f_vco(cv[k], R, other, q[0]*1e-3, q[1], C, P, Ioff), KEYF[k]) for k in (36, 0)]
    q = solve2(f, [0., 0.], (1e-2, 1e-3)); return q[0]*1e-3, q[1]
R_BASE = 1.0                                                      # ohms: base current in 100 ohms, base spreading, high injection
def f_recipe(cv, Rin, db, C, P, Rd=10e3):
    """the C recipe: exact exponential, one correction for the base resistances, current ceiling, period law"""
    I1 = cv/Rin + 6.79e-9; u = db/VT0; I = I1*math.exp(u); I = I1*math.exp(u - (min(I, 1.3e-3) - I1)*R_BASE/VT0)
    Rx = Rd + 450; lo = 8.02; hi = 14.34                    # volts above the effective foot (-0.55 V) of the drain resistor
    if I*Rx <= lo: return f_of_I(I, C, P)
    x = min(I*Rx, hi); return 1/(C*(hi - x)/I + Rx*C*math.log(x/lo) + 0.4e-6)
def pot_v(x, Rs, Rl=100., V=15.):                                 # wiper of a 100k linear pot between the rails, through Rs into Rl
    return V*(2*x - 1)*Rl/(Rs + Rl + 1e5*x*(1 - x))
def typed(vcv, o1, o2, which, u=0.0):
    """control lines of the document, in float32: cycles per 88.2 kHz sample. o = scale, 0 lowest to 3"""
    f = np.float32; g1, g2 = f(1.25*2**o1), f(1.25*2**o2); v = f(vcv)*(f(1) - f(1e-4)*(g1 + g2))
    G_, vos, tr, K, S0, a, b, t = (g1, -4.174e-3, -.0190, 546.84, 6.3760, -6.311e-3, 1.4521e-3, .03978) if which == 1 else (g2, -3.060e-3, -.0535, 264.60, 6.4278, -4.381e-3, 1.2911e-3, .02717)
    I1 = (v - f(vos))*G_ + f(6.79e-3); I = I1*f(2)**(f(u) + f(tr)); I = I*(f(1) - (I - I1)*f(3.868e-5))
    m, e = math.frexp(float(I)); m1 = f(2*m - 1); L = f(e - 1) + m1*(f(1.3465) - f(0.3465)*m1) - f(5.3923)
    return float(I/(f(K)*(f(S0) + L*(f(a) + f(b)*L)) + f(t)*I))
def oct_(v): return v/(VT0*LN2)
def ms10_pitch(x):
    """MS-10 PITCH: 1.5 M in series with 10 M across two diodes, into the virtual ground of IC1. Octaves"""
    vt = 15*(2*x - 1); rs = 1.5e6 + 1e5*x*(1 - x); a, b = 0., abs(vt)
    for _ in range(80):
        m = .5*(a + b); i = m/10e6 + 2.52e-9*(math.exp(min(m/(1.752*VT0), 60)) - math.exp(-m/(1.752*VT0)))
        if m + i*rs > abs(vt): b = m
        else: a = m
    return math.copysign(oct_((abs(vt) - a)/rs*110e3*100/5210), vt)
def follower(hi, lo, idss=4e-3, vp=-1.8, vd=18., rl=9e3, lam=0.01):
    p = (np.arange(400) + .5)/400
    def fol(vg, vc):
        a, b = vg - 3, vg - vp
        for _ in range(60):
            m = .5*(a + b); o = max(vg - m - vp, 0)
            if idss/vp**2*o*o*(1 + lam*(vd - m)) > m/10e3 + (m - vc)/rl: a = m
            else: b = m
        return m
    vc = 11.4
    for _ in range(6): vc += 1.9*np.mean([fol(hi - (hi - lo)*x, vc) - vc for x in p[::8]])
    top, mid, bot = (fol(q, vc) - vc for q in (hi, .5*(hi + lo), lo)); return top, bot, mid - .5*(top + bot), vc

FS2 = 88200.
def blep4(d):
    """4-point step residual (Pekonen 2014, eq. 3.2). d = time from the step to the next sample, in samples, 0..1"""
    return (d*(0.00029 + d*(0.00737 + d*(0.00617 + d*0.03871))), 0.05254 + d*(0.18783 + d*(0.22663 + d*(0.14955 - d*0.11656))),
            -0.5 + d*(0.62351 + d*(0.02409 + d*(-0.31670 + d*0.11656))), -0.05254 + d*(0.18839 + d*(-0.25816 + d*(0.16102 - d*0.03871))))
def blep2(d): return (0., d*d/2, -(1 - d)**2/2, 0.)
def saw(f1, n, kern=blep4, vpp=5.83, sync_to=None, eq=True):
    """recipe oscillator, as the C loop would run it. With sync_to, returns VCO 2 at sync_to Hz synced to f1"""
    y = np.zeros(n + 4); p1 = 0.1234; p2 = 0.377; d1 = f1/FS2; d2 = (sync_to or 0)/FS2
    for i in range(n):
        p1 += d1; w1 = p1 >= 1
        if w1: p1 -= 1; e = p1/d1
        if sync_to:
            if w1:
                q = p2 + d2*(1 - e)
                if q >= 1:
                    q -= 1
                    if kern:
                        r = kern(min(q/d2 + e, 1.0))
                        for j in range(4): y[i+j] += vpp*r[j]
                if kern:
                    r = kern(e)
                    for j in range(4): y[i+j] += vpp*q*r[j]
                p2 = e*d2
            else:
                p2 += d2
                if p2 >= 1:
                    p2 -= 1
                    if kern:
                        r = kern(p2/d2)
                        for j in range(4): y[i+j] += vpp*r[j]
            y[i+2] += vpp*(.5 - p2)
        else:
            if w1 and kern:
                r = kern(e)
                for j in range(4): y[i+j] += vpp*r[j]
            y[i+2] += vpp*(.5 - p1)
    y = y[:n]
    if eq: y = 1.55*y - 0.275*(np.roll(y, 1) + np.roll(y, -1))
    return y
def spectrum(y): return np.abs(np.fft.rfft(y*np.kaiser(len(y), 20)))
def worst_alias(y, f0, top=20000.):
    Y = spectrum(y); f = np.arange(len(Y))*FS2/len(y); m = f < top
    for h in range(int(FS2/2/f0) + 2): m &= np.abs(f - h*f0) > 14*FS2/len(y)
    a1 = max(Y[np.abs(f - h*f0) < 6*FS2/len(y)].max() for h in range(1, 4)); return 20*math.log10(Y[m].max()/a1)

def closed_form():
    print("== A. Keyboard (MS-20: R33-R35, VR4, IC4a) ==")
    VR4, off = cal_keyboard(); cv = ladder(VR4) + off
    print("A1 calibrated: VR4 %.1fk, IC5 offset %+.2f mV; KBD CV at C1 C2 C3 C4 = %s V" % (VR4/1e3, off*1e3, np.round(cv[[0, 12, 24, 36]], 4)))
    e = [cents(cv[k], cv[36]/2**((36 - k)/12)) for k in range(37)]; print("A2 error of the divider with ideal parts: %.2f to %.2f cents; VR4 end to end stretches 3 octaves by %.0f cents" % (min(e), max(e), cents(ladder(1e5)[0]/ladder(1e5)[36], ladder(0)[0]/ladder(0)[36])))
    v = ladder(46.1e3, n=32, first=427.); print("A3 MS-10, 32 keys: lowest F %.4f V, top C %.4f V" % (v[0], v[31]))
    print("== B. Tuning after the service procedure (cents, at the four C keys, then the worst key) ==")
    for nm, C, P, R0, oth, sc in (("VCO1", C2, PL1, 2e5, 4e5, ("32'", "16'", "8'", "4'")), ("VCO2", C11, PL2, 4e5, 2e5, ("16'", "8'", "4'", "2'"))):
        for io in (6.79e-9, 0.):
            vos, tr = cal_vco(cv, R0, oth, C, P, io); out = []
            for j, s in enumerate(sc):
                R = 8e5/2**j; er = [cents(f_vco(cv[k], R, oth, vos, tr, C, P, io), KEYF[k]*R0/R) for k in range(37)]
                out.append("%s %s worst %.1f" % (s, " ".join("%+.1f" % er[k] for k in (0, 12, 24, 36)), max(er, key=abs)))
            print("B1 %s %s offset trim %+.1f mV, pitch trim %+.0f cents | " % (nm, "as drawn     " if io else "without R202 ", vos*1e3, tr*1200) + " | ".join(out))
    rng = np.random.default_rng(1); E = []; nom = np.array([403. if k % 2 else 427. for k in range(1, 37)] + [403.]); S = []
    tol = lambda n, t: 1 + t*np.clip(rng.normal(0, .5, n), -1, 1)
    for _ in range(150):
        rs, sh = list(nom*tol(37, .01)), list(61900*tol(38, .01)); q = cal_keyboard(rs, sh); c = ladder(q[0], rs, sh) + q[1]
        E.append([cents(c[k], c[36]/2**((36 - k)/12)) for k in range(37)]); r = 1e5*tol(8, .001)
        S.append([cents(r[:2].sum()/2, r[:1].sum()), cents(r[:2].sum()*2, r[:4].sum()), cents(r[:2].sum()*4, r.sum())])
    E = np.array(E); print("B2 spread between calibrated units, 1 %% keyboard parts: %.1f cents rms per key, one semitone step %.1f rms, worst key of a unit (95 %%) %.1f; scale ladder 0.1 %%: %.1f cents rms" % (E.std(), np.diff(E, axis=1).std(), np.percentile(np.abs(E).max(1), 95), np.array(S).std()))
    print("B3 VCO 2 scale from 16' to 2' pulls VCO 1 by %.1f cents (R46); R207 through R46: %.2f cents at C1" % (cents(1 - 100/1e5, 1 - 100/8e5), cents(1.048 + 15/22e6*100, 1.048)))
    g = 1/2e5 + 1/4e5; n3 = 15/22e6/(g + 1/22e6); print("B4 nothing plugged into the KBD CV jack (R207 alone, both VCOs at 8'): VCO 1 at %.1f Hz" % f_of_I(n3/2e5 + 6.79e-9, C2, PL1))
    for w in (1, 2): print("B5 recipe typed in float32, VCO%d, cents at C1 C2 C3 C4, lowest scale first: " % w + " | ".join(" ".join("%+.1f" % cents(typed(8.3883*2**(-m), o if w == 1 else 2, 1 if w == 1 else o, w)*FS2, 1046.502*2**(o - m - (2 if w == 1 else 1))) for m in (3, 2, 1, 0)) for o in range(4)))
    x = np.float32(1.0485); q = np.float32(1 - math.exp(-1/(0.4402*44100))); b = np.float32(8.3883)
    for _ in range(44100*12): x += q*(b - x)
    print("B6 float32 glide written as v += g (target - v), 440 ms, C1 to C4: stops %.1f cents short" % cents(float(b), float(x)))
    print("== C. Exponential inputs ==")
    k = 1.1*100/5210
    for T in (290., 300., 310.): print("C1 FREQ and TOTAL, knob at 10: %.4f octave per volt at %.0f K" % (k/(VT0*T/300*LN2), T))
    ld = lambda x: (lambda w: w/(1 + w*(1 - w)))(taper_a(x))
    print("C2 knob 0.2 0.4 0.5 0.6 0.8 1.0 -> oct/V " + " ".join("%.3f" % (ld(x)*k/(VT0*LN2)) for x in (.2, .4, .5, .6, .8, 1.)) + "; sum clips at %.1f V input (%.1f octaves)" % (13.5/1.1, 13.5*100/5210/(VT0*LN2)))
    print("C3 MASTER TUNE +-%.0f cents; VCO pitch trims +-%.0f cents" % (1200*oct_(15*110e3/10e6*100/5210), 1200*oct_(pot_v(1., 470e3))))
    print("C4 VCO 2 PITCH, travel 0 .1 .25 .4 .5 .6 .75 .9 1 -> cents " + " ".join("%+.0f" % (1200*oct_(pot_v(x, 75e3))) for x in (0, .1, .25, .4, .5, .6, .75, .9, 1)))
    print("C5 MS-10 PITCH, travel .5 .51 .52 .55 .6 .75 1 -> cents " + " ".join("%+.0f" % (1200*ms10_pitch(x)) for x in (.5, .51, .52, .55, .6, .75, 1)))
    print("== D. Portamento and hold ==")
    print("D1 time constant at travel 0 .1 .3 .5 .6 .8 1: " + " ".join("%.1f" % (1e3*(905 + 2e6*taper_a(x))*C6) for x in (0, .1, .3, .5, .6, .8, 1)) + " ms")
    tau = (905 + 2e6)*C6
    for a, b, n in ((1.048, 8.385, "C1 to C4"), (8.385, 1.048, "C4 to C1"), (2.096, 4.192, "octave up"), (4.192, 2.096, "octave down")):
        g = lambda t: b + (a - b)*math.exp(-t/tau); z = tau*math.log(abs(a - b)/(b*abs(2**(math.copysign(5, a - b)/1200) - 1)))
        print("D2 %-11s knob at 10: half of the interval in pitch after %.0f ms, one time constant leaves %+.0f cents, within 5 cents after %.2f s" % (n, 1e3*tau*math.log((a - b)/(math.sqrt(a*b) - b)), cents(g(tau), b), z))
    for i in (50e-12, 1e-9): print("D3 held pitch with %.0f pA of leakage: %.2f mV/s, %.2f cents/s at C1, %.2f at C4" % (i*1e12, 1e3*i/C6, cents(1.048 - i/C6, 1.048), cents(8.385 - i/C6, 8.385)))
    print("== E. Source follower and C1, C12 ==")
    for a, b, n in ((13.80, 7.43, "VCO1"), (13.85, 7.43, "VCO2")):
        t, bo, m, vc = follower(a, b); print("E1 %s node after the capacitor: top %+.3f V, foot %+.3f V, %.3f Vpp, bend %+.0f mV at mid ramp" % (n, t, bo, t - bo, m*1e3))
    q = [follower(13.8, 7.43, i, v) for i, v in ((2.6e-3, -1.5), (6.5e-3, -2.5))]; print("E1 spread over 2SK30A-GR: %.3f to %.3f Vpp; 1 V of ripple on the +18 V line gives %.1f mV" % (q[1][0] - q[1][1], q[0][0] - q[0][1], 1e3*(follower(13.8, 7.43, vd=19.)[3] - follower(13.8, 7.43)[3])))
    tc = 10e-6*(9000 + 412); print("E2 coupling: tau %.0f ms, corner %.2f Hz; sag at mid ramp %.1f %% of the swing at 32.7 Hz, %.1f %% at 130.8 Hz" % (tc*1e3, 1/(2*math.pi*tc), *(100/(8*f*tc) for f in (32.7, 130.8))))
    print("== F. Anti-aliased saw at 88.2 kHz (worst alias below 20 kHz, dB under the strongest harmonic) ==")
    n = 1 << 15
    for f in (523.3, 2093.1, 4186.3, 8372.9): print("F1 %6.0f Hz: naive %.0f, 2-point %.0f, 4-point %.0f" % (f, *(worst_alias(saw(f, n, k_), f) for k_ in (None, blep2, blep4))))
    f = 1000.3; Y = spectrum(saw(f, n)); fr = np.arange(len(Y))*FS2/n; pk = lambda h: Y[np.abs(fr - h*f) < 6*FS2/n].max()
    print("F2 treble of the 4-point saw with the three taps, against an ideal ramp, at 5 10 15 20 kHz: " + " ".join("%+.2f" % (20*math.log10(pk(h)*h/pk(1))) for h in (5, 10, 15, 20)) + " dB")
    for a, b in ((440.3, 1187.), (1046.6, 2793.8)): print("F3 VCO 2 at %.0f Hz synced to %.0f Hz: naive %.0f, 2-point %.0f, 4-point %.0f" % (b, a, *(worst_alias(saw(a, n, k_, sync_to=b), a) for k_ in (None, blep2, blep4))))

def simulated():
    I0 = (1.3e-6, 5.2e-6, 21e-6, 42e-6, 84e-6, 336e-6)
    J = [(job_core, ("VCO1", I, C2, T0K, {})) for I in I0] + [(job_core, ("VCO2", I, C11, T0K, {})) for I in (1.3e-6, 5.2e-6, 42e-6, 336e-6)]
    J += [(job_core, ("warm", 42e-6, C2, 320., {})), (job_core, ("warm", 5.2e-6, C2, 320., {}))]
    J += [(job_core, (n, 42e-6, C2, T0K, k)) for n, k in (("hFE 400", dict(bf=400.)), ("slow saturation", dict(tr=240e-9)), ("small junctions", dict(cje=6e-12, cjc=3e-12)))]
    nc = len(J); mv = 1e-3
    J += [(job_vco, a) for a in (("VCO1", 1.048, 2e5, 0., C2, 10e3), ("VCO1", 8.385, 2e5, 0., C2, 10e3), ("VCO1", 8.385, 1e5, 0., C2, 10e3), ("VCO1", 8.385, 1e5, -80*mv, C2, 10e3), ("VCO1", 8.385, 1e5, 17.9*mv, C2, 10e3), ("VCO1", 8.385, 1e5, 40*mv, C2, 10e3),
          ("VCO1", 8.385, 1e5, 100*mv, C2, 10e3), ("VCO2", 8.385, 1e5, 17.9*mv, C11, 10e3), ("MS10", 8.385, 1e5, 17.9*mv, C2, 33e3), ("MS10", 8.385, 1e5, 40*mv, C2, 33e3), ("MS10", 8.385, 1e5, 80*mv, C2, 33e3))]
    nv = len(J); J += [(job_pull, a) for a in ((-0.03, 2., .5), (0.0018, 2., .5), (0.004, 2., .5), (0.004, 6., 1.), (-0.03, 6., 1.))]
    npl = len(J); J += [(job_sync, a) for a in ((13.4, "g"), (11., "g"), (8.2, "g"), (11., "b"))]; ns = len(J)
    v = ladder(46.1e3)*7210/4270; g = v*4270/7210
    J += [(job_key, a) for a in (("press C2, C2 held before ", [(0, 0.), (0, v[12])], g[12], .02, 10.), ("press C4, C1 held before ", [(0, 0.), (0, v[36])], g[0], .02, 10.), ("release C1               ", [(0, v[0]), (0, 0.)], g[0], .015, 10.), ("release C4               ", [(0, v[36]), (0, 0.)], g[36], .015, 10.),
          ("overlap, one semitone up ", [(0, v[12]), (0, v[13])], g[12], .02, 10.), ("overlap, one octave up   ", [(0, v[12]), (0, v[24])], g[12], .02, 10.), ("overlap, three octaves dn", [(0, v[36]), (0, v[0])], g[36], .02, 10.), ("2 ms gap between two keys", [(0, v[12]), (0, 0.), (2e-3, v[14])], g[12], .02, 10.))]
    with Pool(4) as p: R = p.map(run_job, J, chunksize=1)
    print("== G. Saw core (simulated) ==")
    nom = R[3]
    for r in R[:nc]:
        tag, I, C, T, P, lo, hi, tr = r; s = "G1 %-15s I %6.1f uA: %8.2f Hz, foot %.3f V, top %.3f V, flyback 10-90 %% %.2f us, I T / C = %.4f V" % (tag, I*1e6, 1/P, lo, hi, tr*1e6, P*I/C)
        if tag in ("VCO1", "VCO2"): s += ", period law off by %+.1f cents" % cents(f_of_I(I, C, PL1 if C == C2 else PL2), 1/P)
        elif tag == "warm": z = [q for q in R[:6] if q[1] == I][0]; s += " -> %.2f cents per degree" % (cents(z[4], P)/20)
        else: s = s.replace("G1", "G2 spread") + " -> %+.0f cents" % cents(nom[4], P)
        print(s)
    print("== H. Whole VCO (simulated) against the recipe ==")
    for tag, cv, Rin, db, C, Rd, f in R[nc:nv]:
        fr = f_recipe(cv, Rin, db, C, PL1 if C == C2 else PL2, Rd); print("H1 %s CV %.3f V into %.0fk, base %+6.1f mV (%+.2f oct): %8.1f Hz, recipe %8.1f Hz, %+.1f cents" % (tag, cv, Rin/1e3, db*1e3, oct_(db), f, fr, cents(fr, f)))
    print("== I. Coupling through the +15 V rail (simulated) ==")
    pl = R[nv:npl]
    for e, far, near in ((2., pl[0], pl[1:3]), (6., pl[4], pl[3:4])):
        TB = far[2]/(1 - .03)
        for x, a, b, rail in near: print("I1 capacitor resistance %.0f ohm: rail dips to %.3f V; gap between resets %+.2f us, VCO 2 displaced by %+.3f us = %.2f cents" % (e, rail, (b - a)*1e6, (b - TB*(1 + x))*1e6, 1200/LN2*abs(b - TB*(1 + x))/TB))
    print("== J. Hard sync, 100 pF from the base of Q4 (simulated) ==")
    for v0, d, a, b in R[npl:ns]: print("J1 into the %s: VCO 2 at %.2f V goes to %.2f V" % ({"g": "base of Q9 ", "b": "base of Q10"}[d], a, b))
    print("== K. Keys, hold and trigger (simulated) ==")
    for n, s, e in R[ns:]: print("K1 %s: %s; TRIG OUT edges (ms) %s" % (n, s, e))

if __name__ == "__main__":
    t0 = time.time(); closed_form()
    if "fast" not in sys.argv: simulated()
    print("done in %.0f s" % (time.time() - t0))
