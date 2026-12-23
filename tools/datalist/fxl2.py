import pdfplumber,json,re
D="MODX-M_data_list_En_B0.pdf"
fx=[];cur=[];heads=[];block='REV';cat='REVERB';last=None
J=lambda ws:' '.join(w['text'] for w in ws)
with pdfplumber.open(D) as pdf:
    for p in range(159,172):
        pg=pdf.pages[p-1]
        tabs=pg.find_tables()
        for x0,x1 in ((35,300),(300,560)):
            words=[w for w in pg.extract_words(keep_blank_chars=False,x_tolerance=1.5) if x0<=w['x0']<x1 and 60<w['top']<pg.height-30]
            words.sort(key=lambda w:(w['top'],w['x0'])); lines=[]
            for w in words:
                if lines and abs(lines[-1][0]['top']-w['top'])<3: lines[-1].append(w)
                else: lines.append([w])
            T=[t for t in tabs if x0<=t.bbox[0]<x1]
            for ln in lines:
                ln.sort(key=lambda w:w['x0']); t=J(ln); y=ln[0]['top']+2
                tb=next((q for q in T if q.bbox[1]-1<=y<=q.bbox[3]+1),None)
                if tb is None:
                    if re.match('^Reverb Block',t): block='REV';cat='REVERB'
                    elif t.startswith('Variation, Insertion'): block='INS'
                    elif t.startswith('Rotary Speaker Block'): block='ROT';cat='TREMOLO&ROTARY'
                    elif t.startswith('Part EQ'): block='PEQ'
                    elif t.startswith('Master Effect Block'): block='MFX'
                    elif t.startswith('Master EQ Block'): block='MEQ'
                    m=re.match(r'^Category\s*[—-]*\s*(.+)$',t)
                    if m: cat=m.group(1).strip()
                    m=re.match(r'^\[(\d+)\] (.+)$',t)
                    if m:
                        e=dict(block=block,cat=cat,no=int(m.group(1)),name=m.group(2),params=[]); fx.append(e); heads.append(e)
                    m=re.match(r'^(\d+) [–-] (\d+): Same as.* in (.+?) on page',t)
                    if m and cur:
                        for e in cur: e['same']=(int(m.group(1)),int(m.group(2)),m.group(3))
                    continue
                if t.startswith('No. Param'):
                    if heads: cur=heads; heads=[]
                    last=None; continue
                # column edges from the header row cells
                ed=[c[0] for c in tb.rows[0].cells if c]
                col=[[] for _ in ed]
                for w in ln:
                    i=max(k for k,e in enumerate(ed) if w['x0']>=e-1.5) if w['x0']>=ed[0]-1.5 else 0
                    col[i].append(w)
                c=[J(q) for q in col]
                m=re.match(r'^(\d+) [–-] (\d+): Same as.* in (.+?) on page',t)
                if m:
                    for e in cur: e['same']=(int(m.group(1)),int(m.group(2)),m.group(3))
                    continue
                if re.fullmatch(r'\d+',c[0]): last=dict(no=int(c[0]),name=c[1],range=c[2],value=c[3] if len(c)>3 else '',tbl=c[4] if len(c)>4 else '')
                elif last is not None:
                    for k,i in (('name',1),('range',2),('value',3),('tbl',4)):
                        if len(c)>i and c[i]: last[k]=(last[k]+' '+c[i]).strip()
                    continue
                else: print('??',p,t); continue
                for e in cur: e['params'].append(last)
json.dump(fx,open('fxparams.json','w'),ensure_ascii=False,indent=0)
for e in fx:
    n=[q['no'] for q in e['params']]
    ok = n==list(range(1,len(n)+1))
    if not ok or len(n) not in(16,24): print(e['block'],e['cat'],e['no'],e['name'],n[-1] if n else 0,ok,e.get('same'))
import collections
cd=next(e for e in fx if e['name']=='CROSS DELAY')
for q in cd['params']: print(q)
vals=collections.Counter()
for e in fx:
    for q in e['params']:
        if q['name'] not in('—','') and not re.fullmatch(r'\(\d+ [–-] \d+\)',q['value']): print('V',e['name'],q)
