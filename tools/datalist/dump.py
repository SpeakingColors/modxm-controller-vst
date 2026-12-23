import json
d=json.load(open('tables.json'))
for o in d:
    if 'rows' not in o: continue
    w=len(o['rows'][0])
    print('##',o['page'],[round(x) for x in o['bbox']],'cols',w)
    if w<9: continue
    for r in o['rows']:
        print('|'.join((c or '~').replace('\n','⏎') for c in r))
