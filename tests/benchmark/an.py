import numpy as np, json, glob, os
from scipy.io import wavfile
D='/home/claude/sonible/smart eq zetta wave test/sounds/'
C=json.load(open('/tmp/sonible_curves.json'))
grid=20*2**(np.arange(121)/12)
def spec(path):
    sr,x=wavfile.read(path)
    dt=x.dtype; x=x.astype(float)
    if x.ndim>1: x=x.mean(1)
    x/= (float(np.iinfo(dt).max) if np.issubdtype(dt,np.integer) else 1.0)
    N=8192; hop=1024; w=np.hanning(N)
    P=[];R=[]
    for s in range(0,len(x)-N,hop):
        fr=x[s:s+N]; rms=10*np.log10(np.mean(fr**2)+1e-20)
        if rms<-60: continue
        m=np.abs(np.fft.rfft(fr*w))*4/N; P.append(m**2); R.append(rms)
    P=np.array(P);R=np.array(R)
    avg=P[R>=R.max()-25].mean(0)
    fb=np.arange(len(avg))*sr/N
    out=[]
    for g in grid:
        lo,hi=g/2**(1/24),g*2**(1/24); sel=(fb>=lo)&(fb<=hi)
        v=avg[sel].mean() if sel.any() else np.interp(g,fb,avg)
        out.append(10*np.log10(v+1e-20))
    return sr,np.array(out)
def smooth(a,r):
    return np.array([a[max(0,i-r):i+r+1].mean() for i in range(len(a))])
res={}
for name in sorted(C):
    sr,m=spec(D+name.replace('quitar','guitar')+'.wav')
    c=np.interp(np.log10(grid),np.log10(C[name]['f']),C[name]['db'])
    res[name]={'m':m.tolist(),'c':c.tolist(),'sr':sr}
json.dump(res,open('/tmp/work/data.json','w'))
print('ok', len(res), res[name]['sr'])
