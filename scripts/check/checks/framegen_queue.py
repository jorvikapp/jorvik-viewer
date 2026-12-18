"""Source guard for frame generation on a device with ONE graphics queue (#1544, design D8).

Where the graphics family has no queue to spare, frame generation's present thread uses the main queue
(VkDeviceContext::presentQueueShared()). Vulkan wants every call on a queue serialised by the application, so
every driver call on it goes through one lock, VkDeviceContext::QueueLock -- nothing on a device whose present
thread has a queue of its own. The policy's cases (which queue, which present mode, the reason shown) are
framegen_policy.py's tests; these are the generic scans for where the viewer applies them. Product sources: indra/newview
without tests/ and third_party/ (the bench tools under indra/ have a device of their own and no present thread).

  HOOK     vkQueueSubmit, vkQueueSubmit2 and vkQueueWaitIdle are macros (vk_common.h) for vkqQueueSubmit /
           vkqQueueSubmit2 / vkqQueueWaitIdle; only vk_device.cpp takes them off (#undef), nothing defines
           VK_NO_ASYNC_BARRIER_HOOK, and every product file that calls one reaches vk_common.h through its
           includes -- so every such call in the product is the wrapper's.
  LOCK     The driver's own calls -- vkQueueSubmit(, gVkCompat.QueueSubmit2( and vkQueueWaitIdle( in vk_device.cpp
           after the #undefs (the wrappers), and every vkQueuePresentKHR( anywhere -- are each inside the scope
           of a VkDeviceContext::QueueLock made for the very queue the call names. gVkCompat.QueueSubmit2 is
           called nowhere else.
"""
import os
import re

NAME = "framegen-queue"
STAGE = "source"
DESCRIPTION = "every vkQueueSubmit / vkQueuePresentKHR / vkQueueWaitIdle in the product is the wrapper's, under the queue lock"
GUARDS = ("Two threads inside the driver on one queue (the renderer's submit and the present thread's submit or "
          "present: undefined behaviour, a crash or a lost device on the GPUs with one graphics queue), (a "
          "queue call that skipped the lock wrappers).")

ROOT = "indra/newview"
VK = ROOT + "/vkgfx"
COMMON = VK + "/vk_common.h"
DEVICE = VK + "/vk_device.cpp"
HOOKED = ("vkQueueSubmit", "vkQueueSubmit2", "vkQueueWaitIdle")
SKIP_DIRS = ("tests", "third_party")


def _mask(text, blank_strings=True):
    """`text` without comments and (blank_strings) with every string's contents blanked: same length."""
    out = []
    i, n = 0, len(text)
    while i < n:
        c = text[i]
        if text.startswith("//", i):
            j = text.find("\n", i)
            j = n if j < 0 else j
            out.append(" " * (j - i))
            i = j
        elif text.startswith("/*", i):
            j = text.find("*/", i + 2)
            j = n if j < 0 else j + 2
            out.append(re.sub(r"[^\n]", " ", text[i:j]))
            i = j
        elif c == '"' or (c == "'" and i + 2 < n and (text[i + 2] == "'" or text[i + 1] == "\\")):
            j = i + 1
            while j < n and text[j] != c:
                j += 2 if text[j] == "\\" else 1
            j = min(j + 1, n)
            out.append(c + " " * (j - i - 2) + c if blank_strings and j - i >= 2 else text[i:j])
            i = j
        else:
            out.append(c)
            i += 1
    return "".join(out)


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def _sources(ctx):
    """The product's C++ files: {relative path: text}."""
    files = {}
    for base, dirs, names in os.walk(ctx.path(ROOT)):
        dirs[:] = [d for d in dirs if d not in SKIP_DIRS]
        for name in names:
            if name.endswith((".cpp", ".h", ".inl")):
                rel = os.path.relpath(os.path.join(base, name), ctx.path(".")).replace(os.sep, "/")
                files[rel] = _read(ctx, rel)
    return files


def _first_arg(code, open_paren):
    """The first argument of the call whose `(` is at open_paren, without white space."""
    depth, i = 0, open_paren + 1
    while i < len(code):
        ch = code[i]
        if ch in "([{":
            depth += 1
        elif ch in ")]}":
            if depth == 0:
                break
            depth -= 1
        elif ch == "," and depth == 0:
            break
        i += 1
    return re.sub(r"\s+", "", code[open_paren + 1:i])


LOCK_DECL = re.compile(r"\b(?:VkDeviceContext::)?QueueLock\s+\w+\s*\(")


def _locked(code, call, queue):
    """A QueueLock for `queue` is declared before `call` in a scope that still holds there."""
    for m in LOCK_DECL.finditer(code, 0, call):
        if _first_arg(code, m.end() - 1) != queue:
            continue
        depth = 0
        for ch in code[m.end():call]:
            depth += {"{": 1, "}": -1}.get(ch, 0)
            if depth < 0:
                break
        if depth >= 0:
            return True
    return False


def _line(code, pos):
    return code.count("\n", 0, pos) + 1


def _reaches_common(rel, files, by_name, seen=None):
    seen = set() if seen is None else seen
    if rel in seen:
        return False
    seen.add(rel)
    if rel == COMMON:
        return True
    for inc in re.findall(r'^\s*#\s*include\s*"([^"]+)"', _mask(files.get(rel, ""), blank_strings=False), re.M):
        for target in by_name.get(os.path.basename(inc), ()):
            if _reaches_common(target, files, by_name, seen):
                return True
    return False


def source_rules(ctx):
    bad = []
    files = _sources(ctx)
    code = {rel: _mask(text) for rel, text in files.items()}
    by_name = {}
    for rel in files:
        by_name.setdefault(os.path.basename(rel), []).append(rel)

    # HOOK
    common = code.get(COMMON, "")
    for fn in HOOKED:
        if not re.search(r"#\s*define\s+%s\s*\([^)]*\)\s*vkq%s\s*\(" % (fn, fn[2:]), common):
            bad.append("HOOK: %s must define %s(...) as vkq%s(...)" % (COMMON, fn, fn[2:]))
    hooked_call = re.compile(r"\b(?:%s)\s*\(" % "|".join(HOOKED))
    for rel in sorted(files):
        c = code[rel]
        if rel != DEVICE and re.search(r"#\s*undef\s+(?:%s)\b" % "|".join(HOOKED), c):
            bad.append("HOOK: %s takes a queue call's hook off (#undef): only %s may" % (rel, DEVICE))
        if re.search(r"#\s*define\s+VK_NO_ASYNC_BARRIER_HOOK\b", c):
            bad.append("HOOK: %s defines VK_NO_ASYNC_BARRIER_HOOK: its queue calls would miss the wrappers" % rel)
        if rel not in (COMMON, VK + "/vk_compat.h") and hooked_call.search(c) and not _reaches_common(rel, files, by_name):
            bad.append("HOOK: %s calls a queue function and does not include vk_common.h (directly or through "
                       "its headers): the call would be the driver's, outside the queue lock" % rel)

    # LOCK
    dev = code.get(DEVICE, "")
    undef = [m.end() for m in re.finditer(r"#\s*undef\s+(?:%s)\b" % "|".join(HOOKED), dev)]
    if len(undef) != len(HOOKED):
        bad.append("LOCK: %s must #undef vkQueueSubmit, vkQueueSubmit2 and vkQueueWaitIdle once each, before its "
                   "wrappers" % DEVICE)
    start = max(undef) if undef else len(dev)
    raw = re.compile(r"\b(vkQueueSubmit|vkQueueSubmit2|gVkCompat\.QueueSubmit2|vkQueueWaitIdle)\s*\(")
    seen = set()
    for m in raw.finditer(dev, start):
        seen.add(m.group(1))
        queue = _first_arg(dev, m.end() - 1)
        if not _locked(dev, m.start(), queue):
            bad.append("LOCK: %s:%d %s(%s, ...) is not inside a VkDeviceContext::QueueLock for that queue"
                       % (DEVICE, _line(dev, m.start()), m.group(1), queue))
    for need in ("vkQueueSubmit", "gVkCompat.QueueSubmit2", "vkQueueWaitIdle"):
        if need not in seen:
            bad.append("LOCK: %s has no %s( after the #undefs (the wrapper is gone?)" % (DEVICE, need))
    if raw.search(dev, 0, start) and re.search(r"\bgVkCompat\.QueueSubmit2\s*\(", dev[:start]):
        bad.append("LOCK: %s calls gVkCompat.QueueSubmit2 before the wrappers" % DEVICE)
    presents = 0
    for rel in sorted(files):
        c = code[rel]
        if rel != DEVICE and re.search(r"\.\s*QueueSubmit2\s*\(", c):
            bad.append("LOCK: %s calls the device's QueueSubmit2 entry itself: only vkqQueueSubmit2 may" % rel)
        for m in re.finditer(r"\bvkQueuePresentKHR\s*\(", c):
            presents += 1
            queue = _first_arg(c, m.end() - 1)
            if not _locked(c, m.start(), queue):
                bad.append("LOCK: %s:%d vkQueuePresentKHR(%s, ...) is not inside a VkDeviceContext::QueueLock for "
                           "that queue" % (rel, _line(c, m.start()), queue))
    if presents < 2:
        bad.append("LOCK: the product's vkQueuePresentKHR calls were not found (%d; the frame's and the present "
                   "thread's are expected)" % presents)
    return bad


def run(ctx, result):
    missing = [p for p in (COMMON, DEVICE) if not os.path.exists(ctx.path(p))]
    if missing:
        result.fail("missing: " + ", ".join(missing))
        result.summary = "files missing"
        return
    bad = source_rules(ctx)
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = "every queue call is the wrapper's and under the queue lock"
