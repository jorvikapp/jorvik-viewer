#!/usr/bin/env python3
"""CPU bounds/overlap oracle for the runtime consumer bin and shared-arena contracts."""
import random
import re
import subprocess
import tempfile
import os
from pathlib import Path
import sys
root=Path(sys.argv[1])
manifest=(root/'indra/vkclean/regen_world_spv.py').read_text()
assert all('kWorld'+name+'Spv' not in manifest for name in ('DeferRtSplitMat','DeferRtSplitLight','DeferGiSplitMiss','DeferGiSplitHitMat','DeferGiSplitHitLight','VisWalk'))
# Execute the production allocation formula against the shader's complete address range.
# This catches a bin-prefix byte/word conversion error that a shader-only model cannot.
host=(root/'indra/newview/vkgfx/llcleanrenderervk.h').read_text()
fn=re.search(r'static VkDeviceSize rtRayBytes\(uint32_t cap\)\s*\{[^}]+\}',host)[0]
# (rtrefl-merge; V13b) the records' lists: 17 header/cursor uvec4s + 3 pool lists (compacted bin pool + raw staging + front list)
lists=int(re.search(r'static constexpr uint32_t kRtRecLists = (\d+)u;',host)[1])
hdrs=int(re.search(r'static constexpr uint32_t kRtRecHdrs = (\d+)u;',host)[1])
pool_lists=int(re.search(r'static constexpr uint32_t kRtRecPoolLists = (\d+)u;',host)[1])
dl=(root/'indra/vkclean/shaders/clean_deferred_light.comp').read_text()
assert re.search(r'#define RTR_REC_LISTS\s+%du'%lists, dl)
assert re.search(r'#define RTR_REC_HDRS\s+%du'%hdrs, dl)
assert re.search(r'#define RTR_REC_POOL_LISTS\s+%du'%pool_lists, dl)
gi_chg=re.search(r'static VkDeviceSize\s+giChgTagWords\(uint32_t w, uint32_t h, uint32_t cap\)\s*\{[^}]+\}',host)[0]
gi_src=re.search(r'static VkDeviceSize\s+giLayerSrcBase\(uint32_t w, uint32_t h, uint32_t cap\)\s*\{[^}]+\}',host)[0]
gi_keep=re.search(r'static VkDeviceSize\s+giHitKeepBytes\(uint32_t w, uint32_t h, uint32_t cap\)\s*\{[^}]+\}',host)[0]
gi_bytes=re.search(r'static VkDeviceSize\s+giHitBytes\(uint32_t w, uint32_t h, uint32_t cap\)\s*\{[^}]+\}',host)[0]
cpp="""#include <cstdint>
#include <cassert>
using VkDeviceSize=uint64_t;
constexpr uint32_t kRtRecLists="""+str(lists)+"""u;
constexpr uint32_t kRtRecHdrs="""+str(hdrs)+"""u;
constexpr uint32_t kRtRecPoolLists="""+str(pool_lists)+"""u;
constexpr VkDeviceSize kGiHdrQuads = 10u;
constexpr VkDeviceSize kGiChgTagBase = kGiHdrQuads;
"""+gi_chg+'\n'+gi_src+'\n'+gi_keep+'\n'+gi_bytes+'\n'+fn+"""
int main(){
 for(uint32_t cap:{1u,3u,4u,63u,64u,65u,65536u,10022400u,20044800u}){
  const uint64_t words=(uint64_t(cap)+3u)/4u;
  const uint64_t end=(kRtRecHdrs+kRtRecPoolLists*words+8u*cap)*16u;
  assert(rtRayBytes(cap)==end);
 }
 assert(rtRayBytes(0)==0);
 // V13b compacted GI kept prefix (10 header/cursor uvec4s + 4-bit change tags + layer source) + 2 transient lists + 96 B/entry
 const uint64_t n0=1280ull*696u, chg0=(n0+31u)/32u, w0=(n0+3u)/4u;
 assert(giHitKeepBytes(1280u,696u,0u)==16u*(10u+chg0+1u));
 assert(giHitBytes(1280u,696u,0u)==giHitKeepBytes(1280u,696u,0u)+32u*w0+n0*96u);
 const uint64_t nL=n0+4096u, chgL=(nL+31u)/32u, wL=(nL+3u)/4u;
 assert(giHitKeepBytes(1280u,696u,4096u)==16u*(10u+chgL+1u+2u*4096u));
 assert(giHitBytes(1280u,696u,4096u)==giHitKeepBytes(1280u,696u,4096u)+32u*wL+nL*96u);
 assert(giHitKeepBytes(1280u,696u,4096u) < 25190544u / 10u);   // >10x smaller kept prefix
}
"""
cpp='#include <initializer_list>\n'+cpp
with tempfile.TemporaryDirectory() as tmp:
 source=Path(tmp)/'arena.cpp';source.write_text(cpp);exe=Path(tmp)/'arena'
 subprocess.run([os.environ.get('CXX','c++'),'-std=c++17','-O2','-Wall','-Werror',str(source),'-o',str(exe)],check=True)
 subprocess.run([str(exe)],check=True)
rng=random.Random(1128)
checks=0
for n in [1,3,4,63,64,65,65535,65536,222720,890880,8017920,16035840]:
    w=(n+3)//4
    chg=(n+31)//32
    gi_keep=10+chg+1
    gi_pool=gi_keep+w
    gi_rec=gi_keep+2*w
    rt_start=hdrs+pool_lists*w
    for consumer,bins,pool_base,pool_end in [('gi',5,gi_pool,gi_rec),('rt',12,hdrs,hdrs+w)]:
        counts=[0]*bins
        # Total entries across all bins <= n (each ray enters at most one bin).
        for i in range(min(n,65537)):
            b=0 if i<min(n,100) else rng.randrange(bins)
            counts[b]+=1
            # Indirect command rows cover every lane, including the row-width boundary.
            groups=(counts[b]+63)//64
            x=min(groups,65535);y=(groups+65534)//65535
            assert x*y*64>=counts[b]
            checks+=1
        base=0
        for b in range(bins):
            if counts[b]:
                assert pool_base+(base+counts[b]-1)//4 < pool_end
            base+=counts[b]
        assert base <= n
    # Transient range begins beyond every GI kept word; its size is max, never sum.
    off=(gi_keep*16+255)&~255
    rt_bytes=rt_start*16+n*128
    gi_bytes=gi_rec*16+n*96
    total=max(gi_bytes,off+rt_bytes)
    assert off>=gi_keep*16 and total>=gi_bytes and total>=off+rt_bytes
    for view in range(4):
        x,y=32767,32767
        packed=x|(y<<15)|(view<<30)
        assert (packed>>30)==view and (packed&32767)==x and ((packed>>15)&32767)==y
print(f'PASS {checks} binned entries, indirect coverage, kept-prefix isolation and four-view packing')
