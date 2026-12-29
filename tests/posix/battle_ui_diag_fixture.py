"""Tiny original synthetic LOD fixture: no game content, validates the local
PNG path using the actual executable/DEF decoding and all four frame states."""
import hashlib,os,struct,subprocess,sys,tempfile,zlib
from pathlib import Path
def lod(path,members):
    members=sorted(members,key=lambda x:x[0].lower())
    hdr=struct.pack('<4sII80s',b'LOD\0',200,len(members),b'')
    directory=b'';body=b''
    for name,kind,data in members:
        packed=zlib.compress(data);directory+=struct.pack('<16sIIII',name.encode(),92+32*len(members)+len(body),len(data),kind,len(packed));body+=packed
    path.write_bytes(hdr+directory+body)
palette=bytearray(768)
for idx,rgb in {10:(65,45,24),11:(220,192,120),12:(10,9,6),13:(250,10,5),14:(0,250,0),15:(0,50,255)}.items():
    palette[idx*3:idx*3+3]=bytes(rgb)
def sprite(n):
    w,h=48,36;frames=[]
    for state in range(4):
        rows=[]
        for y in range(h):
            row=bytes(14 if (22<=x<27 or 16<=y<21) else 11 if x<2 or y<2 else 12 if x>=46 or y>=34 else 13+state%3 if 8<x<15 and 6<y<12 else 10 for x in range(w))
            rows.append(bytes((255,w-1))+row)
        data=b''.join(struct.pack('<I',h*4+sum(map(len,rows[:i]))) for i in range(h))+b''.join(rows)
        frames.append(struct.pack('<8I',len(data),1,w,h,w,h,0,0)+data)
    hdr=struct.pack('<4I',71,w,h,1)+bytes(palette)+struct.pack('<4I',0,4,0,0)
    names=b''.join(struct.pack('<13s',f'b{n}s{state}.bmp'.encode()) for state in range(4))
    off=len(hdr)+len(names)+4*4
    offsets=b''.join(struct.pack('<I',off+sum(map(len,frames[:i]))) for i in range(4))
    return hdr+names+offsets+b''.join(frames)
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
with tempfile.TemporaryDirectory(prefix='homm3-diag-fixture-') as t:
    root=Path(t);game=root/'game';data=game/'Data';data.mkdir(parents=True)
    lod(data/'h3sprite.lod',[(f'icm00{i}.def',71,sprite(i)) for i in range(1,8)]+[('twcrport.def',71,sprite(8))])
    lod(data/'h3ab_spr.lod',[])
    texture=bytes(10+(i%16==0) for i in range(256))
    lod(data/'h3bitmap.lod',[('diboxbck.pcx',16,struct.pack('<3I',len(texture),16,16)+texture+bytes(palette))])
    lod(data/'h3ab_bmp.lod',[])
    before={p.name:sha(p)for p in data.iterdir()}
    out=root/'panel.png';user=root/'empty-profile';env=dict(os.environ,HOMM3_DATA=str(game),HOMM3_USER_DATA=str(user),HOMM3_INPUT_RECORD='off',HOMM3_RENDER_BATTLE_UI=str(out),SDL_VIDEODRIVER='offscreen')
    env.pop('HOMM3_INPUT_REPLAY',None)
    result=subprocess.run([sys.argv[1]],env=env,capture_output=True,text=True,timeout=15)
    print(result.stdout,result.stderr)
    assert result.returncode==0,result.returncode
    assert out.read_bytes()[:8]==b'\x89PNG\r\n\x1a\n'
    assert struct.unpack('>II',out.read_bytes()[16:24])==(1752,646)
    assert {p.name:sha(p)for p in data.iterdir()}==before
    if len(sys.argv)>2:Path(sys.argv[2]).write_bytes(out.read_bytes())
    print('Seven synthetic button DEFs × four states plus synthetic portrait DEF, full SDL panel PNG; archives unchanged.')
