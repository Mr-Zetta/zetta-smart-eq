from PIL import Image, ImageDraw
import numpy as np, glob, os, json
res={}
def runs(idx):
    out=[];s=None
    for v in idx:
        if s is None: s=v; p=v
        elif v==p+1: p=v
        else: out.append((s,p)); s=v; p=v
    if s is not None: out.append((s,p))
    return out
pts=[31,63,125,250,500,1000,2000,4000,8000,16000]
for p in sorted(glob.glob('/home/claude/sonible/smart eq zetta wave test/photos/*.png')):
    if os.path.getsize(p)==0: continue
    img=Image.open(p).convert('RGB'); im=np.asarray(img).astype(int)
    R,G,B=im[...,0],im[...,1],im[...,2]
    mask=(R>170)&(G>170)&(B>170)&(abs(R-B)<25)&(abs(R-G)<25)
    cols={}
    for x in range(2,955):
        yy=np.where(mask[190:600,x])[0]+190
        if len(yy)==0 or len(yy)>14: continue
        rs=[r for r in runs(list(yy)) if r[1]-r[0]<=6]
        if rs: cols[x]=[(a+b)/2 for a,b in rs]
    seedx=min(cols,key=lambda x:abs(x-300))
    track={}
    def go(rng):
        prev=None; px=None
        for x in rng:
            if x not in cols: continue
            c=cols[x]
            if prev is None: y=min(c,key=lambda v:abs(v-400))
            else:
                y=min(c,key=lambda v:abs(v-prev))
                if abs(y-prev)>8+4*abs(x-px): continue
            track[x]=y; prev=y; px=x
    go(range(seedx,955)); go(range(seedx,1,-1))
    xs=np.array(sorted(track)); ys=np.array([track[x] for x in xs])
    f=100*10**((xs-233)/333.5); db=(400-ys)/11.08
    name=os.path.basename(p)[:-4]
    res[name]={'f':f.tolist(),'db':db.tolist()}
    print(f"{name:16s} n={len(xs):4d}", ' '.join(f"{np.interp(np.log10(q),np.log10(f),db):+5.1f}" for q in pts))
    d=ImageDraw.Draw(img)
    for x,y in zip(xs,ys): d.point((x,y),fill=(255,0,0))
    img.save('/tmp/ov_'+name.replace(' ','_')+'.png')
json.dump(res,open('/tmp/sonible_curves.json','w'))
