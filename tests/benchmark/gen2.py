import numpy as np, json
d=json.load(open('/tmp/work/data.json'))
grid=20*2**(np.arange(121)/12)
def sm(a,r): return np.array([a[max(0,i-r):i+r+1].mean() for i in range(len(a))])
def after(n):
    v=d[n]; m=sm(np.array(v['m']),2); return m+np.array(v['c']), m
SRC={'Kick':['acoustick kick','club kick','house kick','kick909'],'Snare':['909 snare'],'Clap':['clap'],
     'HiHat':['hihat'],'Bass':['bass 1'],'Synth Bass':['synth bass'],'Synth Lead':['synth lead saw'],'Synth Pad':['pad'],
     'Synth Poly':['synth'],'Piano':['piano'],'Acoustic Guitar':['acoustic quitar'],'Cello':['cello'],'Viola':['viola'],
     'Violin':['violin'],'Double Bass':['string bass'],'Lead Vocal High':['vocal']}
pts=20*2**(np.arange(61)/6)  # 1/3 octave 20 Hz .. 20.5 kHz
out={}
for k,files in SRC.items():
    curves=[];masks=[]
    for f in files:
        v=d[f]; m=sm(np.array(v['m']),6); a=m+np.array(v['c']); a=a-a.max(); m2=sm(np.array(v['m']),2)   # normalize each so max = 0
        curves.append(a); masks.append(m2>m2.max()-45)
    A=np.mean(curves,0); A-=A.max()
    vals=np.interp(np.log2(pts),np.log2(grid),A)
    mk=np.any(masks,0)
    act=grid[mk]; lo,hi=float(act.min()),float(act.max())
    out[k]=(vals,lo,hi)
    print(f"// {k}: from {', '.join(files)}  (energy {lo:.0f}-{hi:.0f} Hz)")
    print("{ "+", ".join(f"{{{p:.0f}, {v:.1f}f}}" for p,v in zip(pts,vals) if p<=20000)+" }")
