import pdfplumber,json,sys
D="MODX-M_data_list_En_B0.pdf"
out=[]
with pdfplumber.open(D) as pdf:
    for p in range(225,257):
        pg=pdf.pages[p-1]
        ts=pg.find_tables()
        for t in ts:
            out.append({'page':p,'bbox':t.bbox,'rows':t.extract()})
        # titles
        w=pg.extract_words(keep_blank_chars=False)
        out.append({'page':p,'titles':[(l['text'],l['x0'],l['top']) for l in pg.extract_text_lines() if 'MIDI PARAMETER' in l['text'] or 'TOTAL SIZE' in l['text']]})
json.dump(out,open('tables.json','w'))
for o in out:
    if 'rows' in o: print(o['page'],[round(x) for x in o['bbox']],len(o['rows']),o['rows'][1][:6] if len(o['rows'])>1 else '')
    else: print('   titles',[(t[0][:90],round(t[1]),round(t[2])) for t in o['titles']])
