import pdfplumber,json,re
D="MODX-M_data_list_En_B0.pdf"
o=json.load(open('fx.json')); c=lambda x:(x or '').replace('\n',' ').strip()
# effect types
types=[];cat=''
for p in('157','158'):
    for t in o[p]['tables']:
        for r in t['rows']:
            r=[c(x) for x in r]
            if r[0] and not r[2]: cat=r[0]
            if re.fullmatch('[0-9A-F]{2}',r[4]) and r[2]: types.append(dict(cat=cat,short=r[1],name=r[2],sc=r[3],msb=int(r[4],16),lsb=int(r[5],16),rev=r[6],var=r[7],insa=r[8],insb=r[9],ad=r[10],rot=r[11],mas=r[12]))
print(len(types),[ (t['cat'],t['name'],t['msb'],t['lsb'],t['sc']) for t in types[:3]+types[-4:]])
fx=json.load(open('fxparams.json'))
def norm(s): return re.sub(r'[^A-Z0-9]','',s.upper())
names={}
for e in fx: names.setdefault((e['block'],norm(e['name'])),e)
al={}
for t in types:
    n=norm(t['name'])
    hit=[k[0] for k in names if k[1]==n]
    if not hit: print('no params for',t['cat'],t['name'],t['msb'],t['lsb'],[t[k] for k in('rev','var','insa','mas','rot')])
un=[e['name'] for e in fx if norm(e['name']) not in [norm(t['name']) for t in types]]
print('unmatched param lists',un)
print('mas',[t['name'] for t in types if t['mas'] not in('','~')])
json.dump(types,open('fxtypes.json','w'))
# preset list
pres=[]
for p in('172','173','174','175'):
    cat=ty=''
    for t in o[p]['tables']:
        for r in t['rows'][1:]:
            r=[ (x or '') for x in r]
            if r[0]: cat=c(r[0])
            if r[1]: ty=c(r[1])
            pres.append((cat,ty,r[2].split('\n')))
print(len(pres),pres[:3],sum(len(x[2]) for x in pres))
json.dump(pres,open('fxpres.json','w'))
