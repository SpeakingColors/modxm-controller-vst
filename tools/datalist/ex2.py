import pdfplumber,json
D="MODX-M_data_list_En_B0.pdf"
out={}
with pdfplumber.open(D) as pdf:
    for p in list(range(27,28))+list(range(157,208))+list(range(216,217)):
        pg=pdf.pages[p-1]
        out[p]=dict(tables=[dict(bbox=t.bbox,rows=t.extract()) for t in pg.find_tables()],
                    lines=[(l['text'],round(l['x0']),round(l['top'])) for l in pg.extract_text_lines()])
json.dump(out,open('fx.json','w'))
for p in out: print(p,len(out[p]['tables']),[ (round(t['bbox'][0]),round(t['bbox'][1]),len(t['rows']),len(t['rows'][0])) for t in out[p]['tables']][:8])
