#!/usr/bin/env python3
"""Regenerate mask/repair/fingerprint metadata; no source RGB in output.
Requires only for development: NumPy, Pillow, the owner's native diagnostic
PNG and approved geometry masks JSON. The compiled game uses C++ and zlib."""
import argparse,json,numpy as np,zlib
from pathlib import Path
from PIL import Image
def main():
    a=argparse.ArgumentParser()
    a.add_argument('diagnostic',type=Path);a.add_argument('masks',type=Path);a.add_argument('output',type=Path)
    q=a.parse_args()
    m=json.loads(q.masks.read_text());alpha=np.array(m['alpha_u8'],dtype=np.uint8)
    cap=np.asarray(Image.open(q.diagnostic).convert('RGB'))
    assert cap.shape[0]==646 and cap.shape[1] in (1460,1752)
    raw=np.array([[cap[233+110*s:269+110*s,28+208*i:76+208*i]for i in range(7)]for s in range(4)],dtype=np.uint16)
    raw565=(raw[...,0]>>3)<<11|(raw[...,1]>>2)<<5|(raw[...,2]>>3)
    def fnv(a):
        h=14695981039346656037
        for v in a.ravel():
            for b in (int(v)&255,int(v)>>8):h=((h^b)*1099511628211)&((1<<64)-1)
        return h
    # These white samples contain no data from any game resource.
    noise=np.stack([np.random.default_rng(600+s).normal(size=(128,128)).astype('<f4')for s in range(4)])
    packed=zlib.compress(noise.tobytes(),9)
    def rows(values,n=24):
        v=list(values);return '\n'.join('    '+','.join(map(str,v[i:i+n]))+',' for i in range(0,len(v),n))
    rep=[(i,s,y,x)for i,states in enumerate(m['repairs_yx'])for s,ps in enumerate(states)for y,x in ps]
    out='''// Geometry-only alpha masks and repair coordinates from the approved user
// component prototype. No source colour raster or texture is included.
// The compressed float32 white Gaussian noise is independent of the game:
// NumPy default_rng(600+s).normal((128,128)), rounded to IEEE754 float32.
// Verified identical C texture rank colour selection at all 65,536 texels
// versus float64 noise on the authorized diagnostic. Existing zlib decodes it.
#pragma once
#include "fixed_ints.h"
#include <cstdint>
namespace battlecomponents_metadata {
inline constexpr u8 alpha[7][1728]={
'''
    out+='\n'.join('{\n'+rows(a)+'\n},'for a in alpha)+'\n};\n'
    out+='struct Repair {u8 icon,state,y,x;};\ninline constexpr Repair repairs[]={\n'+''.join('    {%d,%d,%d,%d},\n'%r for r in rep)+'};\n'
    out+='inline constexpr std::uint64_t fingerprints[4][7]={\n'+''.join('{'+','.join(f'0x{fnv(a):016x}ULL'for a in st)+'},\n' for st in raw565)+'};\n'
    out+='inline constexpr unsigned char gaussian_deflate[]={\n'+rows(packed,36)+'\n};\n}\n'
    q.output.write_text(out)
if __name__=='__main__':main()
