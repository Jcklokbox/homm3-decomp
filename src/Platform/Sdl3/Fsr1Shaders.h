// AMD FidelityFX Super Resolution 1: EASU and RCAS, adapted to GLSL ES 1.00
// from the scalar FP32 routines in ffx_fsr1.h (v1.0.2):
// https://github.com/GPUOpen-Effects/FidelityFX-FSR/blob/a21ffb8f6c13233ba336352bdff293894c706575/ffx-fsr/ffx_fsr1.h
//
// Copyright (c) 2021 Advanced Micro Devices, Inc. All rights reserved.
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files(the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and / or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions :
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
// THE SOFTWARE.
#ifndef HOMM3_PLATFORM_SDL3_FSR1_SHADERS_H
#define HOMM3_PLATFORM_SDL3_FSR1_SHADERS_H

namespace platform::window::fsr1 {

// The 12 source taps replace textureGather, not available in GLES2. The
// arithmetic is the scalar FsrEasuF/FsrEasuTapF/FsrEasuSetF with ordinary
// high-precision reciprocals and reciprocal square roots instead of the
// reference's bit approximations. Colors are display-encoded (not linear).
inline constexpr char kEasu[] = R"(
precision highp float;
uniform highp sampler2D picture;
uniform vec2 size;
varying highp vec2 place;

float luma(vec3 c) { return c.b * 0.5 + (c.r * 0.5 + c.g); }
vec3 readTap(vec2 p) { return texture2D(picture, (p + 0.5) / size).rgb; }

void easuSet(inout vec2 dir, inout float len, float w,
             float a, float b, float c, float d, float e)
{
    vec2 gradient = vec2(d-b, e-a);
    vec2 norm = max(abs(vec2(d,e)-c), abs(c-vec2(b,a)));
    // No edge contributes no length, even for a completely flat 0/0 area.
    vec2 mag = clamp(abs(gradient) / max(norm, vec2(1.e-8)), 0.0, 1.0);
    dir += gradient * w;
    len += dot(mag, mag) * w;
}

void easuTap(inout vec3 color, inout float weight, vec2 off,
             vec2 dir, vec2 len, float lob, float clp, vec3 c)
{
    vec2 v = vec2(dot(off, dir), dot(off, vec2(-dir.y, dir.x))) * len;
    float d2 = min(dot(v, v), clp);
    float wb = 0.4*d2 - 1.0;
    float wa = lob*d2 - 1.0;
    wb *= wb;
    wa *= wa;
    wb = (25.0/16.0)*wb - (25.0/16.0 - 1.0);
    float w = wb * wa;
    color += c * w;
    weight += w;
}

void main()
{
    // FsrEasuCon's output-center to source-center transform is provided
    // by interpolating 'place' over the output rectangle.
    vec2 pp = place - 0.5;
    vec2 fp = floor(pp);
    pp -= fp;

    // The original twelve-tap footprint:
    //    b c
    //  e f g h
    //  i j k l
    //    n o
    vec3 b=readTap(fp+vec2(0,-1));
    vec3 c=readTap(fp+vec2(1,-1));
    vec3 e=readTap(fp+vec2(-1,0));
    vec3 f=readTap(fp);
    vec3 g=readTap(fp+vec2(1,0));
    vec3 h=readTap(fp+vec2(2,0));
    vec3 i=readTap(fp+vec2(-1,1));
    vec3 j=readTap(fp+vec2(0,1));
    vec3 k=readTap(fp+vec2(1,1));
    vec3 l=readTap(fp+vec2(2,1));
    vec3 n=readTap(fp+vec2(0,2));
    vec3 o=readTap(fp+vec2(1,2));
    float bL=luma(b), cL=luma(c), eL=luma(e), fL=luma(f);
    float gL=luma(g), hL=luma(h), iL=luma(i), jL=luma(j);
    float kL=luma(k), lL=luma(l), nL=luma(n), oL=luma(o);
    vec2 dir = vec2(0.0);
    float len = 0.0;
    easuSet(dir,len,(1.0-pp.x)*(1.0-pp.y), bL,eL,fL,gL,jL);
    easuSet(dir,len,pp.x*(1.0-pp.y), cL,fL,gL,hL,kL);
    easuSet(dir,len,(1.0-pp.x)*pp.y, fL,iL,jL,kL,nL);
    easuSet(dir,len,pp.x*pp.y, gL,jL,kL,lL,oL);
    float dirR = dot(dir, dir);
    if (dirR < 1.0/32768.0)
        dir = vec2(1.0, 0.0);
    else
        dir *= inversesqrt(dirR);
    len *= 0.5;
    len *= len;
    float stretch = dot(dir, dir) / max(abs(dir.x), abs(dir.y));
    vec2 len2 = vec2(1.0 + (stretch-1.0)*len, 1.0-0.5*len);
    float lob = 0.5 + (0.25-0.04-0.5)*len;
    float clp = 1.0/lob;
    vec3 min4 = min(min(f,g), min(j,k));
    vec3 max4 = max(max(f,g), max(j,k));
    vec3 color = vec3(0.0);
    float weight = 0.0;
    easuTap(color,weight,vec2( 0,-1)-pp,dir,len2,lob,clp,b);
    easuTap(color,weight,vec2( 1,-1)-pp,dir,len2,lob,clp,c);
    easuTap(color,weight,vec2(-1, 1)-pp,dir,len2,lob,clp,i);
    easuTap(color,weight,vec2( 0, 1)-pp,dir,len2,lob,clp,j);
    easuTap(color,weight,vec2( 0, 0)-pp,dir,len2,lob,clp,f);
    easuTap(color,weight,vec2(-1, 0)-pp,dir,len2,lob,clp,e);
    easuTap(color,weight,vec2( 1, 1)-pp,dir,len2,lob,clp,k);
    easuTap(color,weight,vec2( 2, 1)-pp,dir,len2,lob,clp,l);
    easuTap(color,weight,vec2( 2, 0)-pp,dir,len2,lob,clp,h);
    easuTap(color,weight,vec2( 1, 0)-pp,dir,len2,lob,clp,g);
    easuTap(color,weight,vec2( 1, 2)-pp,dir,len2,lob,clp,o);
    easuTap(color,weight,vec2( 0, 2)-pp,dir,len2,lob,clp,n);
    gl_FragColor = vec4(clamp(color / weight, min4, max4), 1.0);
}
)";

// FsrRcasF, scalar RGB in vector form. The EASU texture is a real
// framebuffer: unlike the uploaded game picture, row zero is its bottom.
inline constexpr char kRcas[] = R"(
precision highp float;
uniform highp sampler2D picture;
uniform vec2 size;
varying highp vec2 place;
vec3 readTap(vec2 p)
{
    vec2 uv = (p + 0.5) / size;
    return texture2D(picture, vec2(uv.x, 1.0-uv.y)).rgb;
}
void main()
{
    vec2 p = floor(place);
    vec3 b = readTap(p + vec2(0,-1));
    vec3 d = readTap(p + vec2(-1,0));
    vec3 e = readTap(p);
    vec3 f = readTap(p + vec2(1,0));
    vec3 h = readTap(p + vec2(0,1));
    vec3 mn4 = min(min(b,d), min(f,h));
    vec3 mx4 = max(max(b,d), max(f,h));
    // Reference limiters, with finite denominators for pure black/white.
    vec3 hitMin = min(mn4,e) / max(4.0*mx4, vec3(1.e-8));
    vec3 hitMax = (1.0-max(mx4,e)) / min(4.0*mn4-4.0, vec3(-1.e-8));
    vec3 lobes = max(-hitMin, hitMax);
    float lobe = max(-0.1875, min(max(max(lobes.r,lobes.g),lobes.b),0.0));
    // FsrRcasCon: 0.5 stops down from maximum sharpness, no noise filter.
    lobe *= 0.7071067811865476;
    vec3 c = (lobe*(b+d+h+f)+e) / (4.0*lobe+1.0);
    gl_FragColor = vec4(c, 1.0);
}
)";
}
#endif
