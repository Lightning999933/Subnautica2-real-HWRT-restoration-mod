"""Read unencrypted UE 5.7 IoStore chunks, including cooked shader libraries."""
import ctypes,struct,zlib,os
from pathlib import Path
from shader_sections import Reader
ROOT=Path(__file__).resolve().parent
GAME_ROOT=Path(os.environ.get('HWRT_GAME_ROOT', ROOT.parents[1]))
EDITOR_ROOT=Path(os.environ.get('HWRT_EDITOR_ROOT', 'E:/UE_5.7'))
oodle=ctypes.CDLL(str(EDITOR_ROOT/'Engine/Binaries/DotNET/UnrealBuildTool/oo2core_9_win64.dll'))
oodle.OodleLZ_Decompress.restype=ctypes.c_longlong
oodle.OodleLZ_Decompress.argtypes=[ctypes.c_void_p,ctypes.c_longlong,ctypes.c_void_p,ctypes.c_longlong,ctypes.c_int,ctypes.c_int,ctypes.c_int,ctypes.c_void_p,ctypes.c_longlong,ctypes.c_void_p,ctypes.c_void_p,ctypes.c_void_p,ctypes.c_longlong,ctypes.c_int]
def decompress(data,size):
    buf=ctypes.create_string_buffer(size)
    count=oodle.OodleLZ_Decompress(data,len(data),buf,size,1,0,0,None,0,None,None,None,0,3)
    assert count==size,(count,size)
    return buf.raw

class IoStore:
    def __init__(self,path):
        self.path=Path(path);t=self.path.read_bytes()
        assert t[:16]==b'-==--==--==--==-'
        hs,n,nb,bs,nm,ml,self.blocksize=struct.unpack_from('<7I',t,20)
        assert bs==12 and not(t[80]&2),'Unsupported encrypted container'
        seeds=struct.unpack_from('<I',t,84)[0];overflow=struct.unpack_from('<I',t,96)[0]
        self.chunks={t[hs+i*12:hs+(i+1)*12]:(int.from_bytes(t[hs+n*12+i*10:hs+n*12+i*10+5],'big'),int.from_bytes(t[hs+n*12+i*10+5:hs+n*12+(i+1)*10],'big')) for i in range(n)}
        pos=hs+n*22+seeds*4+overflow*4
        self.blocks=[t[pos+i*12:pos+(i+1)*12] for i in range(nb)]
        pos+=nb*12
        self.methods=['None']+[t[pos+i*ml:pos+(i+1)*ml].split(b'\0')[0].decode() for i in range(nm)]
        self.file=self.path.with_suffix('.ucas').open('rb')
    def read(self,chunk):
        offset,size=self.chunks[chunk]; out=[]
        first=offset//self.blocksize; last=(offset+size-1)//self.blocksize
        for index in range(first,last+1):
            block=self.blocks[index]; disk=int.from_bytes(block[:5],'little'); comp=int.from_bytes(block[5:8],'little'); raw=int.from_bytes(block[8:11],'little'); method=self.methods[block[11]]
            self.file.seek(disk); data=self.file.read(comp)
            if method=='Oodle':data=decompress(data,raw)
            elif method=='Zlib':data=zlib.decompress(data)
            else:assert method=='None',method
            assert len(data)==raw
            out.append(data)
        return b''.join(out)[offset%self.blocksize:offset%self.blocksize+size]

class ShaderLibrary:
    def __init__(self,io,data):
        self.io=io;r=Reader(data);self.version=r.u32()
        def array(size):return [r.take(size) for _ in range(r.count())]
        self.maps=array(20);self.hashes=array(20);self.groupids=array(12)
        self.mapentries=[struct.unpack('<II',x) for x in array(8)]
        self.entries=[struct.unpack('<Q',x)[0] for x in array(8)]
        self.groups=[struct.unpack('<IIII',x) for x in array(16)]
        self.indices=[struct.unpack('<I',x)[0] for x in array(4)]
        assert r.pos==len(data)
        self.cache={}
    def code(self,index):
        packed=self.entries[index];freq=packed&15;group=(packed>>4)&((1<<30)-1);offset=packed>>34
        gi,gn,raw,comp=self.groups[group]
        if group not in self.cache:
            data=self.io.read(self.groupids[group]);assert len(data)==comp
            self.cache[group]=decompress(data,raw) if comp!=raw else data
        offsets=[self.entries[i]>>34 for i in self.indices[gi:gi+gn]]
        end=min([p for p in offsets if p>offset]+[raw])
        return freq,self.cache[group][offset:end]

if __name__=='__main__':
    io=IoStore(GAME_ROOT/'Subnautica2/Content/Paks/Subnautica2-Windows.utoc')
    for chunk in io.chunks:
        if chunk[-1]==8:
            data=io.read(chunk);lib=ShaderLibrary(io,data)
            print(chunk.hex(),lib.version,len(lib.maps),len(lib.hashes))
            if len(lib.hashes)==10461:
                (ROOT/'Original/global-library-header.bin').write_bytes(data)

