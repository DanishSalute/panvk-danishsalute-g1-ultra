"""Numbers per frame from a benchmark run: folders with counters.csv (tools/gpucount) and FrameTimes-Pass<n>.txt of the benchmark.
Rate over the busy samples (median), divided by the median fps of passes 0 to 3. usage: perframe.py <folder>..."""
import glob,statistics as st,sys
W={'GPU cycles':['GPU active cycles'],'pixel work':['Main phase queue active cycles'],'vertex work':['Binning phase queue active cycles'],'any queue':['Any queue active cycles'],
'arith instr':['Arithmetic instructions'],'read B':['Output external read bytes'],'write B':['Output external write bytes'],'interrupts':['GPU interrupts'],'L2 flush':['L2 cache flush requests'],'pixels':['Pixels'],'frag threads':['Fragment main pass threads','Fragment threads'],'primitives':['Input primitives']}
for d in sys.argv[1:]:
    ms=[];slow=[]
    for f in sorted(glob.glob(d+'/FrameTimes-Pass[0-3]*.txt')):
        ms+=[float(l.split()[1]) for l in open(f).read().splitlines()[1:] if len(l.split())==2]
    r=[l.rstrip('\r\n').split(';') for l in open(d+'/counters.csv',errors='replace') if ';' in l]; h=[x.split(' [')[0] for x in r[0]]
    R=[[float(v) if v else 0. for v in x] for x in r[1:] if len(x)==len(h)]; g=h.index('GPU active cycles')
    m=[x[g]/x[1]/1e6 for x in R]; K=[x for x,q in zip(R,m) if q>max(m)/2]
    if not ms: print(d,'no frame times'); continue
    ms.sort(); n=len(ms); fps=1000/st.median(ms); o={}
    for k,c in W.items():
        c=[q for q in c if q in h]
        if c: i=h.index(c[0]); o[k]=st.median(x[i]/x[1] for x in K)/fps
    s=ms[int(n*.99):]
    print(f"{d[-38:]:38} frames {n} mean fps {1000*n/sum(ms):.1f} median {fps:.1f} 99% {ms[int(n*.99)]:.1f} ms, busy {len(K)}/{len(R)} clock {st.median(x[g]/x[1]/1e6 for x in K):.0f}")
    print('   '+', '.join(f"{k} {v/1e6:.2f}M" if v>1e4 else f"{k} {v:.1f}" for k,v in o.items()))
