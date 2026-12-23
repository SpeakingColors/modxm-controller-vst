import pdfplumber,json,re
D="MODX-M_data_list_En_B0.pdf"
tabs={};cur=None
with pdfplumber.open(D) as pdf:
    for p in range(176,198):
        pg=pdf.pages[p-1]
        ws=pg.extract_words(x_tolerance=1.5)
        titles=[]
        for i,w in enumerate(ws):
            m=re.match(r'^(?:Table)?#(\d+)$',w['text'])
            if m: titles.append((int(m.group(1)),w['x0']-22,w['top']))
        ts=[t for t in pg.find_tables() if t.bbox[1]>80]
        ts.sort(key=lambda t:(round(t.bbox[0]/12),t.bbox[1]))
        for t in ts:
            tt=[q for q in titles if q[2]<t.bbox[1] and q[1]-14<=t.bbox[0]<=q[1]+90]
            tt=[q for q in titles if q[2]<t.bbox[1]]
            if tt:
                w=[q for q in tt if q[1]<=t.bbox[0]+30]
                w=w or tt
                bx=max(q[1] for q in w); col=[q for q in w if q[1]>bx-30]; n=max(col,key=lambda q:q[2])[0]
            else: n=cur
            cur=n
            for r in t.extract():
                r=[(x or '').replace('\n',' ').strip() for x in r]
                for i in range(0,len(r)-1,2):
                    if re.fullmatch(r'\d+',r[i]) and r[i+1]: tabs.setdefault(n,{})[int(r[i])]=r[i+1]
for n in sorted(tabs,key=lambda x:x or 0):
    k=sorted(tabs[n]); print(n,len(k),k[0],k[-1],'gaps',(k[-1]-k[0]+1)-len(k),tabs[n][k[0]],tabs[n][k[-1]])
json.dump(tabs,open('vtab.json','w'),ensure_ascii=False)
fx=json.load(open('fxparams.json'))
need={}
for e in fx:
    for q in e['params']:
        if q['tbl']:
            for t in re.findall(r'\d+',q['tbl']): need.setdefault(int(t),[]).append((e['name'],q['no'],q['value'],q['range']))
print('missing',[ (t,need[t][0]) for t in sorted(need) if t not in tabs])
for t in sorted(need):
    if t in tabs:
        for (n,no,v,r) in need[t]:
            m=re.findall(r'\d+',v)
            if len(m)>=2:
                lo,hi=int(m[0]),int(m[1]); miss=[i for i in range(lo,hi+1) if i not in tabs[t]]
                if miss: print('tbl',t,n,no,v,r,'missing',len(miss),miss[:4]); break
