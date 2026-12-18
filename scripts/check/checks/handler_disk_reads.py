"""Source guards: message handlers never read the disk on the main thread (2026-11-08).

The ~10 ms SoundTrigger / AttachedSound / AvatarAnimation / ObjectAnimation handlers
(netHandlerTiming) were the main thread blocked in the kernel (state D, folio_wait_bit_common /
read_extent_buffer_pages) for ~9.5 ms per cold read: a decoded sound file (.dsf) read when a
sound started, or a cached animation read when a motion was created. Sampling the main thread's
/proc state matched every slow handler line to one such wait. These guards fail when a read comes back on the main thread:
  SOUND-LOAD      LLAudioData::load() does not read the file itself; the OpenAL buffer is made from the
                  bytes (no file-name loadWAV, no LLFile call in loadWAVImage).
  SOUND-TOUCH     LLSoundCache::touch() does not write the mtime (last_write_time) on the main thread.
  ANIM-LOAD       LLKeyframeMotion::onInitialize() / onLoadComplete() open no LLFileSystem.
"""
import re

NAME = "handler-disk-reads"
STAGE = "source"
DESCRIPTION = "message handlers never read the disk on the main thread (sound / animation loads)"
GUARDS = ("~10 ms SoundTrigger / AttachedSound / AvatarAnimation handlers (2026-11-08): main-thread "
          "disk waits reading decoded sounds and cached animations.")

AUDIO = "indra/llaudio/llaudioengine.cpp"
OPENAL = "indra/llaudio/llaudioengine_openal.cpp"
SOUNDCACHE = "indra/llaudio/llsoundcache.cpp"
KEYFRAME = "indra/llcharacter/llkeyframemotion.cpp"


def body(text, signature):
    """The body of the function whose definition starts with `signature` (to the first
    closing brace in column 0), or ''."""
    i = text.find(signature)
    if i < 0:
        return ""
    j = text.find("\n}", i)
    return text[i:j + 2] if j >= 0 else ""


def run(ctx, result):
    read = lambda p: open(ctx.path(p), encoding="utf-8").read()
    audio, openal, cache, keyframe = (read(p) for p in (AUDIO, OPENAL, SOUNDCACHE, KEYFRAME))
    bad = []

    load = body(audio, "bool LLAudioData::load()")
    if not load:
        bad.append("SOUND-LOAD: LLAudioData::load() not found")
    else:
        if re.search(r"loadWAV\(\s*wav_path|->loadWAV\(", load):
            bad.append("SOUND-LOAD: LLAudioData::load() loads the file into the buffer itself (main-thread read)")
    if re.search(r"bool\s+LLAudioBufferOpenAL::loadWAV\(\s*const std::string&\s*filename", openal):
        bad.append("SOUND-LOAD: the OpenAL buffer still loads from a file name")
    img = body(openal, "bool LLAudioBufferOpenAL::loadWAVImage(")
    if not img:
        bad.append("SOUND-LOAD: LLAudioBufferOpenAL::loadWAVImage() not found")
    elif "LLFile::" in img:
        bad.append("SOUND-LOAD: loadWAVImage() touches the disk (LLFile)")

    touch = body(cache, "void LLSoundCache::touch(")
    if not touch:
        bad.append("SOUND-TOUCH: LLSoundCache::touch() not found")
    elif "last_write_time" in touch and not re.search(r'getInstance\("General"\)', touch):
        bad.append("SOUND-TOUCH: LLSoundCache::touch() writes the file's mtime on the main thread")

    init = body(keyframe, "LLMotion::LLMotionInitStatus LLKeyframeMotion::onInitialize(")
    done = body(keyframe, "void LLKeyframeMotion::onLoadComplete(")
    for name, fn in (("onInitialize", init), ("onLoadComplete", done)):
        if not fn:
            bad.append("ANIM-LOAD: LLKeyframeMotion::%s() not found" % name)
        elif "LLFileSystem" in fn:
            bad.append("ANIM-LOAD: LLKeyframeMotion::%s() reads the cached asset on the main thread" % name)
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = "sound and animation loads read on a worker"
