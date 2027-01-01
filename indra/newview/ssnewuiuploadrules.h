/**
 * @file ssnewuiuploadrules.h
 * @brief The Upload window's rules (decision 27, boards 30 to 30e): kinds read from the files, rows set together,
 *        the footer and its label. No viewer types (host-tested by scripts/check/test_newui_upload_window.cpp).
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Second Life Viewer Source Code
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation;
 * version 2.1 of the License only.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 * $/LicenseInfo$
 */

#ifndef SS_NEWUIUPLOADRULES_H
#define SS_NEWUIUPLOADRULES_H

#include "ssnewuilsllex.h"
#include "../llcommon/jvcurrency.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace ssupload
{
enum class Kind
{
    Picture,
    Sound,
    Animation,
    Script,
    Notecard,
    Material,
    Model,
    ModelAndMaterials,
    Unsupported,
    Error
};

// What a .glb / .gltf holds, read from its description (never its images).
struct GltfFacts
{
    int  meshes      = 0;
    int  materials   = 0;
    bool beyond_base = false; // some material has a texture other than base colour, or any extension
};

// The kind from the extension (lower case, no dot). A .txt reads as Notecard and a glTF as ModelAndMaterials until
// the file is read (kindOfText, kindOfGltf).
inline Kind kindFromExtension(const std::string& ext)
{
    static const char* pictures[] = { "bmp", "jpg", "jpeg", "png", "tga", "webp" };
    static const char* sounds[]   = { "wav", "ogg", "mp3", "opus", "flac" };
    for (const char* e : pictures)
        if (ext == e)
            return Kind::Picture;
    for (const char* e : sounds)
        if (ext == e)
            return Kind::Sound;
    if (ext == "bvh" || ext == "anim")
        return Kind::Animation;
    if (ext == "dae" || ext == "fbx")
        return Kind::Model;
    if (ext == "gltf" || ext == "glb")
        return Kind::ModelAndMaterials;
    if (ext == "lsl")
        return Kind::Script;
    if (ext == "txt")
        return Kind::Notecard;
    return Kind::Unsupported;
}

// True when the text has `default {` at brace depth 0 (comments and strings do not count: the script lexer reads it).
inline bool hasDefaultState(const std::vector<std::u32string>& lines)
{
    const std::vector<sslsl::Token> tokens = sslsl::lex(lines);
    int depth = 0;
    for (size_t i = 0; i < tokens.size(); ++i)
    {
        const sslsl::Token& t = tokens[i];
        if (t.t == sslsl::T::Op && t.text == U"{")
            ++depth;
        else if (t.t == sslsl::T::Op && t.text == U"}")
            depth = std::max(0, depth - 1);
        else if (t.t == sslsl::T::KwDefault && depth == 0 && i + 1 < tokens.size() && tokens[i + 1].t == sslsl::T::Op &&
                 tokens[i + 1].text == U"{")
            return true;
    }
    return false;
}

// A text file's kind. text_files_as (UploadTextFilesAs): "read" (a top-level default state makes a script),
// "scripts" or "notecards". A .lsl is always a script.
inline Kind kindOfText(const std::string& ext, const std::vector<std::u32string>& lines, const std::string& text_files_as)
{
    if (ext == "lsl" || text_files_as == "scripts")
        return Kind::Script;
    if (text_files_as == "notecards")
        return Kind::Notecard;
    return hasDefaultState(lines) ? Kind::Script : Kind::Notecard;
}

inline Kind kindOfGltf(const GltfFacts& f)
{
    if (f.meshes == 0)
        return Kind::Material;
    return f.materials > 0 && f.beyond_base ? Kind::ModelAndMaterials : Kind::Model;
}

// What a row's kind menu offers for what was detected.
inline std::vector<Kind> choices(Kind detected)
{
    switch (detected)
    {
    case Kind::Script:
    case Kind::Notecard:
        return { Kind::Script, Kind::Notecard };
    case Kind::ModelAndMaterials:
        return { Kind::ModelAndMaterials, Kind::Model, Kind::Material };
    default:
        return { detected };
    }
}

// #703 UploadGltfAs (board 32): what a .glb or .gltf with materials starts as ("both", "model", "materials").
// Every other kind starts as read; the row's menu still comes from choices(detected).
inline Kind startKind(Kind detected, const std::string& gltf_as)
{
    if (detected != Kind::ModelAndMaterials)
        return detected;
    if (gltf_as == "model")
        return Kind::Model;
    if (gltf_as == "materials")
        return Kind::Material;
    return detected;
}

struct Row
{
    std::string file;
    std::string name;
    Kind        kind     = Kind::Unsupported; // what it uploads as
    Kind        detected = Kind::Unsupported; // what the file was read as (the menu's choices)
    bool        ticked   = true;
    int         width = 0, height = 0;        // a picture
    double      seconds = 0.0;                // a sound
    int         parts   = 1;                  // the items it makes: a long sound's parts, a file's materials
    int         fee     = 0;                  // L$ for the whole row
    std::string error;
    // a model (board 31d): its land impact once quoted (-1: not yet), quoted with its settings, stopped by a problem
    int         landImpact = -1;
    bool        modelReady = false;
    bool        modelBlocked = false;
    bool        modelOpen = false;            // open in the model window: that window uploads it, not the list
    int         materialFee   = 0;            // a .glb's materials with their model: their L$ and items, beside the model's own
    int         materialItems = 0;
};

// The kind chosen with several rows selected: only rows whose menu offers it change.
inline void setKind(std::vector<Row>& rows, const std::vector<size_t>& selected, Kind k)
{
    for (size_t i : selected)
    {
        if (i >= rows.size())
            continue;
        const std::vector<Kind> c = choices(rows[i].detected);
        if (std::find(c.begin(), c.end(), k) != c.end())
            rows[i].kind = k;
    }
}

inline bool losslessAllowed(int w, int h) { return w > 0 && h > 0 && w <= 128 && h <= 128; } // LL_IMAGE_REZ_LOSSLESS_CUTOFF

// The parts a sound uploads as, as LLSoundSplitUpload::planFor / llaudio_plan_split count them: one up to the 30 s
// limit, else the frames over the rounded part length, rounded up.
inline int soundParts(double seconds, double segment, uint32_t rate = 44100)
{
    if (seconds <= 30.0)
        return 1;
    const uint64_t frames = (uint64_t)std::llround(seconds * (double)rate);
    const uint64_t seg    = (uint64_t)std::llround(segment * (double)rate);
    if (seg == 0)
        return 1;
    return (int)((frames + seg - 1) / seg);
}

// "0:42", "2:14"
inline std::string lengthText(double seconds)
{
    const long s = std::lround(std::floor(std::max(0.0, seconds)));
    std::string ss = std::to_string(s % 60);
    if (ss.size() < 2)
        ss.insert(0, "0");
    return std::to_string(s / 60) + ":" + ss;
}

// An animation's length: "3.2 s" under a minute, "1:15" from one.
inline std::string animationText(double seconds)
{
    if (seconds >= 60.0)
        return lengthText(seconds);
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.1f s", std::max(0.0, seconds));
    return buf;
}

// A .bvh's length from its text, as the classic BVH loader counts it (LLBVHLoader::loadBVHFile: the frames less two,
// the reference frame and the last frame's start being the end, at least one, times the frame time, in F32): the
// MOTION section's "Frames:" and "Frame Time:", each read as one value after its label. 0 when either is missing or
// not a positive number.
inline double bvhSeconds(const std::string& text)
{
    const size_t motion = text.find("MOTION");
    if (motion == std::string::npos)
        return 0.0;
    auto valueAfter = [&text, motion](const char* label) -> double
    {
        const size_t at = text.find(label, motion);
        if (at == std::string::npos)
            return 0.0;
        const char* p = text.c_str() + at + std::char_traits<char>::length(label);
        char* end = nullptr;
        const double v = std::strtod(p, &end);
        return end != p && std::isfinite(v) && v > 0.0 ? v : 0.0;
    };
    const double frames = valueAfter("Frames:");
    const double frameTime = valueAfter("Frame Time:");
    return frames > 0.0 && std::floor(frames) == frames ? double(std::max(float(frames - 2.0), 1.0f) * float(frameTime)) : 0.0;
}

// Why a file read for the window cannot upload (Review Focus 1): its row is an error with the reason, never counted.
enum class Problem
{
    None,
    Empty,        // an animation of no bytes
    NotAnimation, // a .bvh without its HIERARCHY, or with no frames or frame time
    TooLong,      // a .bvh longer than an animation may last (MAX_ANIM_DURATION)
    TooLarge,     // a .bvh too large to read (`bytes` < 0)
    EmptyScript   // a .lsl with nothing but white space
};

// An animation file: `bytes` its size (< 0: too large to read), `text` a .bvh's text, `most` the longest an animation
// may last (s). The classic BVH loader wants HIERARCHY on the first line that has text.
inline Problem animationProblem(const std::string& ext, long long bytes, const std::string& text, double most)
{
    if (bytes == 0)
        return Problem::Empty;
    if (ext != "bvh")
        return Problem::None;
    if (bytes < 0)
        return Problem::TooLarge;
    const size_t first = text.find_first_not_of(" \t\r\n");
    const size_t end   = first == std::string::npos ? std::string::npos : text.find_first_of("\r\n", first);
    if (first == std::string::npos || text.substr(first, end == std::string::npos ? std::string::npos : end - first).find("HIERARCHY") == std::string::npos)
        return Problem::NotAnimation;
    const double seconds = bvhSeconds(text);
    if (seconds <= 0.0)
        return Problem::NotAnimation;
    return float(seconds) > float(most) ? Problem::TooLong : Problem::None; // (in F32, as the loader compares)
}

// A text file read as a script: a .lsl with no code cannot be uploaded (a .txt of none reads as an empty notecard).
inline Problem scriptProblem(const std::string& ext, const std::vector<std::u32string>& lines)
{
    if (ext != "lsl")
        return Problem::None;
    for (const std::u32string& l : lines)
        if (l.find_first_not_of(U" \t\r\n") != std::u32string::npos)
            return Problem::None;
    return Problem::EmptyScript;
}

// "1024 × 512"
inline std::string sizeText(int w, int h) { return std::to_string(w) + " \xC3\x97 " + std::to_string(h); }

// "2,560"
inline std::string thousands(long long v)
{
    std::string d = std::to_string(v < 0 ? -v : v), out;
    for (size_t i = 0; i < d.size(); ++i)
    {
        if (i && (d.size() - i) % 3 == 0)
            out += ',';
        out += d[i];
    }
    return v < 0 ? "-" + out : out;
}

// What the next Upload sends: a model once its fee is worked out and no problem stops it (board 31d).
inline bool sends(const Row& r)
{
    if (!r.ticked || r.kind == Kind::Error || r.kind == Kind::Unsupported)
        return false;
    if (r.kind == Kind::Model || r.kind == Kind::ModelAndMaterials)
        return r.modelReady && !r.modelBlocked && !r.modelOpen;
    return true;
}

struct Footer
{
    int items   = 0; // what the next Upload makes (a long sound is several)
    int total   = 0; // L$
    int waiting = 0; // rows past the cap, for a later press
};

inline Footer footer(const std::vector<Row>& rows, size_t cap = 256)
{
    Footer f;
    size_t taken = 0;
    for (const Row& r : rows)
    {
        if (!sends(r))
            continue;
        if (taken == cap)
        {
            ++f.waiting;
            continue;
        }
        ++taken;
        f.items += std::max(1, r.parts) + r.materialItems;
        f.total += r.fee + r.materialFee;
    }
    return f;
}

// "Upload 5 for L$44", "Upload 3, free", "L$44, you have L$30"; "(44 wait)" when rows wait for a later press.
inline std::string uploadLabel(const Footer& f, int balance)
{
    if (f.total > balance)
        return JVCurrency::prefix() + thousands(f.total) + ", you have " + JVCurrency::prefix() + thousands(balance);
    std::string s = "Upload " + std::to_string(f.items) + (f.total ? " for " + JVCurrency::prefix() + thousands(f.total) : std::string(", free"));
    if (f.waiting)
        s += " (" + std::to_string(f.waiting) + " wait)";
    return s;
}

// The end line (board 30e): what was uploaded and what it cost, what failed and whether it was charged. A failure is
// not charged unless it failed after the file was sent (`chargeUnknown` of the `failed`): then it may have been.
// "5 uploaded for L$44, 1 failed: not charged"; "3 uploaded, free"; "Nothing uploaded, 2 failed: not charged".
inline std::string endText(int uploaded, int cost, int failed, int chargeUnknown = 0)
{
    std::string s = uploaded <= 0 ? std::string("Nothing uploaded")
                    : std::to_string(uploaded) + " uploaded" + (cost > 0 ? " for " + JVCurrency::prefix() + thousands(cost) : std::string(", free"));
    if (failed <= 0)
        return s;
    chargeUnknown = std::clamp(chargeUnknown, 0, failed);
    s += ", " + std::to_string(failed) + " failed: ";
    if (!chargeUnknown)
        return s + "not charged";
    if (chargeUnknown == failed)
        return s + (failed == 1 ? "it may have been charged" : "they may have been charged");
    return s + std::to_string(failed - chargeUnknown) + " not charged, " + std::to_string(chargeUnknown) + " may have been charged";
}

// A sent row's items (board 30e): what each became. The batch tells each item once (Sent first when it went to the
// server, then Done, Failed or Cancelled); a retried item is told again. Retry puts a failed item on its way again before
// its retry runs (it may be told at once); the retry says whether it was admitted, and a refused one is failed again.
// Each item is told with what it cost (`spent`): a done one its fee, a failed one what was charged before it failed (a
// material's textures), so a row's L$ is never a share of its fee (a file's materials cost what their textures do).
enum class Heard
{
    Sent,
    Done,
    Failed,
    Cancelled
};
struct Progress
{
    int items = 1; // what the row makes: a long sound's parts, a file's materials
    int sent = 0, done = 0, failed = 0, unknown = 0, stopped = 0; // unknown: failed after it was sent
    int retrying = 0, retrySent = 0; // retried, not ended again; of them, heard as sent
    int spent = 0;                   // L$ its items were told to have cost

    int  finished() const { return done + failed + stopped; }
    bool ended() const { return finished() >= items; }
    // One attempt of a row uploaded again (from the model window after a failure): a Sent after it ended starts its
    // progress again, so its items count once and what it spends is the attempt's.
    void hearAttempt(Heard h, bool chargeUnknown = false, int cost = 0)
    {
        if (h == Heard::Sent && ended())
        {
            const int n = items;
            *this       = Progress();
            items       = n;
        }
        hear(h, chargeUnknown, cost);
    }
    void hear(Heard h, bool chargeUnknown = false, int cost = 0)
    {
        if (h == Heard::Done || h == Heard::Failed)
            spent += std::max(0, cost);
        if (h == Heard::Sent)
        {
            ++sent;
            if (retrying > retrySent)
                ++retrySent;
            return;
        }
        if (retrying > 0)
        {
            --retrying;
            retrySent = std::max(0, retrySent - 1);
        }
        switch (h)
        {
        case Heard::Done: ++done; break;
        case Heard::Failed: ++failed; unknown += chargeUnknown ? 1 : 0; break;
        default: ++stopped; break;
        }
    }
    // Retry: the failed items that were not charged go again, at most `most` (those with a retry); how many.
    int retry(int most = 1 << 30)
    {
        const int n = std::clamp(failed - unknown, 0, std::max(0, most));
        failed -= n;
        retrying += n;
        return n;
    }
    // `n` retries refused at the press (nothing was sent, nothing will be told): failed again, their retries usable.
    void refused(int n = 1)
    {
        n = std::clamp(n, 0, std::max(0, retrying - retrySent)); // (hi never under lo)
        retrying -= n;
        failed += n;
    }
};

// What the model engine does next for a model row (final review 2): a model is uploaded by one path, once. Nothing for a
// row open in the model window (the window has it), one not read, or one sent that was already sent on or ended; Send
// for a row an Upload queued that has not gone yet; Ask for one read and not worked out with its settings.
enum class ModelTurn
{
    None,
    Send,
    Ask
};
inline ModelTurn modelTurn(const Row& r, bool read, bool sent, bool queued, bool asked, const Progress& p)
{
    if (r.modelOpen || !read || (r.kind != Kind::Model && r.kind != Kind::ModelAndMaterials))
        return ModelTurn::None;
    if (sent)
        return queued && !p.ended() && p.sent == 0 && p.done == 0 ? ModelTurn::Send : ModelTurn::None;
    return asked ? ModelTurn::None : ModelTurn::Ask;
}

// The failed items of an ended row Retry sends again: those not charged that have a retry (`retries` kept).
inline int retryCount(const Progress& p, size_t retries)
{
    return p.ended() && p.failed > p.unknown ? std::min(p.failed - p.unknown, int(std::min<size_t>(retries, 1u << 30))) : 0;
}

// A sent row, for the sums: its progress, the fee quoted when it was sent, and what each kept retry would cost (in the
// order Retry runs them).
struct SentRow
{
    Progress         up;
    int              fee = 0;
    std::vector<int> retryCosts;
};
// What the sent rows add up to (board 30e: the footer while they upload, then the end line and Retry for the failures).
struct Sums
{
    int done = 0, items = 0;      // items done, of the items sent
    int spent = 0, quoted = 0;    // L$ the items were told to have cost; the fees quoted for the rows
    int failed = 0, unknown = 0;  // failed items; of them, after something was charged
    int again = 0, againCost = 0; // what Retry sends again, and its L$
};
inline Sums sums(const std::vector<SentRow>& rows)
{
    Sums s;
    for (const SentRow& r : rows)
    {
        s.done += r.up.done;
        s.items += std::max(1, r.up.items);
        s.spent += r.up.spent;
        s.quoted += r.fee;
        s.failed += r.up.failed;
        s.unknown += r.up.unknown;
        const int n = retryCount(r.up, r.retryCosts.size());
        s.again += n;
        for (int i = 0; i < n; ++i)
            s.againCost += r.retryCosts[size_t(i)];
    }
    return s;
}

// The kind a row shows: what it uploads as once read; before that, and for a file that could not be read, what its
// extension says (a .txt a notecard, a glTF a model with materials, until it is read).
inline Kind shownKind(bool read, Kind kind, const std::string& ext)
{
    return !read || kind == Kind::Error ? kindFromExtension(ext) : kind;
}

// A row whose every item uploaded (owner, 2026-12-07): it shows where it went for kShowDoneSec once its batch has
// ended, then fades from the list (kFadeSec), the rows under it moving up. A row never sent, one still uploading or
// retried, and one with a failure or a stop stay (Retry).
constexpr double kShowDoneSec = 10.0, kFadeSec = 0.6;
enum class DonePhase
{
    Showing,
    Fading,
    Gone
};
// `since`: seconds since the row uploaded with its batch ended
inline DonePhase donePhase(double since)
{
    return since < kShowDoneSec ? DonePhase::Showing : since < kShowDoneSec + kFadeSec - 1e-9 ? DonePhase::Fading : DonePhase::Gone;
}
// Nothing moves under the pointer: while it is on the list, and for kHoverGraceSec after it leaves, a row due to fade
// waits at the edge, then fades with the others due (owner: "the least jarring ... regardless of how much you upload").
constexpr double kHoverGraceSec = 1.0;
inline bool listHeld(bool hovered, double leftAt, double now) { return hovered || now - leftAt < kHoverGraceSec; }
// `doneAt` as held: `agedAt` is when the rows were last aged; a row still showing then and due now keeps showing.
inline double heldDoneAt(double doneAt, double now, double agedAt, bool held)
{
    if (!held || donePhase(std::max(0.0, agedAt - doneAt)) != DonePhase::Showing)
        return doneAt;
    return std::max(doneAt, now - kShowDoneSec + 0.05);
}
inline bool uploadedCleanly(bool sent, const Progress& p)
{
    return sent && p.ended() && p.done >= p.items && p.failed == 0 && p.stopped == 0 && p.unknown == 0 && p.retrying == 0;
}
// Closing the window (owner, 2026-12-07): the rows that uploaded go; every other row (not uploaded yet, failed or stopped
// with its Retry) stays for the next window; closed while it uploads, every row stays as it is (the batch goes on).
inline bool keptAfterClose(bool sent, const Progress& p, bool busy) { return busy || !uploadedCleanly(sent, p); }

// A sent row that ended short of its items (a failure, a stop) and is not being retried: it did not upload. Kept when
// files are added, under its own heading below them (owner, 2026-12-07).
inline bool notUploaded(bool sent, const Progress& p) { return sent && p.ended() && p.retrying == 0 && p.done < p.items; }

// The row the "Not uploaded" heading sits over: the first of the rows that did not upload when they are all together
// at the end, below at least one other row; none otherwise (only such rows, or not grouped yet right after an upload).
inline size_t notUploadedHead(const std::vector<bool>& notUp)
{
    const size_t none  = static_cast<size_t>(-1);
    const auto   first = std::find(notUp.begin(), notUp.end(), true);
    if (first == notUp.end() || first == notUp.begin() || std::find(first, notUp.end(), false) != notUp.end())
        return none;
    return static_cast<size_t>(first - notUp.begin());
}

// Files added: the rows that did not upload go below the others, each group in its own order.
template <class T> void groupNotUploaded(std::vector<T>& rows, const std::vector<bool>& notUp)
{
    std::vector<T> others, failed;
    for (size_t i = 0; i < rows.size(); ++i)
        (i < notUp.size() && notUp[i] ? failed : others).push_back(std::move(rows[i]));
    for (T& r : failed)
        others.push_back(std::move(r));
    rows = std::move(others);
}

// "Open classic uploader": the classic path for the focused row's file, opened with that one file. A picture, a sound
// and an animation have their own uploaders; a model goes to the model uploader; a material goes to the classic bulk
// list. A script and a notecard have none: the classic bulk list cannot upload text (its classify marks .txt and .lsl
// unsupported). A file that could not be read goes where its extension would; one that cannot upload has none (the row
// is greyed).
enum class Classic
{
    None,
    Image,
    Sound,
    Animation,
    Model,
    Bulk
};

inline Classic classicPath(Kind kind, const std::string& ext)
{
    if (kind == Kind::Error)
        kind = kindFromExtension(ext);
    switch (kind)
    {
    case Kind::Picture: return Classic::Image;
    case Kind::Sound: return Classic::Sound;
    case Kind::Animation: return Classic::Animation;
    case Kind::Model:
    case Kind::ModelAndMaterials: return Classic::Model;
    case Kind::Material: return Classic::Bulk;
    default: return Classic::None;
    }
}

// The ways in (decision 27): one model file (.dae, .fbx) goes straight to the model uploader; several files, or any other
// file, go to the window. A glTF goes to the window, which reads it (it can be materials only).
inline bool singleModel(const std::vector<std::string>& files)
{
    if (files.size() != 1)
        return false;
    const std::string& f   = files.front();
    const size_t       dot = f.find_last_of('.'), sep = f.find_last_of("/\\");
    if (dot == std::string::npos || (sep != std::string::npos && dot < sep))
        return false;
    std::string ext = f.substr(dot + 1);
    for (char& c : ext)
        c = (char)std::tolower((unsigned char)c);
    return kindFromExtension(ext) == Kind::Model;
}

// An item's name clipped to the inventory limit (`most` bytes, DB_INV_ITEM_NAME_STR_LEN), never inside a UTF-8
// character, white space left at the cut trimmed.
inline std::string clipName(std::string name, size_t most)
{
    if (name.size() <= most)
        return name;
    size_t cut = most;
    while (cut > 0 && ((unsigned char)name[cut] & 0xC0) == 0x80) // name[cut] continues the character before it
        --cut;
    name.resize(cut);
    while (!name.empty() && std::isspace((unsigned char)name.back()))
        name.pop_back();
    return name;
}

// One row per file: case and separators do not matter (Windows paths).
inline bool sameFile(const std::string& a, const std::string& b)
{
    if (a.size() != b.size())
        return false;
    for (size_t i = 0; i < a.size(); ++i)
    {
        char x = a[i] == '\\' ? '/' : (char)std::tolower((unsigned char)a[i]);
        char y = b[i] == '\\' ? '/' : (char)std::tolower((unsigned char)b[i]);
        if (x != y)
            return false;
    }
    return true;
}

// A file added again (by any spelling): a listed row not sent yet is read again in place (the person fixed the file, as
// the error note says to); a sent row is left as it is, and so is a row this same add made (rows from `thisAdd` on: the
// file was given twice, one read); any other file is added. `at`: the listed row.
enum class Again
{
    Add,
    Reread,
    Keep
};
inline Again addedAgain(const std::vector<std::string>& listed, const std::vector<bool>& sent, const std::string& file, size_t& at,
                        size_t thisAdd = size_t(-1))
{
    for (size_t i = 0; i < listed.size(); ++i)
        if (sameFile(listed[i], file))
        {
            at = i;
            return i >= thisAdd || (i < sent.size() && sent[i]) ? Again::Keep : Again::Reread;
        }
    return Again::Add;
}

// The files of one add, each once (sameFile), in the order given: a file given twice is one row and one read, whether
// it is new to the list or a listed row read again.
inline std::vector<std::string> onceEach(const std::vector<std::string>& files)
{
    std::vector<std::string> out;
    for (const std::string& f : files)
        if (std::none_of(out.begin(), out.end(), [&f](const std::string& o) { return sameFile(o, f); }))
            out.push_back(f);
    return out;
}

// ---- Into's Recent list (board 30d): the last folders used, as ids, newest first ----
constexpr size_t kRecentFoldersMost = 5;

inline std::vector<std::string> recentAdd(std::vector<std::string> list, const std::string& id, size_t most = kRecentFoldersMost)
{
    if (id.empty())
        return list;
    list.erase(std::remove(list.begin(), list.end(), id), list.end());
    list.insert(list.begin(), id);
    if (list.size() > most)
        list.resize(most);
    return list;
}

// The ids still worth showing (`keep`: it exists and is not in the Trash), in their order.
template <class Keep>
inline std::vector<std::string> recentKeep(const std::vector<std::string>& list, Keep keep)
{
    std::vector<std::string> out;
    for (const std::string& id : list)
        if (keep(id))
            out.push_back(id);
    return out;
}

inline std::vector<std::string> recentSplit(const std::string& text)
{
    std::vector<std::string> out;
    std::string              word;
    for (const char c : text + " ")
    {
        if (c == ' ' || c == '\t' || c == '\n')
        {
            if (!word.empty())
                out.push_back(word);
            word.clear();
        }
        else
            word += c;
    }
    return out;
}

inline std::string recentJoin(const std::vector<std::string>& list)
{
    std::string out;
    for (const std::string& id : list)
        out += (out.empty() ? "" : " ") + id;
    return out;
}

// ---- Choose a folder: the list narrowed by what is typed ----
inline std::string lowerAscii(std::string t)
{
    for (char& c : t)
        c = char(std::tolower((unsigned char)c));
    return t;
}

// Which of `paths` ("Parent / Folder") to list, in order: those that hold every word of `query` (any part of the path,
// any case); the recent ones (`recent`, indexes, newest first) first, then those whose own name holds the words, then the
// rest by path. `total` is the count before the cap (`most`).
inline std::vector<size_t> narrowFolders(const std::vector<std::string>& paths, const std::vector<size_t>& recent, const std::string& query,
                                         size_t most, size_t& total)
{
    const std::vector<std::string> words = recentSplit(lowerAscii(query));
    struct Hit { size_t index; size_t recentRank; int leaf; std::string key; };
    std::vector<Hit> hits;
    for (size_t i = 0; i < paths.size(); ++i)
    {
        const std::string path = lowerAscii(paths[i]);
        const size_t      cut  = path.rfind(" / ");
        const std::string leaf = cut == std::string::npos ? path : path.substr(cut + 3);
        bool all = true, inLeaf = true;
        for (const std::string& w : words)
        {
            all    = all && path.find(w) != std::string::npos;
            inLeaf = inLeaf && leaf.find(w) != std::string::npos;
        }
        if (!all)
            continue;
        const auto at = std::find(recent.begin(), recent.end(), i);
        hits.push_back({ i, at == recent.end() ? recent.size() : size_t(at - recent.begin()), words.empty() || inLeaf ? 0 : 1, path });
    }
    std::stable_sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) {
        if (a.recentRank != b.recentRank) return a.recentRank < b.recentRank;
        if (a.leaf != b.leaf) return a.leaf < b.leaf;
        return a.key < b.key;
    });
    total = hits.size();
    std::vector<size_t> out;
    for (size_t i = 0; i < hits.size() && i < most; ++i)
        out.push_back(hits[i].index);
    return out;
}
} // namespace ssupload

#endif // SS_NEWUIUPLOADRULES_H
