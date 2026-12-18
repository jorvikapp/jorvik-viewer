"""Script file upload input safety (#1531): the real sanitiser, compiled and run.

Cuts kMaxScriptSource, valid_script_utf8 and read_script_text_key out of llscriptfileupload.cpp and runs
them on files the fixture writes (scripts/check/script_file_upload_fixture.cpp.in): the UTF-8 BOM is
stripped, CRLF and lone CR become LF, an over-limit file is refused (never truncated), a CRLF file over the
limit on disk but within it converted is taken whole, invalid UTF-8 (NUL, overlong, surrogate, past
U+10FFFF, bad or truncated sequences) is refused, white space only is refused unless the caller allows it.
One negative guard stays: the uploader never deletes or rewrites an inventory item.
"""
import re
from pathlib import Path

from checks._admission_fixture import body, execute

NAME = "script-file-upload"
STAGE = "source"
DESCRIPTION = "script file upload: the real input sanitiser (UTF-8, BOM, CRLF, size limit) and no item rewrite"
GUARDS = ("a script file silently truncated, uploaded with invalid UTF-8, a BOM or CRs, or an uploader that "
          "deletes or overwrites inventory items (#1531).")

CPP = "indra/newview/llscriptfileupload.cpp"
FIXTURE = "scripts/check/script_file_upload_fixture.cpp.in"
FORBIDDEN = ("removeItem", "purgeObject", "removeObject", "moveToTrash", "deleteObject", "updateServer")


def run(ctx, result):
    root = Path(ctx.root)
    try:
        source = (root / CPP).read_text()
        constant = re.search(r"^\s*constexpr size_t kMaxScriptSource = \d+;", source, re.M)
        if not constant:
            result.fail(CPP + ": kMaxScriptSource (the upload size limit) not found")
            return
        unit = (root / FIXTURE).read_text()
        for token, value in (("CONSTANT", constant.group(0)),
                             ("VALIDATE", body(source, "bool valid_script_utf8(")),
                             ("READ", body(source, "bool read_script_text_key("))):
            unit = unit.replace("@" + token + "@", value)
    except (OSError, ValueError) as error:
        result.fail("%s: cannot cut the sanitiser out (%s)" % (CPP, error))
        return
    execute(ctx, result, unit, "script-upload")

    code = re.sub(r"//[^\n]*|/\*.*?\*/", "", source, flags=re.S)
    for name in FORBIDDEN:
        if re.search(r"\b%s\s*\(" % name, code):
            result.fail(CPP + ": the uploader must never delete or rewrite inventory items (%s)" % name)
    if result.passed:
        result.summary = ("real sanitiser: BOM, CRLF/CR, exact limit vs refused (no truncation), CRLF shrink, "
                          "strict UTF-8, blank files; no item delete/rewrite")
