import json,re,sys
OUT=sys.argv[1]
b=json.load(open('blocks.json')); num=lambda s:s.replace('−','-').replace('–','-')
KEY={'00 00 00':'sys','00 00 01':'seq','00 00 02':'tmp','00 00 03':'rem','00 01 0n':'mtune','00 02 0n':'mtname','00 00 7F':'smv','01 00 nn':'cvname','01 01 nn':'curve',
'03 00 00':'lsbank','03 1p 00':'lspage','03 2p 0s':'lsname','03 3p 0s':'lsslot','03 4p 0s':'lsfile','03 5p 0s':'lsid',
'06 00 00':'name','06 00 01':'com1','06 00 02':'com2','06 00 03':'ctl','06 00 04':'adinsa','06 00 05':'adinsb','06 00 06':'arpc','06 00 07':'rev','06 00 08':'var','06 00 09':'rot','06 00 0A':'meq','06 00 0B':'mfx','06 00 0C':'msc','06 00 0D':'sk','06 00 0E':'ad','06 00 0F':'usb','06 00 10':'fmm','06 00 11':'fmpng','06 00 12':'sklane','06 00 20':'anm','06 00 21':'anpng','06 01 0m':'skseq','06 02 0c':'sc1','06 03 0c':'sc2','06 04 0k':'kname','06 05 bb':'cbox','06 06 L0':'adl1','06 07 L0':'adl2','06 08 Lm':'adseq','06 09 00':'flag',
'1p 00 00':'pname','1p 00 01':'p1','1p 00 02':'p2','1p 00 03':'p3','1p 00 04':'insa','1p 00 05':'insb','1p 00 06':'arp','1p 00 07':'lfo','1p 00 08':'zone','1p 00 09':'kbox','1p 03 0c':'psc','1p 04 0k':'pkname','1p 05 bb':'pbox','1p 06 L0':'l1','1p 07 L0':'l2','1p 08 Lm':'lseq',
'2p 00 ee':'e1','2p 01 ee':'eosc','2p 02 ee':'eamp','2p 03 ee':'epit','2p 04 ee':'eflt','2p 10 kk':'dk','3p 00 00':'fm','3p 00 01':'fflt','3p 01 0o':'fsw','3p 02 0o':'fop','7p 01 0o':'fop2','4p 00 00':'an','4p 01 0o':'aosw','4p 02 0o':'aosc','4p 03 0f':'afsw','4p 04 0f':'aflt','4p 05 00':'afold','7p 00 00':'an2'}
TITLE={}
NOTE={ 'C':0,'C#':1,'D':2,'D#':3,'E':4,'F':5,'F#':6,'G':7,'G#':8,'A':9,'A#':10,'B':11}
def noteno(s):
    m=re.fullmatch(r'([A-G]#?)(-?\d)',s); return NOTE[m.group(1)]+(int(m.group(2))+2)*12
def val(h,size):
    h=h.split()
    if size==1: return int(h[0],16)
    if len(h)==1: return int(h[0],16)
    a,c=int(h[0],16),int(h[1],16); return a*128+c
def nums(s): return [ (float(x),u) for x,u in re.findall(r'([+-]?\d+(?:\.\d+)?)\s*(kHz|k|Hz|ms|dB|%|s)?',s)]
bad=[]
SYNC='16th,8th/3,16th.,8th,4th/3,8th.,4th,2nd/3,4th.,2nd,Whole/3,2nd.,4thX4,4thX5,4thX6,4thX7,4thX8,4thX16,4thX32,4thX64'.split(',')
def fmt(key,r,lo,hi,ex):
    d=num(r['desc']); n=r['name']; N=hi-lo+1
    if re.search('reserved',n,re.I): return 'I'
    if 'Name' in n and 'ASCII' in d: return 'A'
    if 'Follower Attack' in n: return 'T:8'
    if 'Follower Release' in n: return 'T:9'
    if d.startswith('L63') or d.startswith('L64') or re.search(r'^L6[34]',d): return 'P'
    if 'Destination' in n and ('Refer to LFO' in d): return 'D:lfo'
    if 'Value' in n and 'Ribbon' in n: return 'I'
    if ('Destination' in d or ('Destination' in n and N>60)) and not re.fullmatch(r'0 - (1023|127)',d): return 'D:box'
    m=re.search(r'([A-G]#?-?\d) - ([A-G]#?-?\d)$',d)
    if m and noteno(m.group(1))==lo and noteno(m.group(2))==hi: return 'K'
    if key=='curve' and n=='Curve Type': return 'E:Linear|Step'
    if n.endswith('Curve Type') or re.search(r'Curve [AB] Type$',n): return 'E:Standard|Sigmoid|Threshold|Bell|Dogleg|FM|AM|M|Discrete Saw|Smooth Saw|Triangle|Square|Trapezoid|Tilt Sine|Bounce|Resonance|Sequence|Hold|'+'|'.join('User %d'%i for i in range(19,33))
    if n.startswith('Master EQ') and 'Frequency' in n: return 'T:3'
    if d in('Off, On',): return 'E:Off|On'
    if 'Side Chain' in n: return 'E:'+'|'.join(['Part %d'%i for i in range(1,17)]+['A/D','Master'])+'|127=Off'
    if re.search('16th, 8th/3',d):
        base=int(re.match(r'(\d+)',d).group(1)); return 'E:'+'|'.join(SYNC[(lo-base)+i] for i in range(N))
    if d.startswith('0: Part') : return 'E:'+'|'.join(['Part %d'%i for i in range(1,17)]+['A/D','Master'])+'|127=Off'
    if 'Preset, 1' in d and 'Library' in d and N==26: return 'E:Preset|User|'+'|'.join('Lib %d'%i for i in range(1,25))
    if 'Output' in n and '0: MainL&R' in d:
        s=['0=Main L&R','8=Off']+['%d=USB %d&%d'%(9+i,2*i+1,2*i+2) for i in range(4)]+['%d=USB %d'%(66+i,i+1) for i in range(8)]+['125=Off','127=Drum'] ; return 'E:'+'|'.join(s)
    if d.startswith('Off, A, B'): return 'E:Off|'+'|'.join('ABCDEFGHIJKLMNOP')
    if re.match(r'Off,? ?1 - (\d+)$',d) and lo==0: return 'E:0=Off|*'
    if re.match(r'Off, ?1 - 95, Super Knob',d): return 'E:0=Off|96=Super Knob|*'
    if re.match(r'Off, ?1 - 95, Arp SW',d): return 'E:0=Off|96=Arp SW|97=MS SW|98=Play/Stop|99=Live Set +|100=Live Set -|101=Oct Reset|102=Tap Tempo|*'
    if re.match(r'1 - 16, Common',d): return 'E:'+'|'.join('Part %d'%i for i in range(1,17))+'|Common'
    if re.match(r'0 - 126, Hold',d): return 'E:127=Hold|*'
    if re.match(r'0: ?Off, 1 - 127',d): return 'E:0=Off|*'
    if re.match(r'Ch1 - 16',d): return 'E:'+'|'.join('Ch %d'%i for i in range(1,17))+('|127=Off' if 127 in ex else '')
    if 'LPF24D' in d: return 'E:LPF24D|LPF24A|LPF18|LPF18s|LPF12+HPF12|LPF6+HPF12|HPF24D|HPF12|BPF12D|BPFw|BPF6|BEF12|BEF6|Dual LPF|Dual HPF|Dual BPF|Dual BEF|LPF12+BPF6|Thru|Thru|Thru|Thru' if False else 'F:flt'
    if 'Equal' in d: return 'F:tune'
    if 'Control List' in d or 'Controller Box Source' in d: return 'D:src'
    e=re.sub(r'\(.*?\)','',d)
    parts=[x.strip() for x in re.split(r',(?![^(]*\))',e) if x.strip()]
    if len(parts)==N and N<=130 and not re.fullmatch(r'[-+\d. ]+',parts[0] if N>40 else 'x'): return 'E:'+'|'.join(parts)
    if len(parts)==1 and parts and ' ' in parts[0] and N==2 and '-' not in parts[0]: pass
    m=re.match(r'^([+-]?[\d.]+)\s*(ms|s|dB|Hz|kHz|k|%|cent|semi)? ?(?:- 0(?:dB)? )?- ([+-]?[\d.]+)\s*(ms|s|dB|Hz|kHz|k|%|oct)?\s*(\[.*?\]|semi|\(.*\))?$',d)
    if m:
        a,c=float(m.group(1)),float(m.group(3)); u=(m.group(4) or m.group(2) or ''); u2=(m.group(5) or '')
        if 'semi' in u2: u='semi'
        if 'Hz' in u2 and 'k' not in u2: u='Hz'
        if 'dB' in u2: u='dB'
        if (m.group(4)=='k' or m.group(4)=='kHz' or 'kHz' in u2) :
            f1=a*(1000 if m.group(2) in('k','kHz') or ('kHz' in u2 and a<20 and a!=100 and a!=32) else 1); return 'F:hz:%g:%g'%(f1,c*1000)
        if 'Frequency' in n and u=='Hz' : return 'F:hz:%g:%g'%(a,c)
        if hi>lo and abs((c-a)-(hi-lo))<1e-6: return 'N:%g:1:%s'%(a,u)
        if hi>lo:
            st=(c-a)/(hi-lo) if not (a==-200 and hi-lo==127) else 3.125
            return 'N:%g:%.8g:%s'%(a,st,u)
    if n in('Performance Main Category','Part Main Category'): return 'F:cat'
    if n in('Performance Sub Category','Part Sub Category'): return 'F:sub'
    if re.match(r'Insertion-|Reverb (Type|P)|Variation (Type|P)|Master Effect (Type|P)|VCM Rotary Speaker (Type|P)',n): return 'X'
    X={'Tone Generator Tune':'N:-102.4:0.1:cent','Power on Live Set Bank':'E:'+'|'.join(['Preset']+['User %d'%i for i in range(1,9)]+['Library %d'%i for i in range(1,25)]),'Power on Live Set Page':'N:1:1:','Power on Live Set Slot':'N:1:1:',
     'MIDI I/O Channel':'E:'+'|'.join('Ch %d'%i for i in range(1,17)),'Global Micro Tuning Root':'E:C|C#|D|D#|E|F|F#|G|G#|A|A#|B','Micro Tuning Root':'E:C|C#|D|D#|E|F|F#|G|G#|A|A#|B','Sustain Pedal Select':'E:FC3A (Half On)|FC3A (Half Off)|FC4A/FC5|Reverse Polarity' ,'After Touch MIDI Out':'E:Off|Channel|Poly','Global SSS Time':'E:31=Hold|*','SSS Time':'E:31=Hold|32=System|*','Recording Count':'E:0=Off|*','Audition Phrase Number':'I','Master EQ Low Q':'N:0.1:0.1:','Note Range Group':'F:bits','AN-X Filter Resonance':'N:-6:0.1875:dB','Noise Generator Tone':'N:0:1:','Oscillator Self Sync Pitch':'N:0:25:cent','Oscillator Pulse Width':'F:pw','Filter Out Level':'N:-12:0.375:dB','Level Scaling Break Point':'F:fmkey','Operator Ratio':'I','Operator Frequency':'I'}
    if n in X: return X[n]
    if 'Pulse Shape' in n: return 'N:-100:2:'
    if '2-band EQ' in n and 'Type' in n: return 'E:Thru|LPF|HPF|Low Shelf|High Shelf|Peak/Dip'
    if n.endswith('Number Extra'): return 'I'
    if re.match(r'Arp \d Number$',n): return 'F:arp'
    if '1 [ms] - 62 [s]' in d: return 'F:time:1:62000'
    m=re.match(r'^(-?\d+(?:\.\d+)?) - .*, ?([\d.]+) ?\[(cent|dB)\] step',d)
    if m: return 'N:%s:%s:%s'%(m.group(1),m.group(2),m.group(3))
    if 'Ring / FM' in n: return 'F:ringfm'
    bad.append((r['page'],key,n,r['range'],d,N)); return 'I'
blk=[];par=[]
for bk,rows in b.items():
    key=KEY[bk]; size=rows[-1]['off']+rows[-1]['size']; blk.append((key,bk,size))
    for r in rows:
        if r['size']==0 or r['size']>2: continue
        rg=num(r['range']); 
        if not rg: lo,hi,ex=0,127,[]
        else:
            rg=rg.split('(')[0]; ex=[]
            hs=r'[0-9A-F]{2}(?: [0-9A-F]{2})?'
            m=re.findall(r'(%s) ?- ?(%s)'%(hs,hs),rg)
            if m:
                lo,hi=val(m[0][0],r['size']),val(m[0][1],r['size'])
                for a,c in m[1:]: lo=min(lo,val(a,r['size'])); hi=max(hi,val(c,r['size']))
                rest=re.sub(r'(%s) ?- ?(%s)'%(hs,hs),'',rg)
                ex=[val(x,r['size']) for x in re.findall(hs,rest)]
            else: x=re.findall(hs,rg); lo=hi=val(x[0],r['size']); ex=[]
        if r['name'].startswith('EQ 1 Frequency'): lo,hi=46,251
        de=num(r['default']); m=re.search(r'([0-9A-F]{2})(?: ([0-9A-F]{2}))?(?![a-z])',de)
        if 'init value' in de or 'nitialized' in de or not m or '0p' in de: dv=lo if lo>0 else 0
        else: dv=val(m.group(0),r['size'])
        f=fmt(key,r,lo,hi,ex)
        dv=dv if lo<=dv<=hi or dv in ex else lo
        if key=='psc' and r['name']=='Note Shift': lo,f,hi=16,'N:-48:1:semi',112
        if key=='psc' and r['name']=='Zone Note Shift': lo,f,hi=17,'N:-47:1:semi',111
        par.append((key,r['off'],r['size'],lo,hi,','.join(map(str,ex)) or '-',dv,re.sub(r'(\D)- ','\\1',r['name']) if False else r['name'],f,re.sub(r'\s+',' ',num(r['note'])) if r['note']!='〃' else ''))
import os
os.makedirs(OUT,exist_ok=True)
open(OUT+'/blocks.tsv','w').write(''.join('\t'.join(map(str,x))+'\n' for x in blk))
open(OUT+'/params.tsv','w').write(''.join('\t'.join(map(str,x))+'\n' for x in par))
print(len(blk),len(par)); 
for x in bad: print(x)
json.dump(par,open('par.json','w'))
# ---- the rest: destinations, effects, value tables, names
fxj=json.load(open('fx.json')); c=lambda x:(x or '').replace('\n',' ').strip()
def dests(pages,ncol):
    o={}
    for p in pages:
        for t in fxj[str(p)]['tables']:
            for r in t['rows']:
                r=[c(x) for x in r]
                if r[0].isdigit() and len(r)==ncol[0]: k,n,s=r[0],r[1],r[2]
                elif len(r)>3 and r[1].isdigit(): k,n,s=r[1],r[2],r[3]
                else: continue
                o[int(k)]=(n,s)
    return o
f=open(OUT+'/lists.tsv','w')
S=dests([198],(5,)); B=dests(range(199,205),(10,)); L=dests([205,206],(9,))
kb={}
for t in fxj['207']['tables']:
    for r in t['rows']:
        r=[c(x) for x in r]
        if r[0].isdigit(): kb[int(r[0])]=(r[1],r[1])
for tag,o in(('src',S),('box',B),('lfo',L),('key',kb)):
    k=sorted(o); print(tag,len(k),k[0],k[-1],[i for i in range(k[-1]+1) if i not in o][:12])
    for i in k: f.write('%s\t%d\t%s\t%s\n'%(tag,i,o[i][0],o[i][1] or o[i][0]))
cats=[[c(x) for x in r] for r in fxj['27']['tables'][0]['rows'][1:]]
for i,r in enumerate(cats): f.write('cat\t%d\t%s\t%s\n'%(i,r[0],'|'.join(x for x in r[1:] if x)))
print(len(cats),cats[-1])
f.close()
types=json.load(open('fxtypes.json')); fxp=json.load(open('fxparams.json')); tabs={int(k):v for k,v in json.load(open('vtab.json')).items() if k!='null'}
pres=json.load(open('fxpres.json'))
norm=lambda s:re.sub(r'[^A-Z0-9]','',s.upper()).replace('UNIVERSALCOMPRESSOR','UNICOMP').replace('PARALLELCOMPRESSOR','PARALLELCOMP').replace('MULTIBANDCOMPRESSOR','MULTIBANDCOMP')
P={}
for e in fxp: P[(e['block'],norm(e['name']))]=e
cd=P[('INS','CROSSDELAY')]
def pr(e):
    q=[x for x in e['params']]
    if 'same' in e:
        a,b_,_=e['same']
        for i in range(a,b_+1): q.append(dict(cd['params'][12+i-a],no=i))
    q=sorted({x['no']:x for x in q}.values(),key=lambda x:x['no']); return q
def pfmt(name,x):
    r=num(x['range']); v=re.findall(r'\d+',num(x['value'])); 
    if x['name'] in('—','') or not v: return None
    lo,hi=int(v[0]),int(v[1] if len(v)==2 else v[1])
    if len(v)==3: hi=int(v[2])
    if name.startswith('BEAT REPEAT') and x['no']==2:
        if name.endswith('FREE'): return lo_hi(0,127,'T:48')
        A=['1/256','1/128','1/64','1/32','1/16','1/8','1/4','1/2','1/1']
        T=[a+'T' for a in A]
        if name.endswith('EVEN+TRIPLET'):
            return (0,16,'E:1/256|1/256T|1/128|1/128T|1/64|1/64T|1/32|1/32T|1/16|1/16T|1/8|1/8T|1/4|1/4T|1/2|1/2T|1/1') if False else (0,16,'N:0:1:')
        return (0,8,'E:'+'|'.join(T if name.endswith('TRIPLET') else A))
    if name in('REVX HALL','REV-X HALL') and x['name']=='Reverb Time': return (0,69,'T:23')
    if name=='REV-X ROOM' and x['name']=='Reverb Time': return (0,69,'T:24')
    t=re.findall(r'\d+',x['tbl'])
    if t and int(t[0]) in tabs: return (lo,hi,'T:'+t[0])
    if r.startswith('D63>W') : return (lo,hi,'F:drywet')
    r1=re.sub(r'\(Ins17\)','',r)
    parts=[y.strip() for y in r1.split(',')]
    if len(parts)==hi-lo+1: return (lo,hi,'E:'+'|'.join(parts))
    m=re.match(r'^L?R? ?([+-]?[\d.]+) ?(ms|s|dB|Hz|kHz|%|deg|cent)? ?- (?:0 - )?([+-]?[\d.]+) ?(ms|s|dB|Hz|kHz|%|deg|cent)?$',r1)
    if m:
        a,b_=float(m.group(1)),float(m.group(3)); u=m.group(4) or m.group(2) or ''
        ua,ub=m.group(2),m.group(4)
        if 'Hz' in (ua or '')+(ub or ''): return (lo,hi,'F:hz:%g:%g'%(a*(1000 if ua=='kHz' else 1),b_*(1000 if ub=='kHz' else 1)))
        if (ua,ub) in(('s','s'),('ms','s'),('ms','ms')) and a>0 and b_/a>50 and (b_-a)/(hi-lo)>0.12: return (lo,hi,'F:time:%g:%g'%(a*(1000 if ua=='s' else 1),b_*(1000 if ub=='s' else 1)))
        return (lo,hi,'N:%g:%.8g:%s'%(a,(b_-a)/(hi-lo),u))
    if r.startswith('L63'): return (lo,hi,'P')
    if '- 0dB -' in r:
        a,b_=[float(q) for q in re.findall(r'([+-]?\d+)dB',r)[::2]]; return (lo,hi,'N:%g:%g:dB'%(a,(b_-a)/(hi-lo)))
    if '>' in r and '=' in r: 
        m=re.match(r'^(\w)\d*>(\w)',r)
        return (lo,hi,'F:bal:%s:%s'%(('M','S') if r.startswith('M100') else (m.group(1),m.group(2)) if m and hi==127 else ('A','B')))
    if r=='0.1 - 20.0[Hz]': return (lo,hi,'N:0:0.1:Hz')
    if r=='Slow/Stop/Fast': return (lo,hi,'E:Slow|Stop|Fast')
    if '180' in r: return (lo,hi,'N:0:3:deg')
    m=re.match(r'^(Off|Bypass|LSF|HSF), ([\d.]+) ?- ([\d.]+)$',r)
    if m:
        a,b_=float(m.group(2)),float(m.group(3)); st=(b_-a)/(hi-lo-1)
        if m.group(1) in('LSF','HSF'): return (lo,hi,'F:qexp:%s:%g:%g'%(m.group(1),a,b_))
        return (lo,hi,'E:0=%s|*%g'%(m.group(1),st) if st!=1 else 'E:0=%s|*'%m.group(1))
    if r=='High, Mid, Low Bass': return (lo,hi,'E:High|Mid|Low|Bass')
    if r=='C-2 - G8': return (lo,hi,'K')
    if 'semitones' in r: return (lo,hi,'N:1:1:semi')
    if r in('A - E','A - J'): return (lo,hi,'E:'+'|'.join('ABCDEFGHIJ'[:hi+1]))
    if r.startswith('0 - 15'): return (lo,hi,'N:0:1:')
    if r.startswith('Thru, 500Hz'): return (lo,hi,'T:3')
    un.append((name,x['no'],x['name'],r,lo,hi)); return (lo,hi,'N:%d:1:'%lo)
def lo_hi(a,b,f): return (a,b,f)
un=[]
f=open(OUT+'/fx.tsv','w'); seen=set()
def title(s):
    keep={'VCM','HD','SPX','R3','REV-X','EQ','CS','FX','US','GS1','M/S','G','2','L,','R','C,'}
    return ' '.join(w if w in keep else w.capitalize() for w in s.split())
for t in types:
    use=''.join(k if t[j] not in('','~') else '-' for k,j in zip('RVABDOM',('rev','var','insa','insb','ad','rot','mas')))
    f.write('T\t%d\t%s\t%s\t%s\t%s\n'%(t['msb']*128+t['lsb'],t['cat'] or '---',title(t['name']),use,1 if t['sc'].strip() else 0))
    e=P.get(('REV' if use[0]=='R' and use[1:]=='------' else 'ROT' if use[5]=='O' else 'INS',norm(t['name']))) or P.get(('INS',norm(t['name']))) or P.get(('REV',norm(t['name'])))
    if e is None and t['name']!='NO EFFECT' and t['name']!='THRU': print('NO LIST',t['name'])
    if e and t['name'] not in('THRU',):
        for x in pr(e):
            q=pfmt(t['name'],x)
            if q: f.write('P\t%d\t%s\t%d\t%d\t%s\n'%(x['no'],x['name'],*q))
    n=norm(t['name'])
    for cat,ty,ps in pres:
        if norm(ty)==n or (ty.startswith('Beat Repeat (evn') and t['name']=='BEAT REPEAT EVEN+TRIPLET'):
            f.write('S\t'+'|'.join(q.strip() for q in ps if q.strip())+'\n'); seen.add(ty)
print('presets not matched',[ty for _,ty,_ in pres if ty not in seen])
f.close(); print('un',len(un)); 
for u in un: print(u)
used=set(re.findall(r'\tT:(\d+)',open(OUT+'/fx.tsv').read()+open(OUT+'/params.tsv').read()))
f=open(OUT+'/tables.tsv','w')
for n in sorted(map(int,used)):
    lo=min(map(int,tabs[n])); hi=max(map(int,tabs[n])); f.write('%d\t%d\t%s\n'%(n,lo,'|'.join(tabs[n].get(str(i),'') for i in range(lo,hi+1))))
f.close()
nr=json.load(open('names_raw.json'))
f=open(OUT+'/names.tsv','w'); cnt={}
cat=sub=''
def emit(k,rows):
    d={}
    for r in rows: d[r[0]]=r[1:]
    ks=sorted(d); print(k,len(ks),ks[0],ks[-1],'missing',[i for i in range(1,ks[-1]+1) if i not in d][:8]); 
    for i in ks: f.write(k+'\t%d\t%s\n'%(i,'\t'.join(d[i])))
emit('perf',[(int(r[1]),r[3] or r[2],r[4],r[5]) for r in nr['perf'] if r[1].isdigit()])
emit('wave',[(int(r[1]),r[2],r[3],r[4]) for r in nr['wave'] if r[1].isdigit()])
a=[]
for r in nr['arp']:
    if r[1]: cat=r[1]
    if r[2]: sub=r[2]
    if r[3].isdigit(): a.append((int(r[3]),r[5] or r[4],cat,sub,r[6].replace(' ',''),r[7],r[8]))
emit('arp',a); f.close()
