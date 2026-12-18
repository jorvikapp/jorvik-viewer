#!/usr/bin/env python3
"""Exercise exact service admission code with a background-first flood.

Constants, Priority, slot selection and byte refusal come from production source
(Impl::admitSlot, which submit() and wouldAdmit() both call).
The fixture supplies occupancy/byte ledgers and commits accepted charges; it does
not run workers, allocate Vulkan buffers, or prove GPU fence completion.
"""
from __future__ import annotations

import argparse
import hashlib
import pathlib
import re
import subprocess


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--source-root", required=True, type=pathlib.Path)
    ap.add_argument("--out", required=True, type=pathlib.Path)
    ap.add_argument("--run", action="store_true")
    args = ap.parse_args()
    root, out = args.source_root.resolve(), args.out.resolve()
    if out == root or root not in out.parents:
        raise SystemExit("output must be a dedicated directory under the owned source root")
    service = root / "indra/newview/vkgfx/llvktextureprepservice.cpp"
    header = root / "indra/newview/vkgfx/llvktextureprepservice.h"
    contract = root / "indra/newview/vkgfx/llvktextureprep.h"
    source = service.read_text()
    # (the direct-stage constants alias llvkmediadirect's, which admission does not use)
    constants = "\n".join(c for c in re.findall(r"    static constexpr uint(?:32|64)_t k\w+ = [^;]+;", header.read_text())
                          if "::" not in c)
    priority = re.search(r"enum class Priority : uint8_t\s*\{[^}]+\};", contract.read_text())
    refusal = re.search(r"enum class Refusal : uint8_t\s*\{[^}]+\};", header.read_text())
    if not constants or not priority or not refusal:
        raise RuntimeError("production constants or priority definition missing")
    head = source.index("    uint32_t admitSlot(Priority priority, uint64_t inputCharge, uint64_t outputBytes,")
    start = source.index("    {\n", head)
    # the lane helpers admitSlot calls (laneStageLimit / copyLaneCeiling / slotFree / pickSlot)
    helpers = source[source.index("    static uint64_t laneStageLimit(Priority priority) noexcept"):head]
    tail = "        return slotIndex;\n    }\n"
    end = source.index(tail, start) + len(tail)   # (the copy lane returns earlier, indented deeper)
    admission = source[start:end]
    submit_body = source[source.index("LLVKTexturePrepService::submit("):
                         source.index("    Impl::Slot& slot = mImpl->slots[slotIndex];")]
    if ("mImpl->admitSlot(priority, inputCharge, workspace.outputBytes," not in submit_body
            or "workspace.scratchBytes, stageLimit, copyLane, &why);" not in submit_body):
        raise RuntimeError("submit() no longer admits through Impl::admitSlot")
    would = source[source.index("bool LLVKTexturePrepService::wouldAdmit("):
                   source.index("LLVKTexturePrepService::Usage LLVKTexturePrepService::usage()")]
    if "mImpl->admitSlot(priority, inputBytes + inputMetadata, outputBytes, scratchBytes, stageLimit, copyChain)" not in would:
        raise RuntimeError("wouldAdmit() no longer predicts submit() through Impl::admitSlot")
    generated = r'''#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
void require(bool value, const char* name) {
  if (!value) { std::cerr << "FAIL: " << name << '\n'; std::exit(1); }
}
'''+priority.group()+r'''
enum class QueueResult { Accepted, Deferred };
struct Service {
'''+constants+r'''
  '''+refusal.group()+r'''
  struct Slot { bool used=false, retired=false; uint32_t generation=0; };
  struct Impl {
    std::array<Slot,kTicketCount> slots{};
    uint64_t inputUsed=0, activeStageUsed=0, scratchUsed=0, copyStageUsed=0, copyInputUsed=0;
'''+helpers+r'''    uint32_t admitSlot(Priority priority, uint64_t inputCharge, uint64_t outputBytes,
                       uint64_t scratchBytes, uint64_t& stageLimit, bool copyLane = false,
                       Refusal* why = nullptr) const noexcept
'''+admission+r'''  } ledger;
  Impl* mImpl=&ledger;
  uint32_t selected=kTicketCount;
  Refusal why=Refusal::Count;
  // copyLane: a world CopyCompressed job (the copy lane: its own slots and ledgers).
  QueueResult submit(Priority priority, uint64_t inputCharge=1,
                     uint64_t stageCharge=1, uint64_t scratchCharge=1, bool copyLane=false) {
    struct { uint64_t outputBytes, scratchBytes; } workspace{stageCharge,scratchCharge};
    uint64_t stageLimit=0;
    why=Refusal::Count;
    const uint32_t slotIndex=mImpl->admitSlot(priority,inputCharge,workspace.outputBytes,
                                              workspace.scratchBytes,stageLimit,copyLane,&why);
    if (slotIndex==kTicketCount) return QueueResult::Deferred;
    // Endpoint model: production has already checked every ledger above.
    selected=slotIndex;
    auto& slot=mImpl->slots[slotIndex];
    slot.used=true; ++slot.generation;
    (copyLane ? mImpl->copyInputUsed : mImpl->inputUsed)+=inputCharge;
    (copyLane ? mImpl->copyStageUsed : mImpl->activeStageUsed)+=workspace.outputBytes;
    mImpl->scratchUsed+=workspace.scratchBytes;
    return QueueResult::Accepted;
  }
};
int main() {
  constexpr uint64_t MiB=1ull<<20;
  constexpr auto accepted=QueueResult::Accepted, deferred=QueueResult::Deferred;
  require(Service::kSharedSlots==128 && Service::kPriorityReserve==8 && Service::kCopySlots==32
          && Service::kTicketCount==160, "shared 128 (self 8) + copy 32 slots");
  // SHARED LANES (pixel / UI): the original partition, untouched by the copy lane.
  Service service;
  for (unsigned i=0; i<96; ++i) {
    require(service.submit(Priority::Background)==accepted, "background capacity");
    require(service.selected==i, "background shared partition");
  }
  for (unsigned i=0; i<256; ++i)
    require(service.submit(Priority::Background)==deferred, "background flood leaves visible reserve");
  require(service.why==Service::Refusal::NoSlot, "background refusal: no slot");
  for (unsigned i=96; i<120; ++i) {
    require(service.submit(Priority::Visible)==accepted, "visible admitted after background flood");
    require(service.selected==i, "visible partition");
  }
  require(service.submit(Priority::Visible)==deferred, "visible cannot consume self reserve");
  for (unsigned i=120; i<128; ++i) {
    require(service.submit(Priority::SelfOrHud)==accepted, "self admitted after world flood");
    require(service.selected==i, "self partition");
  }
  require(service.submit(Priority::SelfOrHud)==deferred, "pixel jobs never take a copy slot");
  require(service.ledger.inputUsed==128 && service.ledger.activeStageUsed==128
          && service.ledger.scratchUsed==128, "refusals do not charge or evict occupied slots");

  Service visibleFirst;
  for (unsigned i=0; i<120; ++i)
    require(visibleFirst.submit(Priority::Visible)==accepted, "visible borrows shared slots");
  require(visibleFirst.submit(Priority::Visible)==deferred, "visible borrowing stays bounded");
  Service selfFirst;
  for (unsigned i=0; i<128; ++i)
    require(selfFirst.submit(Priority::SelfOrHud)==accepted, "self borrows world slots");
  require(selfFirst.submit(Priority::SelfOrHud)==deferred, "self borrowing stays bounded");
  Service retired;
  retired.ledger.slots[96].retired=true;
  retired.ledger.slots[97].generation=(std::numeric_limits<uint32_t>::max)();
  require(retired.submit(Priority::Visible)==accepted && retired.selected==98,
          "retired/exhausted generations are unavailable");

  // Independently fill each shared byte ledger with background before any visible work.
  const uint64_t backgroundCaps[]={32*MiB,64*MiB,32*MiB};
  const uint64_t visibleCaps[]={64*MiB,128*MiB,64*MiB};
  const uint64_t totalCaps[]={Service::kInputLimit,Service::kStageLimit,Service::kScratchLimit};
  for (unsigned lane=0; lane<3; ++lane) {
    Service bytes;
    uint64_t input=1, stage=1, scratch=1;
    (lane==0 ? input : lane==1 ? stage : scratch)=backgroundCaps[lane];
    require(bytes.submit(Priority::Background,input,stage,scratch)==accepted, "background byte boundary");
    require(bytes.submit(Priority::Background)==deferred, "background bytes preserve visible headroom");
    require(bytes.submit(Priority::Visible)==accepted, "visible bytes admitted after background saturation");
    require(bytes.submit(Priority::SelfOrHud)==accepted, "self bytes admitted after background saturation");

    Service upper;
    auto& ledger=upper.ledger;
    uint64_t& used=lane==0 ? ledger.inputUsed : lane==1 ? ledger.activeStageUsed : ledger.scratchUsed;
    used=visibleCaps[lane];
    require(upper.submit(Priority::Visible)==deferred, "existing visible byte cap");
    require(upper.submit(Priority::SelfOrHud)==accepted, "existing self byte reserve");
    used=totalCaps[lane];
    require(upper.submit(Priority::SelfOrHud)==deferred, "original aggregate byte cap");
    used=(std::numeric_limits<uint64_t>::max)();
    require(upper.submit(Priority::Background)==deferred
            && upper.submit(Priority::Visible)==deferred
            && upper.submit(Priority::SelfOrHud)==deferred, "over-limit subtraction cannot wrap");
  }

  // COPY LANE (warm-login plan): a pixel flood of every priority -- every shared slot taken and
  // the whole stage / input ledger held (pixel jobs parked on the GPU encoder, self / HUD at
  // 256 MiB) -- leaves cache-chain copies all their slots and bytes.
  {
    Service flood;
    for (unsigned i=0; i<128; ++i)
      require(flood.submit(Priority::SelfOrHud,1,i==0 ? Service::kStageLimit-127 : 1,1,false)==accepted,
              "self / HUD pixel flood takes every shared slot and the whole stage ledger");
    require(flood.ledger.activeStageUsed==Service::kStageLimit, "shared stage ledger full");
    flood.ledger.inputUsed=Service::kInputLimit;
    for (unsigned i=0; i<16; ++i) {
      require(flood.submit(Priority::Background,1,1,0,true)==accepted, "background chains past the pixel flood");
      require(flood.selected==128+i, "background copy slots [128, 144)");
    }
    require(flood.submit(Priority::Background,1,1,0,true)==deferred && flood.why==Service::Refusal::CopySlot,
            "background chains leave the visible / self copy slots");
    for (unsigned i=0; i<12; ++i) {
      require(flood.submit(Priority::Visible,1,1,0,true)==accepted, "visible chains past the pixel flood");
      require(flood.selected==144+i, "visible copy slots [144, 156)");
    }
    require(flood.submit(Priority::Visible,1,1,0,true)==deferred, "visible chains leave the self copy slots");
    for (unsigned i=0; i<4; ++i)
      require(flood.submit(Priority::SelfOrHud,1,1,0,true)==accepted && flood.selected==156+i, "self chains");
    require(flood.submit(Priority::SelfOrHud,1,1,0,true)==deferred, "total copy slot bound");
    require(flood.ledger.activeStageUsed==Service::kStageLimit && flood.ledger.inputUsed==Service::kInputLimit,
            "copies charge only the copy ledgers");
  }
  {
    // Copy ledger ceilings (cumulative): background 48, visible 80, self / HUD 96 MiB.
    Service bytes;
    require(bytes.submit(Priority::Background,1,48*MiB,0,true)==accepted, "background copy ceiling");
    require(bytes.submit(Priority::Background,1,1,0,true)==deferred && bytes.why==Service::Refusal::CopyStage,
            "background copies stop at 48 MiB");
    require(bytes.submit(Priority::Visible,1,32*MiB,0,true)==accepted, "visible copies to 80 MiB");
    require(bytes.submit(Priority::Visible,1,1,0,true)==deferred, "visible copies stop at 80 MiB");
    require(bytes.submit(Priority::SelfOrHud,1,16*MiB,0,true)==accepted, "self / HUD copies to 96 MiB");
    require(bytes.submit(Priority::SelfOrHud,1,1,0,true)==deferred, "copy stage bound");
    require(bytes.submit(Priority::Visible,1,128*MiB,1,false)==accepted,
            "a full copy lane never closes the pixel lanes");
    Service input;
    require(input.submit(Priority::Background,48*MiB,1,0,true)==accepted
            && input.submit(Priority::Background,1,1,0,true)==deferred && input.why==Service::Refusal::CopyInput,
            "copy input ceiling");
    Service wrap;
    wrap.ledger.copyStageUsed=(std::numeric_limits<uint64_t>::max)();
    require(wrap.submit(Priority::SelfOrHud,1,1,0,true)==deferred, "over-limit copy subtraction cannot wrap");
  }
  std::cout << "shared lanes: background flood -> 24 visible + 8 self slots, byte reserves and bounds passed; "
               "copy lane: 32 own slots (16/12/4) and 48/80/96 MiB ceilings, untouched by pixel floods\n";
}
'''
    out.mkdir(parents=True, exist_ok=True)
    cpp = out / "texture_prep_priority_checks.cpp"
    cpp.write_text(generated)
    for path in (service, header, contract, cpp):
        print(f"{path.name}_sha256={hashlib.sha256(path.read_bytes()).hexdigest()}", flush=True)
    if not args.run:
        print(f"generated={cpp}")
        return 0
    exe = out / "texture_prep_priority_checks"
    cmd = ["c++", "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror", str(cpp), "-o", str(exe)]
    result = subprocess.run(cmd, cwd=out, check=False)
    if result.returncode:
        return result.returncode
    return subprocess.run([str(exe)], cwd=out, check=False).returncode


if __name__ == "__main__":
    raise SystemExit(main())
