import cv2,numpy as np,glob,json,collections
fs=sorted(glob.glob('a-*.png')); BG=np.array([207,206,213])
def boxes(g):
    line=(np.abs(g.astype(int)-BG[None,None]).sum(2)<12)|(g.sum(2)<740)
    k=np.ones((7,7),np.uint8); er=cv2.morphologyEx(line.astype(np.uint8),cv2.MORPH_OPEN,k)
    n,l,s,c=cv2.connectedComponentsWithStats(er,connectivity=4)
    return line,[tuple(s[i][:4]) for i in range(1,n) if s[i][4]>200]
def digit(g,b):
    x,y,w,h=b; q=cv2.cvtColor(g[y:y+h,x:x+w],cv2.COLOR_BGR2GRAY); ys,xs=np.where(q<120); q=q[ys.min():ys.max()+1,xs.min():xs.max()+1]; return cv2.resize(q,(10,14)).astype(float)
g=cv2.imread(fs[0]); _,bx=boxes(g); bx.sort(); T=[digit(g,b) for b in bx]; assert len(T)==8
res=[];hist=collections.Counter()
for n,f in enumerate(fs):
    g=cv2.imread(f); line,bx=boxes(g); assert len(bx)==8,(n+1,bx)
    d=[int(np.argmin([np.abs(digit(g,b)-t).sum() for t in T]))+1 for b in bx]
    if sorted(d)!=list(range(1,9)): print('digits',n+1,d)
    B={k:b for k,b in zip(d,bx)}; m=line.astype(np.uint8).copy()
    for x,y,w,h in bx: m[y:y+h,x:x+w]=0
    nc,l,st,_=cv2.connectedComponentsWithStats(m,connectivity=4)
    up={};edges=[];fb=None;car=None
    touch=collections.defaultdict(list)
    for k,(x,y,w,h) in B.items():
        for xx in range(x,x+w):
            if y>0 and l[y-1,xx]: touch[l[y-1,xx]].append((k,'T',xx-x))
            if y+h<l.shape[0] and l[y+h,xx]: touch[l[y+h,xx]].append((k,'B',xx-x))
    for c,t in touch.items():
        tops=[k for k,s,o in t if s=='T']; bots=[(k,o) for k,s,o in t if s=='B']
        off=[k for k,o in bots if o>12]
        if off:
            if len(t)!=2 or len(tops)!=1: print('fb?',n+1,t)
            fb=(off[0],tops[0]); continue
        if not tops:
            car=sorted(k for k,o in bots); continue
        for k,o in bots:
            for q in tops: edges.append((k,q))
    if car is None: car=[k for k in B if k not in [e[0] for e in edges]]; 
    mods=collections.defaultdict(list)
    for a,b in edges: mods[b].append(a)
    def depth(k): return 1+max([depth(q) for q in mods[k]] or [0])
    ch=max(depth(k) for k in car); hist[(ch,len(car))]+=1
    if set(car)&{e[0] for e in edges} or set(car)|{e[0] for e in edges}!=set(range(1,9)): print('check',n+1,car,edges)
    x0=min(b[0] for b in bx); y1=max(b[1] for b in bx)
    res.append(dict(n=n+1,car=sorted(car),edges=sorted(edges),fb=fb,chain=ch,pos={k:((B[k][0]-x0)/ (B[8][2]+7 if False else 28),(y1-B[k][1])/28) for k in B}))
for c in range(8,0,-1): print(c,[hist[(c,k)] for k in range(1,9)])
print(res[8]); print([r['n'] for r in res if r['fb'] is None])
json.dump(res,open('../algo.json','w'))
