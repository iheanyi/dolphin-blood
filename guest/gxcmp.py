import re,sys
def rd(f):
    d={}
    for l in open(f,errors='replace'):
        m=re.match(r'(?:BENCH )?([cztxb])([0-9a-f]{3}) +([0-9a-f]{8})',l)
        if m: d[m[1],int(m[2],16)]=m[3]
    return d
a,b=rd(sys.argv[1]),rd(sys.argv[2])
F="TEX TEV IND FOG ATEST BLEND ZTEX LIGHT PERSP FMT SCIS MIP PRIM EFMT GEN ZTEST".split()
first=[0,1,2,3,5,8,16,32,65,128,256,512,1024,2049,4096,8192,16385,32768]
def feat(i):
    if i<72: f=first[i%18]
    else:
        s=(i*0x01000193&0xffffffff)|1
        for _ in range(9):
            s^=s<<13&0xffffffff; s^=s>>17; s^=s<<5&0xffffffff
        f=s>>7&0xffff
        if i&1: f|=3
        if f&(4|64|2048|16384): f|=1
    return ' '.join(n for k,n in enumerate(F) if f>>k&1) or '-'
n=max([k[1] for k in a]+[0])+1
print(len(a),len(b),'lines; scenes',n)
from collections import Counter
tot=Counter(); bad=Counter(); per=Counter(); un=Counter(); shown=0
for k in range(n):
    m=[t for t in 'cztxb' if a.get((t,k))!=b.get((t,k))]
    for t in m: bad[t]+=1
    for w in feat(k).split():
        tot[w]+=1; per[w]+=bool(set(m)&set('cz'))
    if m and shown<int(sys.argv[3]) if len(sys.argv)>3 else m and shown<30: shown+=1; print(k,''.join(m),feat(k))
print('mismatches',dict(bad)); print({w:f'{per[w]}/{tot[w]}' for w in tot})
