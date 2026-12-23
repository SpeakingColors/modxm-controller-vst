import pdfplumber,json,re
D="MODX-M_data_list_En_B0.pdf"
L=[]
with pdfplumber.open(D) as pdf:
    for p in range(159,172):
        pg=pdf.pages[p-1]
        for x0,x1 in ((35,300),(300,560)):
            c=pg.crop((x0,60,x1,pg.height-30))
            for l in c.extract_text_lines(): L.append((p,l['text']))
fx=[];cur=[];heads=[];block='?'
unk=[]
for p,t in L:
    if t.startswith('No. Parameter'): cur=heads; heads=[]; fresh=True; continue
    m=re.match(r'^\[(\d+)\] (.+)$',t)
    if re.match(r'^(Reverb Block|Variation, Insertion Block|Master Effect Block|VCM Rotary)',t): block=t; continue
    m2=re.match(r'^Category [—-] ?(.*)$',t)
    if m2: cat=m2.group(1); continue
    if m:
        e=dict(page=p,block=block,cat=(cat if block!='Reverb Block' else 'REVERB') if 'cat' in globals() else 'REVERB',no=int(m.group(1)),name=m.group(2),params={}); fx.append(e); heads.append(e); continue
    r=re.match(r'^(\d+) (.*)$',t)
    if r and cur:
        for e in cur: e['params'][int(r.group(1))]=r.group(2)
        continue
    unk.append((p,t))
for e in fx: print(e['page'],e['block'][:9],e['cat'],e['no'],e['name'],len(e['params']))
print('---');
for u in unk: print(u)
json.dump(fx,open('fxparams.json','w'),ensure_ascii=False,indent=0)
