// Host test: the Upload window's rules (ssupload, ssnewuiuploadrules.h): kinds from files, rows set together,
// the footer and its label, files that cannot upload, what the sent rows add up to, and the list kept on close
// (decision 27, boards 30 to 30e).
#include "ssnewuiuploadrules.h"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace
{
unsigned failures = 0;
void expect(bool ok, const char* what)
{
    if (!ok)
    {
        std::fprintf(stderr, "FAILED: %s\n", what);
        ++failures;
    }
}
void eq(const std::string& got, const std::string& want, const char* what)
{
    if (got != want)
    {
        std::fprintf(stderr, "FAILED: %s: got \"%s\", want \"%s\"\n", what, got.c_str(), want.c_str());
        ++failures;
    }
}
ssupload::Row row(ssupload::Kind k, int fee, int items = 1)
{
    ssupload::Row r;
    r.kind = k;
    r.fee = fee;
    r.parts = items;
    return r;
}
}

int main()
{
    using namespace ssupload;

    // kinds from the extension
    expect(kindFromExtension("png") == Kind::Picture && kindFromExtension("webp") == Kind::Picture, "pictures");
    expect(kindFromExtension("flac") == Kind::Sound && kindFromExtension("wav") == Kind::Sound, "sounds");
    expect(kindFromExtension("bvh") == Kind::Animation && kindFromExtension("anim") == Kind::Animation, "animations");
    expect(kindFromExtension("dae") == Kind::Model && kindFromExtension("fbx") == Kind::Model, "models");
    expect(kindFromExtension("lsl") == Kind::Script, "lsl");
    expect(kindFromExtension("txt") == Kind::Notecard, "txt until read");
    expect(kindFromExtension("glb") == Kind::ModelAndMaterials && kindFromExtension("gltf") == Kind::ModelAndMaterials, "gltf until read");
    expect(kindFromExtension("psd") == Kind::Unsupported, "psd");

    // text: a default state at the top level makes a script
    expect(kindOfText("txt", { U"default", U"{", U"}" }, "read") == Kind::Script, "default state");
    expect(kindOfText("txt", { U"integer n;", U"default { state_entry() { } }" }, "read") == Kind::Script, "default after a global");
    expect(kindOfText("txt", { U"// default {" }, "read") == Kind::Notecard, "in a comment");
    expect(kindOfText("txt", { U"string s = \"default {\";" }, "read") == Kind::Notecard, "in a string");
    expect(kindOfText("txt", { U"state x {", U"default {" }, "read") == Kind::Notecard, "not at the top level");
    expect(kindOfText("txt", { U"Shopping: eggs, default flour" }, "read") == Kind::Notecard, "a word in prose");
    expect(kindOfText("lsl", { U"hello" }, "read") == Kind::Script, "lsl is always a script");
    expect(kindOfText("txt", { U"default", U"{", U"}" }, "notecards") == Kind::Notecard, "text files as notecards");
    expect(kindOfText("txt", { U"hello" }, "scripts") == Kind::Script, "text files as scripts");

    // glTF
    expect(kindOfGltf({ 0, 2, false }) == Kind::Material, "materials only");
    expect(kindOfGltf({ 0, 2, true }) == Kind::Material, "materials only, beyond base");
    expect(kindOfGltf({ 2, 1, false }) == Kind::Model, "base colours only");
    expect(kindOfGltf({ 2, 1, true }) == Kind::ModelAndMaterials, "a material beyond a base colour");
    expect(kindOfGltf({ 2, 0, false }) == Kind::Model, "meshes, no materials");
    expect(choices(Kind::ModelAndMaterials) == std::vector<Kind>{ Kind::ModelAndMaterials, Kind::Model, Kind::Material }, "glTF choices");
    expect(choices(Kind::Script) == std::vector<Kind>{ Kind::Script, Kind::Notecard }, "text choices (script)");
    expect(choices(Kind::Notecard) == std::vector<Kind>{ Kind::Script, Kind::Notecard }, "text choices (notecard)");
    expect(choices(Kind::Picture) == std::vector<Kind>{ Kind::Picture }, "a picture is a picture");
    // UploadGltfAs (#703, board 32): what a .glb with materials starts as; its menu still offers all three
    expect(startKind(Kind::ModelAndMaterials, "both") == Kind::ModelAndMaterials, "glb starts as read");
    expect(startKind(Kind::ModelAndMaterials, "model") == Kind::Model, "glb starts as a model");
    expect(startKind(Kind::ModelAndMaterials, "materials") == Kind::Material, "glb starts as materials");
    expect(startKind(Kind::ModelAndMaterials, "bogus") == Kind::ModelAndMaterials, "unknown reads as both");
    expect(startKind(Kind::Model, "materials") == Kind::Model, "a model with base colours only stays a model");
    expect(startKind(Kind::Script, "model") == Kind::Script, "other kinds unchanged");

    // several rows set at once: only rows that offer the kind change
    {
        std::vector<Row> rows = { row(Kind::Picture, 10), row(Kind::Script, 0) };
        rows[0].detected = Kind::Picture;
        rows[1].detected = Kind::Script;
        setKind(rows, { 0, 1 }, Kind::Notecard);
        expect(rows[0].kind == Kind::Picture && rows[1].kind == Kind::Notecard, "setKind");
    }

    // pictures and sounds
    expect(losslessAllowed(128, 128) && !losslessAllowed(129, 128) && !losslessAllowed(128, 129), "lossless at 128 or less");
    expect(soundParts(30.0, 29.9) == 1 && soundParts(12.0, 29.9) == 1, "a sound up to 30 s is one part");
    expect(soundParts(31.0, 29.9) == 2 && soundParts(59.8, 29.9) == 2 && soundParts(60.0, 29.9) == 3, "parts");
    expect(soundParts(600.0, 29.9) == 21, "ten minutes");
    eq(lengthText(42.0), "0:42", "length");
    eq(lengthText(134.4), "2:14", "length over a minute");
    eq(sizeText(1024, 512), "1024 \xC3\x97 512", "size");

    // the footer: items (a long sound is several), the total, what waits; errors and models not worked out are not in it
    {
        std::vector<Row> rows = { row(Kind::Picture, 10), row(Kind::Picture, 10), row(Kind::Sound, 10, 2),
                                  row(Kind::Script, 0), row(Kind::Error, 0), row(Kind::Model, 0) };
        rows[1].ticked = true;
        Footer f = footer(rows);
        expect(f.items == 5 && f.total == 30 && f.waiting == 0, "footer");
        rows[0].ticked = false;
        f = footer(rows);
        expect(f.items == 4 && f.total == 20, "an unticked row is not counted");
        eq(uploadLabel(footer(rows), 100), "Upload 4 for L$20", "label");
        eq(uploadLabel(footer({ row(Kind::Script, 0), row(Kind::Notecard, 0), row(Kind::Script, 0) }), 0), "Upload 3, free", "free");
        eq(uploadLabel(Footer{ 5, 44, 0 }, 30), "L$44, you have L$30", "short of L$");
    }
    // #703 stage 3: a .glb as model and materials counts the model, its materials' items and its materials' fees
    {
        std::vector<Row> rows = { row(Kind::ModelAndMaterials, 14), row(Kind::Script, 0) };
        rows[0].modelReady     = true;
        rows[0].materialFee    = 20;
        rows[0].materialItems  = 2;
        Footer f = footer(rows);
        expect(f.items == 4 && f.total == 34, "model + 2 materials + script: 4 items, L$34");
    }
    // models (board 31d): a model row counts once its fee is worked out, and not while its problem stops it
    {
        std::vector<Row> models = { row(Kind::Model, 14), row(Kind::Model, 18), row(Kind::ModelAndMaterials, 12),
                                    row(Kind::Model, 9) };
        for (Row& m : models)
            m.modelReady = true;
        models[3].modelBlocked = true;
        Footer f = footer(models);
        expect(f.items == 3 && f.total == 44, "three ready models, one stopped by its problem");
        models[0].modelReady = false;
        f = footer(models);
        expect(f.items == 2 && f.total == 30, "a model whose fee is being worked out is not counted");
        expect(!sends(row(Kind::Model, 0)), "a model not worked out yet sends nothing");
        // final review 2: a model open in the model window is that window's to upload, never the list's too
        Row open = row(Kind::Model, 14);
        open.modelReady = true;
        open.modelOpen  = true;
        expect(!sends(open), "a model open in the model window is not in the list's Upload");
        Progress fresh;
        expect(modelTurn(open, true, false, false, true, fresh) == ModelTurn::None, "nor quoted by the list meanwhile");
        Row ready = row(Kind::Model, 14);
        expect(modelTurn(ready, true, false, false, false, fresh) == ModelTurn::Ask, "read, not worked out: asked");
        expect(modelTurn(ready, true, false, false, true, fresh) == ModelTurn::None, "worked out: nothing to do");
        expect(modelTurn(ready, true, true, true, true, fresh) == ModelTurn::Send, "sent by an Upload: it goes");
        Progress ended;
        ended.hear(Heard::Done, false, 14);
        expect(modelTurn(ready, true, true, true, true, ended) == ModelTurn::None, "already uploaded: never again");
        Progress going;
        going.hear(Heard::Sent);
        expect(modelTurn(ready, true, true, true, true, going) == ModelTurn::None, "already sent: never again");
        expect(modelTurn(ready, true, true, false, false, fresh) == ModelTurn::None, "sent, not queued: nothing");
        expect(modelTurn(ready, false, false, false, false, fresh) == ModelTurn::None, "not read yet: nothing");
        // re-review 5: uploaded again from the model window after a failure, the row counts its one item once
        Progress again;
        again.items = 1;
        again.hearAttempt(Heard::Sent, false, 14);
        again.hearAttempt(Heard::Failed, false, 0);
        again.hearAttempt(Heard::Sent, false, 16);
        again.hearAttempt(Heard::Done, false, 16);
        expect(again.finished() == 1 && again.done == 1 && again.failed == 0 && again.spent == 16,
               "a second attempt starts the row's progress again: one item, the fee charged");
    }
    {
        std::vector<Row> many(300, row(Kind::Picture, 10));
        const Footer f = footer(many);
        expect(f.items == 256 && f.total == 2560 && f.waiting == 44, "256 at a time");
        eq(uploadLabel(f, 5000), "Upload 256 for L$2,560 (44 wait)", "label with some waiting");
    }

    // a .bvh's length as the classic BVH loader counts it: the frames less two (the reference frame, and the last
    // frame's start is the end; at least one) times the frame time (the MOTION section), in F32
    {
        const std::string bvh = "HIERARCHY\nROOT hip\n{\n}\nMOTION\nFrames: 32\nFrame Time: 0.1\n0 0 0\n";
        expect(std::abs(bvhSeconds(bvh) - 3.0) < 1e-5, "bvh length");
        expect(std::abs(bvhSeconds("MOTION\r\nFrames:\t10\r\nFrame Time:\t0.033333\r\n") - 0.266664) < 1e-5, "bvh length, CRLF and tabs");
        expect(std::abs(bvhSeconds("MOTION\nFrames: 1\nFrame Time: 0.5\n") - 0.5) < 1e-9, "one frame holds for its frame time");
        expect(std::abs(bvhSeconds("MOTION\nFrames: 3\nFrame Time: 0.5\n") - 0.5) < 1e-9, "a pose after the reference frame holds for its frame time");
        expect(bvhSeconds("HIERARCHY\nROOT hip\n") == 0.0, "no motion: no length");
        expect(bvhSeconds("MOTION\nFrames: -3\nFrame Time: 0.1\n") == 0.0, "a bad count: no length");
        eq(animationText(3.2), "3.2 s", "an animation's length");
        eq(animationText(75.0), "1:15", "a long animation's length");
    }

    // Review Focus 1: an animation or script that cannot upload is an error row, never counted (read on the worker)
    {
        const std::string head = "HIERARCHY\nROOT hip\n{\n}\nMOTION\n";
        expect(animationProblem("anim", 0, "", 60.0) == Problem::Empty, "an empty .anim");
        expect(animationProblem("bvh", 0, "", 60.0) == Problem::Empty, "an empty .bvh");
        expect(animationProblem("anim", 1200, "", 60.0) == Problem::None, "an .anim with bytes reads");
        expect(animationProblem("bvh", 40, "hello\nMOTION\nFrames: 3\nFrame Time: 0.1\n", 60.0) == Problem::NotAnimation,
               "a .bvh without its HIERARCHY");
        expect(animationProblem("bvh", 40, "\r\n  HIERARCHY\r\nMOTION\r\nFrames: 3\r\nFrame Time: 0.1\r\n", 60.0) == Problem::None,
               "HIERARCHY on the first line that has text");
        expect(animationProblem("bvh", 40, head + "Frames: 0\nFrame Time: 0.1\n", 60.0) == Problem::NotAnimation, "a .bvh with no frames");
        expect(animationProblem("bvh", 40, head + "Frames: 602\nFrame Time: 0.1\n", 60.0) == Problem::None, "60 s is the most");
        expect(animationProblem("bvh", 40, head + "Frames: 603\nFrame Time: 0.1\n", 60.0) == Problem::TooLong, "longer than 60 s");
        expect(animationProblem("bvh", -1, "", 60.0) == Problem::TooLarge, "a .bvh too large to read");
        expect(scriptProblem("lsl", { U"" }) == Problem::EmptyScript, "an empty .lsl");
        expect(scriptProblem("lsl", { U"  \t", U"", U"   " }) == Problem::EmptyScript, "a .lsl of white space only");
        expect(scriptProblem("lsl", { U"default { }" }) == Problem::None, "a .lsl with code");
        expect(scriptProblem("txt", { U"" }) == Problem::None, "an empty .txt reads as an empty notecard");
    }

    // m1: a row still being read shows the kind its extension says; an error row the kind it would have been
    expect(shownKind(false, Kind::Unsupported, "png") == Kind::Picture, "unread: the extension's kind");
    expect(shownKind(false, Kind::Unsupported, "txt") == Kind::Notecard, "unread text: a notecard until read");
    expect(shownKind(true, Kind::Error, "wav") == Kind::Sound, "an error row: its extension's kind");
    expect(shownKind(true, Kind::Script, "txt") == Kind::Script, "read: its own kind");

    // I1, I6: closing keeps a list once a row was sent; a file added again is read again unless it was sent
    {
        // owner, 2026-12-07: a row that uploaded cleanly shows where it went for a while, then fades from the list
        Progress ok;
        ok.items = 2; ok.sent = 2; ok.done = 2;
        Progress partFailed = ok;
        partFailed.done = 1; partFailed.failed = 1;
        Progress stopped;
        stopped.items = 1; stopped.stopped = 1;
        Progress running;
        running.items = 2; running.sent = 2; running.done = 1;
        Progress retried = ok;
        retried.retrying = 1;
        expect(uploadedCleanly(true, ok), "a row whose items all uploaded: cleanly (it fades from the list)");
        expect(!uploadedCleanly(false, ok), "a row never sent: not uploaded cleanly");
        expect(!uploadedCleanly(true, partFailed), "a row with a failure: not cleanly (it stays, its Retry)");
        expect(!uploadedCleanly(true, stopped), "a stopped row: not cleanly");
        expect(!uploadedCleanly(true, running), "a row still uploading: not yet");
        expect(!uploadedCleanly(true, retried), "a row being retried: not yet");
        // owner, 2026-12-07: closing drops only the rows that uploaded; files not uploaded yet stay for next time
        expect(keptAfterClose(false, ok, false), "a row never sent: kept on close");
        expect(!keptAfterClose(true, ok, false), "a row that uploaded: dropped on close");
        expect(keptAfterClose(true, partFailed, false) && keptAfterClose(true, stopped, false), "a failed or stopped row: kept (its Retry)");
        expect(keptAfterClose(true, retried, false), "a row being retried: kept");
        expect(keptAfterClose(false, ok, true) && keptAfterClose(true, ok, true), "closed while it uploads: every row kept as it is");
        expect(donePhase(0.0) == DonePhase::Showing && donePhase(9.9) == DonePhase::Showing, "uploaded: where it went shows ten seconds");
        expect(donePhase(10.0) == DonePhase::Fading && donePhase(10.5) == DonePhase::Fading, "then it fades");
        expect(donePhase(10.6) == DonePhase::Gone, "then it leaves the list");
        // the pointer on the list (or just off it): a row due to fade waits at the edge; one already fading goes on
        expect(heldDoneAt(100.0, 115.0, 109.0, true) > 105.0 && donePhase(115.0 - heldDoneAt(100.0, 115.0, 109.0, true)) == DonePhase::Showing,
               "held: a row due to fade keeps showing while the pointer is on the list");
        expect(heldDoneAt(100.0, 115.0, 109.0, false) == 100.0, "not held: it fades when due");
        expect(heldDoneAt(100.0, 103.0, 102.0, true) == 100.0, "held: a row with time left keeps its own count");
        expect(heldDoneAt(100.0, 110.4, 110.2, true) == 100.0, "held: a row already fading finishes leaving");
        expect(listHeld(true, 0.0, 50.0) && listHeld(false, 49.5, 50.0) && !listHeld(false, 48.0, 50.0),
               "the list holds while the pointer is on it and a second after it leaves");
        // the rows that did not upload go under their own heading, below the files added after them
        expect(notUploaded(true, partFailed) && notUploaded(true, stopped), "a sent row that ended short: not uploaded");
        expect(!notUploaded(true, ok) && !notUploaded(false, ok) && !notUploaded(true, running) && !notUploaded(true, retried),
               "uploaded, never sent, still uploading or retried: not in the group");
        const size_t none = static_cast<size_t>(-1);
        expect(notUploadedHead({ false, false, true, true }) == 2, "the heading over the first of the rows that did not upload");
        expect(notUploadedHead({ true, true }) == none, "only rows that did not upload: no heading");
        expect(notUploadedHead({ false, false }) == none, "none that failed: no heading");
        expect(notUploadedHead({ false, true, false }) == none, "not grouped yet (right after an upload): no heading");
        std::vector<int> order = { 0, 1, 2, 3 };
        groupNotUploaded(order, { true, false, true, false });
        expect((order == std::vector<int>{ 1, 3, 0, 2 }), "grouped: the others first in their order, then the ones that did not upload");
        const std::vector<std::string> listed = { "C:/In/rug.png", "C:/In/door.wav", "C:/In/lamp.lsl" };
        const std::vector<bool>        sent   = { false, true, false };
        size_t at = 99;
        expect(addedAgain(listed, sent, "c:\\in\\RUG.png", at) == Again::Reread && at == 0, "a listed unsent file: read again in place");
        expect(addedAgain(listed, sent, "C:/In/door.wav", at) == Again::Keep && at == 1, "a sent file: left as it is");
        expect(addedAgain(listed, sent, "C:/In/new.png", at) == Again::Add, "a new file: added");
        // the same file twice in one add: the second is the row the first just made, never read again
        expect(addedAgain(listed, sent, "C:/In/LAMP.lsl", at, 2) == Again::Keep && at == 2, "a file twice in one add: one read");
        expect(addedAgain(listed, sent, "C:/In/rug.png", at, 2) == Again::Reread && at == 0, "a row from before this add: read again");
        // the files of one add, each once (by any spelling): a listed unsent row given twice is read again once
        expect((onceEach({ "C:/In/rug.png", "c:\\in\\RUG.png", "C:/In/new.png", "C:/In/new.png" }) ==
                std::vector<std::string>{ "C:/In/rug.png", "C:/In/new.png" }),
               "one add: each file once, in the order given");
    }

    // Open classic uploader: the focused row's own classic path, with that one file
    {
        expect(classicPath(Kind::Picture, "png") == Classic::Image, "a picture: the image uploader");
        expect(classicPath(Kind::Sound, "wav") == Classic::Sound, "a sound: the sound uploader");
        expect(classicPath(Kind::Animation, "bvh") == Classic::Animation, "an animation: the animation uploader");
        expect(classicPath(Kind::Model, "dae") == Classic::Model, "a model: the model uploader");
        expect(classicPath(Kind::ModelAndMaterials, "glb") == Classic::Model, "a glTF with a model: the model uploader");
        expect(classicPath(Kind::Material, "gltf") == Classic::Bulk, "a material: the bulk list with that file");
        // I8: the classic bulk list cannot upload text (its classify marks .txt and .lsl unsupported): greyed
        expect(classicPath(Kind::Script, "lsl") == Classic::None, "a script: no classic uploader (greyed)");
        expect(classicPath(Kind::Script, "txt") == Classic::None, "a .txt script: no classic uploader (greyed)");
        expect(classicPath(Kind::Notecard, "txt") == Classic::None, "a notecard: no classic uploader (greyed)");
        expect(classicPath(Kind::Error, "lsl") == Classic::None && classicPath(Kind::Error, "txt") == Classic::None,
               "a text file that could not be read: none");
        expect(classicPath(Kind::Error, "png") == Classic::Image, "a picture that could not be read: still its uploader");
        expect(classicPath(Kind::Error, "psd") == Classic::None, "an unknown file that could not be read: none");
        expect(classicPath(Kind::Unsupported, "psd") == Classic::None, "a file that cannot upload: none");
    }

    // The ways in (decision 27): one model file goes straight to the model uploader; several, or any other file, to the
    // window. A glTF is read first (it can be materials only), so it goes to the window.
    {
        using V = std::vector<std::string>;
        expect(singleModel(V{ "C:\\Builds\\lamp.dae" }), "one .dae: the model uploader");
        expect(singleModel(V{ "/home/me/Chair.FBX" }), "one .fbx, any case: the model uploader");
        expect(!singleModel(V{ "a.dae", "b.dae" }), "several models: the window");
        expect(!singleModel(V{ "a.dae", "rug.png" }), "a model and a picture: the window");
        expect(!singleModel(V{ "lamp.glb" }) && !singleModel(V{ "lamp.gltf" }), "a glTF: the window reads it");
        expect(!singleModel(V{ "rug.png" }) && !singleModel(V{}), "a picture, or nothing: not a model");
        expect(!singleModel(V{ "C:\\my.dae\\notes" }), "a dot in a folder's name is not the extension");
    }

    // the end line (board 30e): what was uploaded and its cost, what failed and whether it was charged
    eq(endText(5, 44, 1), "5 uploaded for L$44, 1 failed: not charged", "uploaded and one failed");
    eq(endText(12, 1040, 0), "12 uploaded for L$1,040", "all uploaded");
    eq(endText(1, 10, 0), "1 uploaded for L$10", "one uploaded");
    eq(endText(3, 0, 0), "3 uploaded, free", "free ones");
    eq(endText(0, 0, 2), "Nothing uploaded, 2 failed: not charged", "all failed");
    eq(endText(0, 0, 0), "Nothing uploaded", "nothing");
    eq(endText(4, 40, 1, 1), "4 uploaded for L$40, 1 failed: it may have been charged", "a failure after it was sent");
    eq(endText(4, 40, 3, 1), "4 uploaded for L$40, 3 failed: 2 not charged, 1 may have been charged", "some of each");

    // a row's items once sent (board 30e): each heard once, a retried one again
    {
        Progress p;
        p.items = 1;
        expect(!p.ended(), "a sent row has not ended before it hears");
        p.hear(Heard::Sent);
        expect(p.sent == 1 && !p.ended(), "sent: in flight");
        p.hear(Heard::Done);
        expect(p.done == 1 && p.ended(), "done: ended");
    }
    {
        Progress p;
        p.items = 3; // a material file: three materials
        p.hear(Heard::Sent);
        p.hear(Heard::Done);
        p.hear(Heard::Failed); // (a material failed before it was sent)
        p.hear(Heard::Sent);
        p.hear(Heard::Failed, true);
        expect(p.ended() && p.done == 1 && p.failed == 2 && p.unknown == 1, "a row with a failure of each kind");
    }
    {
        Progress p;
        p.items = 2;
        p.hear(Heard::Failed);
        p.hear(Heard::Failed);
        expect(p.retry() == 2 && p.failed == 0 && p.retrying == 2 && !p.ended(), "Retry: the failed items are on their way again");
        p.hear(Heard::Sent);
        p.hear(Heard::Done);
        expect(p.done == 1 && p.retrying == 1 && !p.ended(), "a retried item done");
        p.hear(Heard::Failed); // the other failed again, before it was sent
        expect(p.ended() && p.done == 1 && p.failed == 1 && p.retrying == 0, "a retried item failed again");
    }
    {
        Progress p;
        p.items = 2;
        p.hear(Heard::Failed);
        p.hear(Heard::Failed);
        // each retry says at the press whether it was admitted: one was, the other refused (it stays usable)
        expect(p.retry(1) == 1 && p.retrying == 1 && p.failed == 1, "one retry admitted");
        expect(p.retry(1) == 1, "the other pressed");
        p.refused(1);
        expect(!p.ended() && p.failed == 1 && p.retrying == 1, "a refused retry is failed again at once; the admitted one goes");
        p.hear(Heard::Sent);
        expect(!p.ended() && p.retrySent == 1, "the admitted one is sent, however long that took");
        p.hear(Heard::Done);
        expect(p.ended() && p.done == 1 && p.failed == 1 && p.retrying == 0, "the one sent ends");
    }
    {
        Progress p;
        p.items = 1;
        p.hear(Heard::Failed);
        p.retry(1);
        p.hear(Heard::Failed); // (its retry failed again at once, inside the press)
        expect(p.ended() && p.failed == 1 && p.retrying == 0, "a retry that fails at once is failed again, not twice");
        p.retry(1);
        p.refused(1);
        expect(p.ended() && p.failed == 1 && p.retrying == 0, "a refused retry: failed, as before the press");
    }
    {
        Progress p; // (more heard as sent than retried: refused takes none back, never a negative count)
        p.items = 1;
        p.retrySent = 1;
        p.refused(1);
        expect(p.failed == 0 && p.retrying == 0, "refused with no retry waiting: nothing changes");
    }
    {
        Progress p;
        p.items = 3; // Stop: the rest are cancelled
        p.hear(Heard::Sent);
        p.hear(Heard::Done);
        p.hear(Heard::Cancelled);
        p.hear(Heard::Cancelled);
        expect(p.ended() && p.done == 1 && p.stopped == 2, "stopped after one");
    }

    // I2, I3: what the sent rows add up to is what each item cost as the engine told it, never a share of the row's fee
    // (a file's materials cost what their textures cost, each its own)
    {
        SentRow mats; // three materials quoted L$10, L$30 and L$0 (L$40)
        mats.fee = 40;
        mats.up.items = 3;
        mats.up.hear(Heard::Sent);
        mats.up.hear(Heard::Done, false, 30);
        mats.up.hear(Heard::Sent);
        mats.up.hear(Heard::Done, false, 0);
        mats.up.hear(Heard::Failed); // the L$10 one, before it was sent: not charged, its retry kept
        mats.retryCosts = { 10 };
        SentRow pic; // a picture, L$10, done
        pic.fee = 10;
        pic.up.hear(Heard::Sent);
        pic.up.hear(Heard::Done, false, 10);
        SentRow part; // a material whose textures were charged before its item could not be made
        part.fee = 25;
        part.up.hear(Heard::Sent);
        part.up.hear(Heard::Failed, true, 25);
        const Sums s = sums({ mats, pic, part });
        expect(s.done == 3 && s.items == 5, "items done of the items sent");
        expect(s.spent == 65, "spent: L$30 + L$0 + L$10, and L$25 charged before a failure (not a share of the fee)");
        expect(s.quoted == 75, "quoted: every sent row's fee");
        expect(s.failed == 2 && s.unknown == 1, "two failed, one of them charged");
        expect(s.again == 1 && s.againCost == 10, "Retry: the uncharged one, at its own fee");
        eq(endText(s.done, s.spent, s.failed, s.unknown), "3 uploaded for L$65, 2 failed: 1 not charged, 1 may have been charged",
           "the end line from the sums");
    }
    {
        SentRow busyRow; // still uploading: nothing to retry yet
        busyRow.fee = 20;
        busyRow.up.items = 2;
        busyRow.up.hear(Heard::Failed);
        busyRow.retryCosts = { 10 };
        const Sums s = sums({ busyRow });
        expect(s.again == 0 && s.againCost == 0, "a row that has not ended offers no Retry");
        expect(retryCount(busyRow.up, 1) == 0, "retryCount: not before it ended");
        busyRow.up.hear(Heard::Done, false, 10);
        expect(retryCount(busyRow.up, 1) == 1 && retryCount(busyRow.up, 0) == 0, "retryCount: the failed ones with a retry");
    }

    // a name clipped to the inventory limit (DB_INV_ITEM_NAME_STR_LEN, bytes), never inside a UTF-8 character
    {
        const std::string longName(70, 'a');
        eq(clipName(longName, 63), std::string(63, 'a'), "clipped to 63 bytes");
        eq(clipName("short", 63), "short", "a short name stays");
        eq(clipName(std::string(61, 'a') + "\xC3\xA9" + "b", 62), std::string(61, 'a'), "never half a character");
        eq(clipName(std::string(60, 'a') + "\xE2\x82\xAC", 63), std::string(60, 'a') + "\xE2\x82\xAC", "a whole character at the end stays");
        eq(clipName(std::string(60, 'a') + "   bcd", 63), std::string(60, 'a'), "white space at the cut trimmed");
    }

    // Into's Recent list: newest first, each folder once, at most five, kept as one setting string
    {
        std::vector<std::string> r;
        r = recentAdd(r, "a");
        r = recentAdd(r, "b");
        r = recentAdd(r, "a");
        eq(recentJoin(r), "a b", "a folder used again moves to the front, once");
        for (const char* id : { "c", "d", "e", "f" })
            r = recentAdd(r, id);
        eq(recentJoin(r), "f e d c a", "at most five, the oldest dropped");
        eq(recentJoin(recentSplit("f  e d\tc a ")), "f e d c a", "split on white space, no empty entries");
        const std::vector<std::string> kept = recentKeep(r, [](const std::string& id) { return id != "d"; });
        eq(recentJoin(kept), "f e c a", "a folder that is gone or in the Trash is left out, order kept");
        eq(recentJoin(recentAdd({}, "")), "", "no empty id");
    }

    // Choose a folder: the list narrows as the field is typed
    {
        const std::vector<std::string> paths = { "Objects / Garden set", "Clothing", "Objects", "Textures / garden", "Zed", "Gardening" };
        size_t total = 0;
        auto pick = [&](const std::string& q, const std::vector<size_t>& recent, size_t most) {
            const std::vector<size_t> r = narrowFolders(paths, recent, q, most, total);
            std::string out;
            for (size_t i : r)
                out += (out.empty() ? "" : "|") + paths[i];
            return out;
        };
        eq(pick("", { 4, 2 }, 10), "Zed|Objects|Clothing|Gardening|Objects / Garden set|Textures / garden", "empty: the recent first, then the rest by name");
        eq(pick("GARDEN", {}, 10), "Gardening|Objects / Garden set|Textures / garden", "any part, any case; the folder's own name first");
        eq(pick("garden obj", {}, 10), "Objects / Garden set", "every word must match, in any order");
        eq(pick("nothing", {}, 10), "", "no match");
        eq(pick("", {}, 2), "Clothing|Gardening", "capped");
        expect(total == 6, "the count before the cap");
        eq(pick("g", { 5 }, 10).substr(0, 9), "Gardening", "a recent match leads the others");
        eq(pick("set", {}, 10), "Objects / Garden set", "a match in a parent folder only still lists");
        eq(pick("objects", {}, 10), "Objects|Objects / Garden set", "the folder's own name before its children");
    }

    // one row per file
    expect(sameFile("C:/A/b.png", "c:\\a\\B.PNG"), "same file, other spelling");
    expect(!sameFile("C:/A/b.png", "C:/A/c.png"), "other file");

    std::printf("%s\n", failures ? "FAIL" : "ok");
    return failures ? 1 : 0;
}
