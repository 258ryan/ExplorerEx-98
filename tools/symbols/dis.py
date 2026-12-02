# Disassembles public functions of a PE with call targets named from syms.tsv.
# usage: dis.py <dll> <syms.tsv> <substring>   -> disassembles matching function(s), call targets named
import sys,subprocess,re,struct
dll,symf,pat=sys.argv[1:4]
secs={}
out=subprocess.run(['llvm-readobj','--sections',dll],capture_output=True,text=True).stdout
for i,va in enumerate(re.findall(r'VirtualAddress: (0x[0-9A-F]+)',out),1): secs[i]=int(va,16)
base=0x180000000
syms={};byname=[]
for l in open(symf):
    s,o,n=l.rstrip('\n').split('\t',2)
    if int(s) not in secs: continue
    a=base+secs[int(s)]+int(o,16); syms[a]=n; byname.append((n,a))
# pdata ranges
data=open(dll,'rb').read()
e_lfanew=struct.unpack_from('<I',data,0x3c)[0]
opt=e_lfanew+24
nsec=struct.unpack_from('<H',data,e_lfanew+6)[0]; optsz=struct.unpack_from('<H',data,e_lfanew+20)[0]
sh=opt+optsz; sections=[]
for i in range(nsec):
    n,vs,va,rs,rp=struct.unpack_from('<8sIIII',data,sh+40*i); sections.append((va,vs,rp))
def rva2off(r):
    for va,vs,rp in sections:
        if va<=r<va+vs: return r-va+rp
exc_rva,exc_sz=struct.unpack_from('<II',data,opt+112+3*8)
ends={}
o=rva2off(exc_rva)
for i in range(exc_sz//12):
    b,e,_=struct.unpack_from('<III',data,o+12*i); ends.setdefault(base+b,base+e)
for n,a in byname:
    if pat not in n: continue
    end=ends.get(a,a+0x200)
    print(f'==== {n} @ {a:#x} (rva {a-base:#x}) len {end-a:#x}')
    d=subprocess.run(['llvm-objdump','-d','--no-show-raw-insn','-M','intel',f'--start-address={a:#x}',f'--stop-address={end:#x}',dll],capture_output=True,text=True).stdout
    for line in d.splitlines():
        m=re.search(r'0x([0-9a-f]{9,})',line)
        if m:
            t=int(m.group(1),16)
            if t in syms: line+='   ; '+syms[t][:140]
        if re.match(r'\s*[0-9a-f]+:',line): print(line)
