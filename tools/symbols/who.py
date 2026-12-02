# who.py <syms.tsv> addr...  -> containing public symbol
import sys,bisect
# Section RVAs of Windows 10 19041.6280 ExplorerFrame.dll (.text, .rdata, .data).
secs={1:0x1000,2:0x1C4000,3:0x22E000}
base=0x180000000; syms=[]
for l in open(sys.argv[1]):
    s,o,n=l.rstrip('\n').split('\t',2)
    if int(s) in secs: syms.append((base+secs[int(s)]+int(o,16),n))
syms.sort(); addrs=[a for a,_ in syms]
for x in sys.argv[2:]:
    a=int(x,16); i=bisect.bisect_right(addrs,a)-1
    print(hex(a), syms[i][1][:150], '+'+hex(a-syms[i][0]))
