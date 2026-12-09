import numpy as np, json, subprocess, os, sys
d=json.load(open('/tmp/work/data.json'))
grid=20*2**(np.arange(120)/12); rng=(grid>=30)&(grid<=16000)
MAP={'909 snare':3,'acoustic quitar':26,'acoustick kick':1,'bass 1':13,'cello':31,'clap':3,'club kick':1,'hihat':5,
     'house kick':1,'kick909':1,'pad':18,'piano':23,'string bass':32,'synth bass':15,'synth lead saw':17,'synth':19,
     'viola':30,'violin':29,'vocal':35}
D='/home/claude/sonible/smart eq zetta wave test/sounds/'
T='/home/claude/zetta-smart-eq/build/plugin_test_artefacts/Release/plugin_test'
env=dict(os.environ,ZETTA_RESP='1',ZETTA_LEARN_SECONDS=os.environ.get('LS','8'))
E=[];Z=[]
for n,idx in MAP.items():
    out=subprocess.run(['xvfb-run','-a',T,str(idx),D+n.replace('quitar','guitar')+'.wav'],capture_output=True,text=True,env=env).stdout
    r=np.array([float(l.split()[2]) for l in out.splitlines() if l.startswith('RESP')])
    c=np.array(d[n]["c"])[:120]
    a=r-r[rng].mean(); b=c-c[rng].mean()
    m=np.array(d[n]['m'])[:120]; ms=np.array([m[max(0,i-2):i+3].mean() for i in range(120)])
    st=rng&(ms>ms[rng].max()-45)
    a=r-r[st].mean(); b=c-c[st].mean()
    e=np.sqrt(np.mean((a-b)[st]**2)); z=np.sqrt(np.mean(b[st]**2))
    E.append(e);Z.append(z)
    print(f"{n:16s} ours={e:4.2f} dB   (no-EQ baseline={z:4.2f})")
print(f"(error measured only where the sound has energy)\nMEAN ours={np.mean(E):.2f}  baseline={np.mean(Z):.2f}")
