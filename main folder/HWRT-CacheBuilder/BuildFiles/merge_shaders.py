"""Merge selected donor additions while retaining original shader permutations and code."""
import ctypes, json, struct, sys
from pathlib import Path
from shader_sections import sections

ROOT=Path(__file__).resolve().parent
hashlib=ctypes.CDLL(str(ROOT/'Tools/ShaderHash.dll'))
hashlib.HashName.argtypes=[ctypes.c_char_p]
hashlib.HashName.restype=ctypes.c_uint64
def hashname(name):
    return struct.pack('<Q',hashlib.HashName(name.upper().encode('ascii')))

def main():
    original=sections(ROOT/'Original/Engine/GlobalShaderCache-PCD3D_SM6.bin')
    donor=sections(ROOT/'ShaderCook/Saved/CookGlobalShaders/Windows/Engine/GlobalShaderCache-PCD3D_SM6.bin')
    if (ROOT/'terrain-converter.bin').exists():
        donor+=sections(ROOT/'terrain-converter.bin')
    added=[]
    replacements={}
    for name in sys.argv[1:]:
        hashed=hashname(name)
        matches=[e for e in donor if hashed in e['types']]
        assert len(matches)==1,(name,len(matches))
        section=matches[0]
        assert section['flags']==5 and not section['shared'],'Expected cooked, inline Windows section'
        existing=[e for e in original if section['frozen'][96:104]==e['frozen'][96:104]]
        if existing:
            assert len(existing)==1
            old=existing[0]
            from merge_section import merge
            if set(section['keys'])-set(old['keys']):
                replacements[old['index']]=merge(old,section)
        elif section['frozen'][96:104] not in [s['frozen'][96:104] for s in added]: added.append(section)
    assert added or replacements,'No sections selected'
    target=ROOT/'Patch/Engine/GlobalShaderCache-PCD3D_SM6.bin'
    target.parent.mkdir(parents=True,exist_ok=True)
    merged=[replacements.get(e['index'],e) for e in original]+added
    target.write_bytes(struct.pack('<I',len(merged))+b''.join(e['raw'] for e in merged))
    verified=sections(target)
    assert all(a['raw']==b['raw'] for a,b in zip(merged,verified))
    report={'requested_types':sys.argv[1:],'original_sections':len(original),'added_sections':len(added),'replaced_sections':list(replacements),'unchanged_sections':len(original)-len(replacements),'bytes':target.stat().st_size}
    (ROOT/'merge-report.json').write_text(json.dumps(report,indent=2))
    print(json.dumps(report,indent=2))

if __name__=='__main__': main()
