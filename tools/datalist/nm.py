import pdfplumber,json,re
D="MODX-M_data_list_En_B0.pdf"
c=lambda x:(x or '').replace('\n',' ').strip()
out={'perf':[],'wave':[],'arp':[]}
hd={}
with pdfplumber.open(D) as pdf:
    for k,a,b in (('perf',2,27),('wave',66,91),('arp',94,157)):
        for p in range(a,b):
            for t in pdf.pages[p-1].find_tables():
                rows=t.extract()
                hd.setdefault((k,len(rows[0])),[p,rows[0],rows[1] if len(rows)>1 else None,rows[-1]])
                for r in rows: out[k].append([p]+[c(x) for x in r])
json.dump(out,open('names_raw.json','w'),ensure_ascii=False)
for k in hd: print(k,hd[k])
for k in out: print(k,len(out[k]))
