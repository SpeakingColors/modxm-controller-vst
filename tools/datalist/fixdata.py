import re,sys
d=sys.argv[1]
for f in('params.tsv','tables.tsv'):
    s=open(d+'/'+f).read()
    s=s.replace('\uf0e0',' > ').replace('A > B','A > B').replace('330 [°]','330').replace('330[°]','330').replace('‘',"'").replace('’',"'").replace('“','"').replace('”','"').replace('–','-').replace('∞','inf').replace('°',' deg')
    s=''.join(c if ord(c)<128 else {'→':'>'}.get(c,' > ' if 0xe000<=ord(c)<0xf900 else '?') for c in s)
    open(d+'/'+f,'w').write(s)

q=open(d+'/params.tsv').read().split('\n'); note=[l for l in q if l.startswith('fm\t') and 'Key On Delay Note Length' in l][0].split('\t')[8]
for i,l in enumerate(q):
    f=l.split('\t')
    if len(f)<9: continue
    if f[0]=='kbox' and f[7].endswith('Destination'): f[8]='D:key'
    if f[0]=='an' and f[7]=='Key On Delay Note Length': f[8]=note
    q[i]='\t'.join(f)
open(d+'/params.tsv','w').write('\n'.join(q))

s=open(d+'/params.tsv').read(); s=re.sub(r'0[0-3]: ?([+-]\d+)dB(?=[|\t])',r'\1 dB',s); open(d+'/params.tsv','w').write(s)  # dB(
