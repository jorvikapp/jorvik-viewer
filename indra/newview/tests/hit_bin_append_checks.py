#!/usr/bin/env python3
"""Execute the production material-bin appends (occ-wave B6: giBinAppend, rtrRecBin) as standalone CPU code.

Both now take ONE atomic per subgroup and distinct bin. Run here on a one-lane subgroup (every subgroup op over one
active lane), many appends in sequence: every entry lands in its bin's list in order, nothing is written past the
capacity, the loop ends, and the bin's indirect dispatch (y = min(groups, ROW), z = rows) is exactly what the per-lane
form left: groups = ceil(min(count, capacity) / 64) -- also when the count runs past the capacity.
"""
import argparse
from pathlib import Path
import subprocess
import tempfile

p = argparse.ArgumentParser()
p.add_argument('root', type=Path)
a = p.parse_args()
s = (a.root / 'indra/vkclean/shaders/clean_deferred_light.comp').read_text()
def function(name):
    start = s.index('void ' + name + '(')
    opening = s.index('{', start)
    depth = 1
    end = opening + 1
    while depth:
        depth += (s[end] == '{') - (s[end] == '}')
        end += 1
    return s[start:end]
cpp = r'''
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <map>
#include <vector>
using uint=uint32_t;
using std::min;
struct uvec4 {uint x=0,y=0,z=0,w=0;uint& operator[](uint i){assert(i<4);return i==0?x:i==1?y:i==2?z:w;}};
struct uvec2 {uint x=0,y=0; uvec2()=default; uvec2(uint v):x(v),y(v){} uvec2(uint a,uint b):x(a),y(b){}};
struct ivec2 {int x=0,y=0;};
struct uvec3 {uint x=0,y=0,z=0;};
uvec3 gl_WorkGroupID{}; uint gl_LocalInvocationIndex=0;
std::map<uint,uvec4> gi_hit;
struct Rec { std::map<uint,uvec4> q; };
using RtrRecords=Rec&;
Rec g_rec;
RtrRecords rtrRec(){return g_rec;}
uint g_cap=0, g_gi_n=0, g_gi_list_base=0, g_gi_pool_base=0;
#define RTR_REC_CAP g_cap
#define RTR_REC_ADDR uvec2{1u,0u}
inline bool all(bool b){return b;}
inline bool equal(uvec2 a,uvec2 b){return a.x==b.x && a.y==b.y;}
constexpr uint GI_HDR_HIT=1u, GI_HDR_BIN0=3u, GI_HDR_CUR=8u, GI_ROW=65535u, RTT_ROW=65535u;
uint giEntries(ivec2){return g_gi_n;}
uint giListBase(ivec2){return g_gi_list_base;}
uint giBinPoolBase(ivec2){return g_gi_pool_base;}
uint atomicAdd(uint& v,uint n){uint old=v;v+=n;return old;}
void atomicMax(uint& v,uint n){v=std::max(v,n);}
// one active lane
uint subgroupMin(uint v){return v;}
uvec4 subgroupBallot(bool b){uvec4 r;r.x=b?1u:0u;return r;}
uint subgroupBallotBitCount(uvec4 b){return b.x&1u;}
uint subgroupBallotExclusiveBitCount(uvec4){return 0u;}
bool subgroupElect(){return true;}
uint subgroupBroadcastFirst(uint v){return v;}
'''
import re
cpp += function('giBinAppend') + '\n'
cpp += s[s.index('uint giBinCurAdd('):s.index('void giBinCompact(')] + '\n'
cpp += function('giBinCompact') + '\n'
for macro in ('RTR_REC_LISTS', 'RTR_HDR_RAW', 'RTR_HDR_CUR', 'RTR_REC_HDRS'):
    val = re.search(r'#define ' + macro + r'\s+(\d+)u', s).group(1)
    cpp += f'#define {macro} {val}u\n'
cpp += function('rtrRecBin').replace('RtrRecords rec', 'Rec& rec') + '\n'
cpp += s[s.index('uint rtrCurAdd('):s.index('void rtrRecCompact(')].replace('RtrRecords rec', 'Rec& rec') + '\n'
cpp += function('rtrRecCompact').replace('RtrRecords rec = rtrRec();', 'Rec& rec = g_rec;') + '\n'
cpp += r'''
static uint want_groups(uint count,uint cap){return (std::min(count,cap)+63u)/64u;}
int main(){
 // GI: n entries, 5 bins -> staging list at listBase -> compacted pool at poolBase
 const uint n=1000u, words=(n+3u)/4u;
 g_gi_n=n; g_gi_list_base=11u+(n+31u)/32u; g_gi_pool_base=g_gi_list_base+words;
 std::vector<uint> wantGi[5];
 uint count[5]={};
 for (uint k=0;k<1300u;++k)   // past the capacity on purpose
 {
  const uint bin=(k*7u+k/3u)%5u;
  giBinAppend(true,k,n,bin,g_gi_list_base);
  giBinAppend(false,99999u,n,bin,g_gi_list_base);   // a lane that does not append: nothing happens
  count[bin]++;
  if (k<n) wantGi[bin].push_back(k);
 }
 for (uint b=0;b<5u;++b)
 {
  const uvec4 h=gi_hit[GI_HDR_BIN0+b];
  assert(h.x==count[b] && "GI bin count");
  assert(h.y==std::min(want_groups(count[b],n),GI_ROW) && h.z==(want_groups(count[b],n)+GI_ROW-1u)/GI_ROW && "GI bin dispatch");
 }
 // Run GI compaction over the staging list (1 lane at a time)
 for (uint lane=0;lane<n;++lane)
 {
  gl_WorkGroupID={lane/64u,0u,0u}; gl_LocalInvocationIndex=lane&63u;
  giBinCompact(ivec2{});
 }
 uint offGi=0u;
 for (uint b=0;b<5u;++b)
 {
  for (uint j=0;j<wantGi[b].size();++j)
  {
   const uint slot=offGi+j;
   if (slot<n) assert(gi_hit[g_gi_pool_base+(slot>>2u)][slot&3u]==wantGi[b][j] && "GI compacted bin order");
  }
  offGi+=std::min(count[b],n);
 }
 for (auto& kv:gi_hit) assert(kv.first<g_gi_pool_base+words && "GI write past compacted pool");

 // RT: 12 bins, capacity g_cap -> staging list at RTR_REC_HDRS+rw -> compacted pool at RTR_REC_HDRS
 g_rec.q.clear(); g_cap=777u;
 const uint rw=(g_cap+3u)/4u; uint rc[12]={};
 std::vector<uint> wantRt[12];
 for (uint k=0;k<2000u;++k)
 {
  const uint bin=(k*5u+1u)%12u;
  rtrRecBin(g_rec,k,bin);
  rc[bin]++;
  if (k<g_cap) wantRt[bin].push_back(k);
 }
 for (uint b=0;b<12u;++b)
 {
  const uvec4 h=g_rec.q[b];
  assert(h.x==rc[b] && "RT bin count");
  assert(h.y==std::min(want_groups(rc[b],g_cap),RTT_ROW) && h.z==(want_groups(rc[b],g_cap)+RTT_ROW-1u)/RTT_ROW && "RT bin dispatch");
 }
 for (uint lane=0;lane<g_cap;++lane)
 {
  gl_WorkGroupID={lane/64u,0u,0u}; gl_LocalInvocationIndex=lane&63u;
  rtrRecCompact();
 }
 uint offRt=0u;
 for (uint b=0;b<12u;++b)
 {
  for (uint j=0;j<wantRt[b].size();++j)
  {
   const uint slot=offRt+j;
   if (slot<g_cap) assert(g_rec.q[RTR_REC_HDRS+slot/4u][slot&3u]==wantRt[b][j] && "RT compacted bin order");
  }
  offRt+=std::min(rc[b],g_cap);
 }
 for (auto& kv:g_rec.q) assert(kv.first<RTR_REC_HDRS+2u*rw && "RT write past raw+pool lists");
}
'''
with tempfile.TemporaryDirectory(prefix='hit-bin-') as td:
    source = Path(td) / 'bin.cpp'
    exe = Path(td) / 'bin'
    source.write_text(cpp)
    subprocess.run(['g++', '-std=c++17', '-O1', '-fsanitize=undefined,address', '-fno-omit-frame-pointer',
                    str(source), '-o', str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
print('PASS extracted production bin appends (GI giBinAppend, RT rtrRecBin): order, capacity, dispatch maxima')
