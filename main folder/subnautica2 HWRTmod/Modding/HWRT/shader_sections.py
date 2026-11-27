"""Inspect/merge UE 5.7 cooked global shader sections without thawing frozen layouts."""
import struct, json, argparse
from pathlib import Path

class Reader:
    def __init__(self, data): self.data, self.pos = data, 0
    def take(self, n):
        assert 0 <= n <= len(self.data)-self.pos, (self.pos,n,len(self.data))
        v=self.data[self.pos:self.pos+n]; self.pos+=n; return v
    def u32(self): return struct.unpack('<I',self.take(4))[0]
    def u64(self): return struct.unpack('<Q',self.take(8))[0]
    def count(self):
        n=self.u32(); assert n<1000000,(self.pos,n); return n
    def name(self):
        n=struct.unpack('<i',self.take(4))[0]
        assert abs(n)<100000,(self.pos,n)
        return self.take(n if n>=0 else -2*n)

def sections(path):
    r=Reader(Path(path).read_bytes()); result=[]
    for i in range(r.count()):
        start=r.pos
        align,flags=r.u32(),r.u32()
        assert align==8,(i,start,align)
        frozen=r.take(r.count())
        deps=[]
        for _ in range(r.count()):
            p=r.pos;r.name();r.take(24);deps.append(r.data[p:r.pos])
        nt,nf=r.count(),r.count()
        types=r.take(8*(nt+nf))
        nv,ns,nm=r.count(),r.count(),r.count()
        vtables=[];names=[]
        for _ in range(nv):
            h=r.take(8);patch=[struct.unpack('<II',r.take(8)) for _ in range(r.count())];vtables.append((h,patch))
        for _ in range(ns+nm):
            p=r.pos;r.name();name=r.data[p:r.pos];patch=[r.u32() for _ in range(r.count())];names.append((name,patch))
        shared=r.u32(); assert shared in (0,1),(i,r.pos,shared)
        p=r.pos;platform=r.name();platform_raw=r.data[p:r.pos]
        resource_hash=r.take(20)
        resources=[];hashes=[]
        if not shared:
            num=r.count(); hashes=[r.take(20) for _ in range(num)]
            codes=r.count(); assert codes==num
            for _ in range(codes):
                code_start=r.pos
                r.take(r.u64()); r.take(r.u64())
                # FCompressedBuffer is a network-byte-order self-contained buffer.
                header=r.take(64)
                assert header[:4]==bytes.fromhex('b7756362'),(r.pos,header.hex())
                size=struct.unpack_from('>Q',header,24)[0]
                r.take(size-64)
                resources.append(r.data[code_start:r.pos])
        def array_at(offset,size):
            pointer=struct.unpack_from('<q',frozen,offset)[0]
            count=struct.unpack_from('<i',frozen,offset+8)[0]
            if count==0:return b''
            assert pointer & 1
            begin=offset+(pointer>>24)
            assert 0<=begin<=len(frozen)-count*size
            return frozen[begin:begin+count*size]
        shader_names=array_at(24,8)
        shader_perms=array_at(40,4)
        assert len(shader_names)//8==len(shader_perms)//4
        keys=[(shader_names[j:j+8].hex(),struct.unpack_from('<i',shader_perms,j//2)[0]) for j in range(0,len(shader_names),8)]
        result.append(dict(index=i,start=start,end=r.pos,flags=flags,shared=shared,
                           keys=keys,frozen=frozen,types=types,nt=nt,nf=nf,deps=deps,vtables=vtables,
                           script_names=names[:ns],memory_names=names[ns:],platform_raw=platform_raw,
                           resources=resources,hashes=hashes,raw=r.data[start:r.pos],resource_hash=resource_hash.hex()))
    assert r.pos==len(r.data),(r.pos,len(r.data))
    return result

if __name__=='__main__':
    import sys
    entries=sections(sys.argv[1])
    print(json.dumps([{k:(v.hex() if isinstance(v,bytes) else v) for k,v in e.items() if k!='raw' and k!='frozen'}|{'root':e['frozen'][:128].hex()} for e in entries[:3]],indent=2))
    print('sections:',len(entries))
