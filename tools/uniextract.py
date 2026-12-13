#!/usr/bin/env python3
# UniInstaller-Pakete (GEOS-VM-Dateien) auspacken - Johannes Moeller 2026, Apache 2.0
import sys, struct, os
def u16(b,o): return struct.unpack_from('<H',b,o)[0]
def u32(b,o): return struct.unpack_from('<I',b,o)[0]
def parse(path, outdir):
    d=open(path,'rb').read()
    assert d[:4]==b'\xc7\x45\xc1\x53'
    vm=0x100
    assert u16(d,vm)==0xadeb
    hsize=u16(d,vm+2); hpos=u32(d,vm+4)+vm
    hdr=d[hpos:hpos+hsize]
    blocks={}
    for h in range(0x20, hsize-11, 12):
        size=u16(hdr,h+6); pos=u32(hdr,h+8)
        if size and pos+vm+size<=len(d): blocks[h]=(pos+vm,size)
    n=0
    for h,(pos,size) in sorted(blocks.items(), key=lambda x:x[1][0]):
        b=d[pos:pos+size]
        i=b.find(b'\xff\xff\xff\xff\x00\x00\x00\x00')
        if i<0: continue
        j=i+8; ents=[]; last=-1
        while j+8<=len(b):
            l=u32(b,j); s=u16(b,j+4); hh=u16(b,j+6)
            if hh not in blocks or l<=last or l>100000: break
            ents.append((l,s,hh)); last=l; j+=8
        if len(ents)<1: continue
        # determine element size from first entry
        out=bytearray(); prev=-1
        for l,s,hh in ents:
            cnt=l-prev; prev=l
            bp,bs=blocks[hh]; blk=d[bp:bp+bs]
            # Datenbereich eines HugeArray-Blocks beginnt bei 0x26
            out+=blk[0x26:0x26+(s-0x28)]
        n+=1
        name=None
        if out[:4]==b'\xc7\x45\xc1\x53': name=out[4:40].split(b'\0')[0].decode('cp437')
        fn=os.path.join(outdir,f'file{n:02d}.bin')
        open(fn,'wb').write(out)
        print(fn, len(out), name, 'dirblock@%x'%pos, len(ents))
os.makedirs(sys.argv[2],exist_ok=True)
parse(sys.argv[1],sys.argv[2])
