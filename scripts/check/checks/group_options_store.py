"""Source guard: one store for the per-group "Receive group chat" / snooze options.

LLGroupOptionsMgr (indra/newview/llgroupoptions.cpp, group_options.xml in the per-account
directory) is the only store. The data-safety rule kept here: the store reads its file on first use once
the account directory is known (never in the constructor, where the directory can still be unset: that
read nothing and the next change wrote the empty map over the user's choices), and never saves before it
has read.
"""
import re

NAME = "group-options-store"
STAGE = "source"
DESCRIPTION = "per-group Receive group chat store: loaded after login (never in the constructor), never saved unread"
GUARDS = ("Group chat the user turned off arriving again: the option lost on restart (read before the account directory was "
          "known, then saved over).")

STORE = "indra/newview/llgroupoptions.cpp"


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def _code(text):
    """`text` without // comments (a rule must find code, not a comment that names it)."""
    return "\n".join(line.split("//", 1)[0] for line in text.splitlines())


def _body(code, signature):
    """The brace-matched body that follows `signature` ('' when absent)."""
    i = code.find(signature)
    if i < 0:
        return ""
    j = code.find("{", i)
    if j < 0:
        return ""
    depth = 0
    for k in range(j, len(code)):
        if code[k] == "{":
            depth += 1
        elif code[k] == "}":
            depth -= 1
            if depth == 0:
                return code[j:k + 1]
    return ""


def run(ctx, result):
    bad = []
    store = _code(_read(ctx, STORE))
    if not store:
        result.fail("%s is missing" % STORE)
        return
    ctor = _body(store, "LLGroupOptionsMgr::LLGroupOptionsMgr()")
    if re.search(r"\bload\s*\(", ctor):
        bad.append("STORE: the constructor reads the file (the account directory may not be set yet); read in ensureLoaded()")
    if "getExpandedFilename(LL_PATH_PER_SL_ACCOUNT" not in _body(store, "bool LLGroupOptionsMgr::ensureLoaded()"):
        bad.append("STORE: ensureLoaded() does not resolve the per-account file before reading")
    if "ensureLoaded()" not in _body(store, "LLGroupOptions* LLGroupOptionsMgr::getOptions("):
        bad.append("STORE: getOptions() hands out options before the file is read")
    save = _body(store, "bool LLGroupOptionsMgr::save()")
    if "ensureLoaded()" not in save or save.find("ensureLoaded()") > save.find("llofstream"):
        bad.append("STORE: save() can write before the file has been read (would replace the user's choices)")

    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = "the store reads after login and never saves unread"
