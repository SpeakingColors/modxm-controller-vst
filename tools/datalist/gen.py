import json,re,csv
d=json.load(open('tables.json'))
tabs=[o for o in d if 'rows' in o and len(o['rows'][0]) in (10,14) and o['page']>=225]
# reading order: page, column, top
tabs.sort(key=lambda o:(o['page'],o['bbox'][0]>200,o['bbox'][1]))
sizes={}
for o in d:
    if 'titles' in o: pass
clean=lambda s:re.sub(r'\s+',' ',(s or '').replace('\n',' ')).strip()
rows=[];cur=None;last=None
for o in tabs:
    if o['page']==225 and o['bbox'][0]<200: continue
    pc=''
    for r in o['rows']:
        r=[clean(x) for x in r]
        if r[0]=='Address' or r[0] in('Bulk',): continue
        a=r[:4]; size=r[4]; rng=r[5]; name=r[6]; desc=r[7]; de=r[-2]; note=r[-1]
        if not size.isdigit() and size!='-': continue
        if a[0] and a[1] and a[2]: cur=(a[0],a[1],a[2]); off=0; last=None; n=len(rows)
        if desc=='〃': desc=pd
        pd=desc
        exp=0 if last is None else last
        o4=a[3]
        if o4 and re.fullmatch('[0-9A-F]{2}',o4): off=int(o4,16)
        else: off=exp
        s=int(size) if size.isdigit() else 0
        if ' '.join(cur)=='1p 00 09' and off<exp: off=exp
        if off!=exp: print('GAP',o['page'],cur,name,hex(off),'expected',hex(exp))
        last=off+s
        rows.append(dict(page=o['page'],block=' '.join(cur),off=off,size=s,range=rng,name=name,desc=desc,default=de,note=note))
from collections import OrderedDict
b=OrderedDict()
for r in rows: b.setdefault(r['block'],[]).append(r)
for k,v in b.items(): print(k,len(v),v[-1]['off']+v[-1]['size'],v[0]['page'],v[0]['name'][:40])
json.dump(b,open('blocks.json','w'),ensure_ascii=False,indent=0)
print(len(rows))
