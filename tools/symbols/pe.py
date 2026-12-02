# Small PE + symbol helpers shared by the analysis scripts.
import struct,uuid
BASE=0x180000000
class PE:
    def __init__(self,path,symf=None):
        self.d=d=open(path,'rb').read()
        e=struct.unpack_from('<I',d,0x3c)[0]; n=struct.unpack_from('<H',d,e+6)[0]; o=struct.unpack_from('<H',d,e+20)[0]; sh=e+24+o
        self.secs=[struct.unpack_from('<8sIIII',d,sh+40*i) for i in range(n)]
        self.syms={}; self.byname={}
        if symf:
            for l in open(symf):
                s,o_,nm=l.rstrip('\n').split('\t',2); s=int(s)
                if 1<=s<=len(self.secs):
                    r=self.secs[s-1][2]+int(o_,16); self.syms[r]=nm; self.byname.setdefault(nm,r)
    def off(self,rva):
        for _,vs,va,rs,rp in self.secs:
            if va<=rva<va+max(vs,rs): return rva-va+rp
    def q(self,rva): return struct.unpack_from('<Q',self.d,self.off(rva))[0]
    def guid(self,rva): o=self.off(rva); return str(uuid.UUID(bytes_le=self.d[o:o+16])).upper()
    def name(self,rva): return self.syms.get(rva,hex(rva))
