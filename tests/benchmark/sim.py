import numpy as np, json
d=json.load(open('/tmp/work/data.json'))
grid=20*2**(np.arange(121)/12); rng=(grid>=30)&(grid<=16000)
def sm(a,r): return np.array([a[max(0,i-r):i+r+1].mean() for i in range(len(a))]) if r>0 else a.copy()
SRC={'Kick':['acoustick kick','club kick','house kick','kick909'],'Snare':['909 snare'],'Clap':['clap'],
     'HiHat':['hihat'],'Bass':['bass 1'],'Synth Bass':['synth bass'],'Synth Lead':['synth lead saw'],'Synth Pad':['pad'],
     'Synth Poly':['synth'],'Piano':['piano'],'Acoustic Guitar':['acoustic quitar'],'Cello':['cello'],'Viola':['viola'],
     'Violin':['violin'],'Double Bass':['string bass'],'Lead Vocal High':['vocal']}
def strongmask(m): return (m>m[rng].max()-45)&(grid>=25)&(grid<=18000)
def target(files,R):
    A=[]
    for f in files:
        m=sm(np.array(d[f]['m']),R); a=m+np.array(d[f]['c']); A.append(a-a.max())
    return np.mean(A,0)
def predict(T,f,R,post=1):
    mr=np.array(d[f]['m']); m=sm(mr,R); st=strongmask(sm(mr,2))
    des=np.where(st,T-m,np.nan); des=des-np.nanmean(des)
    idx=np.where(st)[0]; lo,hi=idx.min(),idx.max()
    des[:lo]=des[lo]; des[hi+1:]=des[hi]
    des=np.nan_to_num(des); des=np.clip(des,-10,10); return sm(des,post)
def err(c,f):
    s=np.array(d[f]['c']); a=c-c[rng].mean(); b=s-s[rng].mean(); return np.sqrt(np.mean((a-b)[rng]**2))
for R in (2,3,4,6):
    e=[]
    for k,files in SRC.items():
        T=target(files,R)
        for f in files: e.append(err(predict(T,f,R),f))
    lo=[]
    K=SRC['Kick']
    for f in K: lo.append(err(predict(target([o for o in K if o!=f],R),f,R),f))
    print(f"R={R} in-sample mean={np.mean(e):.2f}  kick LOO={np.mean(lo):.2f} ({' '.join(f'{x:.1f}' for x in lo)})")
K=SRC['Kick']
for R in (4,6,8):
  for kf in (0.5,0.6,0.7,0.8,1.0):
    lo=[err(kf*predict(target([o for o in K if o!=f],R),f,R),f) for f in K]
    print(f"R={R} k={kf} kick LOO={np.mean(lo):.2f} ({' '.join(f'{x:.1f}' for x in lo)})")
print("--- compression tests (R=6) ---")
def comp(c,L): return L*np.tanh(c/L) if L else c
R=6
for L in (None,8,6,5,4,3):
    lo=[err(comp(predict(target([o for o in K if o!=f],R),f,R),L),f) for f in K]
    cl=err(comp(predict(target(['909 snare'],R),'clap',R),L),'clap')
    # cross: violin target on viola and viola on violin, cello on string bass
    cr=[err(comp(predict(target([a],R),b,R),L),b) for a,b in [('violin','viola'),('viola','violin'),('cello','string bass'),('string bass','cello'),('synth','pad'),('pad','synth'),('bass 1','synth bass'),('synth bass','bass 1')]]
    print(f"L={L} kickLOO={np.mean(lo):.2f} clap(snare tgt)={cl:.2f} cross={np.mean(cr):.2f}")
print("baseline cross", np.mean([err(np.zeros(121),b) for b in ['viola','violin','string bass','cello','pad','synth','synth bass','bass 1']]), "clap", err(np.zeros(121),'clap'))
print("--- target extra smoothing S + compression L ---")
def tgtS(files,S): T=target(files,R); return sm(T,S)
pairs=[('violin','viola'),('viola','violin'),('cello','string bass'),('string bass','cello'),('synth','pad'),('pad','synth'),('bass 1','synth bass'),('synth bass','bass 1')]
for S in (0,3,6,9):
  for L in (None,4,3):
    lo=[err(comp(predict(tgtS([o for o in K if o!=f],S),f,R),L),f) for f in K]
    cl=err(comp(predict(tgtS(['909 snare'],S),'clap',R),L),'clap')
    cr=[err(comp(predict(tgtS([a],S),b,R),L),b) for a,b in pairs]
    ins=np.mean([err(comp(predict(tgtS(fs,S),f,R),L),f) for k,fs in SRC.items() for f in fs])
    print(f"S={S} L={L} kickLOO={np.mean(lo):.2f} clap={cl:.2f} cross={np.mean(cr):.2f} insample={ins:.2f}")
