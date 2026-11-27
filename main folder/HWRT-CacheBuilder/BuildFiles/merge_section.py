"""Preserve original shader objects/code and add only missing donor permutations.

Frozen FShader offsets are verified against Subnautica's matching PDB:
Type=0xc0, VFType=0xc8, ResourceIndex=0xd4.
"""
import hashlib,struct
from shader_sections import Reader,sections
from iostore_read import IoStore,ShaderLibrary,ROOT,GAME_ROOT
P=lambda n:struct.pack('<I',n)
Q=lambda n:struct.pack('<Q',n)
MASK=(1<<64)-1

def ptr(data,where):
    packed=struct.unpack_from('<q',data,where)[0]
    assert packed&1
    return where+(packed>>24),packed&0xffffff

def writeptr(data,where,target,low=1):
    struct.pack_into('<Q',data,where,(((target-where)<<24)&MASK)|low)

def shaderhash(key):
    lo=int.from_bytes(bytes.fromhex(key[0]),'little');hi=key[1];k=0x9ddfea08eb382d69
    a=((lo^hi)*k)&MASK;a^=a>>47
    b=((hi^a)*k)&MASK;b^=b>>47
    return ((b*k)&MASK)&65535

def merge(old,donor):
    assert old['flags']==donor['flags']==5
    assert old['frozen'][96:104]==donor['frozen'][96:104]
    assert not old['nf'] and not donor['nf']
    for e in (old,donor):assert struct.unpack_from('<I',e['frozen'],80)[0]==0,'Shader pipelines need a separate merge'
    io=IoStore(GAME_ROOT/'Subnautica2/Content/Paks/Subnautica2-Windows.utoc')
    lib=ShaderLibrary(io,(ROOT/'Original/global-library-header.bin').read_bytes())
    mi=lib.maps.index(bytes.fromhex(old['resource_hash']));at,n=lib.mapentries[mi]
    indices=lib.indices[at:at+n]
    oldhashes=[lib.hashes[i] for i in indices]
    empty_symbols=donor['resources'][0][-64:]
    assert int.from_bytes(empty_symbols[24:32],'big')==64
    codes={}
    for i,h in zip(indices,oldhashes):
        freq,code=lib.code(i)
        optional=struct.unpack('<i',code[-4:])[0];assert 0<=optional<=len(code)
        header=struct.pack('<iiBBH',len(code),len(code)-optional,freq,0,0)
        codes[h]=Q(len(header))+header+Q(len(code))+code+empty_symbols
    for h,resource in zip(donor['hashes'],donor['resources']):codes.setdefault(h,resource)
    hashes=sorted(codes)
    resource_indices={h:i for i,h in enumerate(hashes)}
    oldri=[resource_indices[h] for h in oldhashes]
    donorri=[resource_indices[h] for h in donor['hashes']]
    deps=list(old['deps']);depkeys={Reader(x).name():i for i,x in enumerate(deps)}
    depmap=[]
    for entry in donor['deps']:
        name=Reader(entry).name()
        if name in depkeys:
            index=depkeys[name]
            assert deps[index]==entry,('Incompatible frozen type layout',name)
        else:
            index=len(deps);depkeys[name]=index;deps.append(entry)
        depmap.append(index)
    types=[old['types'][i:i+8] for i in range(0,len(old['types']),8)]
    donor_types=[donor['types'][i:i+8] for i in range(0,len(donor['types']),8)]
    for t in donor_types:
        if t not in types:types.append(t)
    typemap=[types.index(t) for t in donor_types]
    data=bytearray(old['frozen'])
    data.extend(b'\0'*((-len(data))%8));base=len(data);data.extend(donor['frozen'])
    keys=list(old['keys']);objects=[]
    for section,shift,ri,tm in [(old,0,oldri,None),(donor,base,donorri,typemap)]:
        array,_=ptr(section['frozen'],56)
        seen=set()
        for i,key in enumerate(section['keys']):
            obj,low=ptr(section['frozen'],array+i*8);obj+=shift
            if obj not in seen:
                seen.add(obj)
                ti=struct.unpack_from('<Q',data,obj+0xc0)[0];assert ti&1
                if tm is not None:struct.pack_into('<Q',data,obj+0xc0,(tm[ti>>1]<<1)|1)
                assert struct.unpack_from('<Q',data,obj+0xc8)[0]==0,'Unexpected vertex factory'
                idx=struct.unpack_from('<i',data,obj+0xd4)[0];assert 0<=idx<len(ri)
                struct.pack_into('<i',data,obj+0xd4,ri[idx])
            if shift==0:objects.append((obj,low))
            elif key not in keys:
                typeindex=(low>>1)-1
                if typeindex>=0:low=((depmap[typeindex]+1)<<1)|1
                keys.append(key);objects.append((obj,low))
    def append(blob):
        data.extend(b'\0'*((-len(data))%8));offset=len(data);data.extend(blob);return offset
    count=len(keys);bucketcount=1
    while bucketcount<count*2:bucketcount*=2
    buckets=[0xffffffff]*bucketcount;links=[0xffffffff]*count
    for index,key in enumerate(keys):
        bucket=shaderhash(key)&(bucketcount-1);links[index]=buckets[bucket];buckets[bucket]=index
    writeptr(data,0,append(b''.join(P(x) for x in buckets)))
    writeptr(data,8,append(b''.join(P(x) for x in links)))
    struct.pack_into('<II',data,16,bucketcount-1,count)
    for where,blob,size in [(24,b''.join(bytes.fromhex(k[0]) for k in keys),8),(40,b''.join(P(k[1]) for k in keys),4)]:
        writeptr(data,where,append(blob));struct.pack_into('<II',data,where+8,count,count)
    array=append(b'\0'*(count*8))
    for i,(obj,low) in enumerate(objects):writeptr(data,array+i*8,obj,low)
    writeptr(data,56,array);struct.pack_into('<II',data,64,count,count)
    def relocated(groups,shift,kind):
        result=[]
        for name,patches in groups:
            result.append((name,[(a,b+shift) for a,b in patches] if kind=='vt' else [p+shift for p in patches]))
        return result
    vt=old['vtables']+relocated(donor['vtables'],base,'vt')
    sn=old['script_names']+relocated(donor['script_names'],base,'name')
    mn=old['memory_names']+relocated(donor['memory_names'],base,'name')
    raw=P(8)+P(5)+P(len(data))+data+P(len(deps))+b''.join(deps)
    raw+=P(len(types))+P(0)+b''.join(types)+P(len(vt))+P(len(sn))+P(len(mn))
    for name,patches in vt:raw+=name+P(len(patches))+b''.join(P(a)+P(b) for a,b in patches)
    for name,patches in sn+mn:raw+=name+P(len(patches))+b''.join(P(p) for p in patches)
    raw+=P(0)+old['platform_raw']+hashlib.sha1(b''.join(hashes)).digest()
    raw+=P(len(hashes))+b''.join(hashes)+P(len(hashes))+b''.join(codes[h] for h in hashes)
    return {'raw':bytes(raw),'keys':keys,'index':old['index'],'frozen':bytes(data)}

