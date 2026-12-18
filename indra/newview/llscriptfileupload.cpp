/**
 * @file llscriptfileupload.cpp
 * @brief Upload .lsl / .txt files as LSL scripts named after the file.
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Slipstream Viewer Source Code
 * Copyright (C) 2026, Slipstream Viewer contributors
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

#include "llviewerprecompiledheaders.h"

#include "llscriptfileupload.h"

#include <map>
#include <memory>
#include <set>
#include <vector>

#include "lldbstrings.h"
#include "lldir.h"
#include "llfile.h"
#include "llnotificationsutil.h"
#include "llpermissionsflags.h"
#include "llstring.h"
#include "lltrans.h"

#include "llagent.h"
#include "fslslpreproc.h"         // the LSL preprocessor (run on upload when it is on)
#include "llviewercontrol.h"
#include "llappviewer.h"          // gDisconnected
#include "llcallbacklist.h"       // doAfterInterval()
#include "llfloaterperms.h"
#include "llinventorymodel.h"
#include "llviewerassetupload.h"  // LLScriptAssetUpload
#include "llviewerinventory.h"
#include "llviewermessage.h"      // suppress_inventory_auto_open_for_folder()

// llviewerinventory.cpp (not in a header): applies the Scripts everyone / group defaults.
void set_default_permissions(LLViewerInventoryItem* item, std::string perm_type);

namespace
{
    // The most source text a script upload takes. The script editor does not cap the text
    // itself; the sim refuses anything past 64 KiB, so refuse here with a clear message
    // instead of uploading an item that can never compile.
    constexpr size_t kMaxScriptSource = 65536;

    // The compile target the script editor's Save uses for a new LSL script.
    const char* const kCompileTarget = "mono";
    const char* const kCompileTargetLsl2 = "lsl2";

    // Compile errors shown in the toast; the rest are summarised.
    constexpr size_t kMaxErrorLines = 8;

    // Inventory name: the same clean-up the uploaders apply to asset names, then clipped to the
    // inventory name limit.
    std::string script_item_name(std::string name)
    {
        LLStringUtil::replaceNonstandardASCII(name, '?');
        LLStringUtil::replaceChar(name, '|', '?');
        LLStringUtil::stripNonprintable(name);
        LLStringUtil::trim(name);
        if (name.size() > (size_t)DB_INV_ITEM_NAME_STR_LEN)
        {
            name.resize(DB_INV_ITEM_NAME_STR_LEN);   // ASCII only after the clean-up above
            LLStringUtil::trim(name);
        }
        if (name.empty())
        {
            name = "New Script";
        }
        return name;
    }

    // Inventory name from a file name.
    std::string script_name_for(const std::string& filename)
    {
        return script_item_name(gDirUtilp->getBaseFileName(filename, true));
    }

    // Strict UTF-8 check. Rejects NUL (binary data), overlong forms, surrogates and code
    // points past U+10FFFF.
    bool valid_script_utf8(const std::string& s)
    {
        const size_t n = s.size();
        for (size_t i = 0; i < n;)
        {
            const U8 c = (U8)s[i];
            size_t extra = 0;
            U32 cp = 0;
            U32 min_cp = 0;
            if (c == 0)
            {
                return false;
            }
            else if (c < 0x80) { cp = c; }
            else if ((c & 0xE0) == 0xC0) { extra = 1; cp = c & 0x1F; min_cp = 0x80; }
            else if ((c & 0xF0) == 0xE0) { extra = 2; cp = c & 0x0F; min_cp = 0x800; }
            else if ((c & 0xF8) == 0xF0) { extra = 3; cp = c & 0x07; min_cp = 0x10000; }
            else { return false; }
            if (i + extra >= n && extra > 0)
            {
                return false;
            }
            for (size_t k = 1; k <= extra; ++k)
            {
                const U8 cc = (U8)s[i + k];
                if ((cc & 0xC0) != 0x80)
                {
                    return false;
                }
                cp = (cp << 6) | (cc & 0x3F);
            }
            if (cp < min_cp || (cp >= 0xD800 && cp <= 0xDFFF) || cp > 0x10FFFF)
            {
                return false;
            }
            i += extra + 1;
        }
        return true;
    }

    // Read a script file. On failure returns false and sets `reason_key` (strings.xml: LLTrans is for
    // the main thread). allow_empty: a file of only white space reads too (the Upload window reads
    // every text file before it is sorted). Any thread.
    bool read_script_text_key(const std::string& filename, std::string& text, std::string& reason_key, bool allow_empty)
    {
        // Read at most twice the limit (CRLF -> LF can shrink a file by up to half); the
        // exact limit is enforced on the converted text below.
        const size_t max_read = kMaxScriptSource * 2 + 3;
        llifstream in(filename.c_str(), std::ios::in | std::ios::binary);
        if (!in.is_open())
        {
            reason_key = "ScriptFileUnreadable";
            return false;
        }
        std::string raw;
        char buf[8192];
        while (in.read(buf, sizeof(buf)) || in.gcount() > 0)
        {
            raw.append(buf, (size_t)in.gcount());
            if (raw.size() > max_read)
            {
                break;
            }
        }
        if (in.bad())
        {
            reason_key = "ScriptFileUnreadable";
            return false;
        }
        if (raw.size() > max_read)
        {
            reason_key = "ScriptFileTooLarge";
            return false;
        }

        if (raw.size() >= 3 && (U8)raw[0] == 0xEF && (U8)raw[1] == 0xBB && (U8)raw[2] == 0xBF)
        {
            raw.erase(0, 3);
        }
        if (!valid_script_utf8(raw))
        {
            reason_key = "ScriptFileNotUtf8";
            return false;
        }

        // CRLF and lone CR -> LF.
        text.clear();
        text.reserve(raw.size());
        for (size_t i = 0; i < raw.size(); ++i)
        {
            if (raw[i] == '\r')
            {
                text.push_back('\n');
                if (i + 1 < raw.size() && raw[i + 1] == '\n')
                {
                    ++i;
                }
            }
            else
            {
                text.push_back(raw[i]);
            }
        }

        if (text.size() > kMaxScriptSource)
        {
            reason_key = "ScriptFileTooLarge";
            return false;
        }
        if (!allow_empty && text.find_first_not_of(" \t\n") == std::string::npos)
        {
            reason_key = "ScriptFileEmpty";
            return false;
        }
        return true;
    }

    // As read_script_text_key, `reason` in words. Main thread.
    bool read_script_text(const std::string& filename, std::string& text, std::string& reason, bool allow_empty = false)
    {
        std::string key;
        if (read_script_text_key(filename, text, key, allow_empty))
        {
            return true;
        }
        reason = LLTrans::getString(key);
        return false;
    }

    void report(const char* notification, const std::string& file, const std::string& detail)
    {
        LLSD args;
        args["FILE"] = file;
        args["REASON"] = detail;
        LLNotificationsUtil::add(notification, args);
    }

    // The classic toast (ScriptEnd::report's own name hides report()).
    void toast_report(const char* notification, const std::string& file, const std::string& detail)
    {
        report(notification, file, detail);
    }

    // How one script's upload ends: the classic toast per file, or (the Upload window) its item
    // in the batch and its row told (done).
    struct ScriptEnd
    {
        std::string              base;
        LLUploadTracker::batch_t batch = 0;
        std::function<void(const LLBulkUpload::FileOutcome&)> done;   // empty: the toasts
        std::function<bool()>    retry;                               // before anything was created; true: admitted

        void sent() const
        {
            if (done)
            {
                done(LLBulkUpload::FileOutcome());
            }
        }

        void created(const LLUUID& item) const
        {
            if (!done)
            {
                toast_report("ScriptFileCreated", base, std::string());
                return;
            }
            LLUploadTracker::instance().succeeded(batch, item);
            LLBulkUpload::FileOutcome outcome;
            outcome.state = LLBulkUpload::FileOutcome::Done;
            outcome.item = item;
            done(outcome);
        }

        // item: the script exists (with its source); it is never offered again.
        void report(const char* notification, const std::string& reason, const LLUUID& item = LLUUID::null) const
        {
            if (!done)
            {
                toast_report(notification, base, reason);
                return;
            }
            LLUploadTracker::Failure failure;
            failure.mName = base;
            failure.mReason = reason;
            LLUploadTracker::instance().failed(batch, failure);
            LLBulkUpload::FileOutcome outcome;
            outcome.state = LLBulkUpload::FileOutcome::Failed;
            outcome.item = item;
            outcome.reason = reason;
            if (item.isNull())
            {
                outcome.retry = retry;
            }
            done(outcome);
        }
    };

    // The compile errors of an upload response, one per line, capped.
    std::string format_compile_errors(const LLSD& errors)
    {
        std::string out;
        size_t shown = 0;
        size_t total = 0;
        for (LLSD::array_const_iterator it = errors.beginArray(); it != errors.endArray(); ++it)
        {
            ++total;
            if (shown >= kMaxErrorLines)
            {
                continue;
            }
            std::string line = it->asString();
            LLStringUtil::stripNonprintable(line);
            if (line.empty())
            {
                continue;
            }
            if (!out.empty())
            {
                out += "\n";
            }
            out += line;
            ++shown;
        }
        if (total > shown)
        {
            LLStringUtil::format_map_t args;
            args["[COUNT]"] = llformat("%d", (S32)(total - shown));
            out += "\n" + LLTrans::getString("ScriptFileMoreErrors", args);
        }
        return out;
    }

    // Keeps the new-item auto-open (a script editor window per new script) suppressed in
    // the folder while any of this batch's creates is outstanding. The suppression set in
    // llviewermessage.cpp is not counted, so count here.
    std::map<LLUUID, S32> sPendingCreates;

    void hold_auto_open(const LLUUID& folder_id)
    {
        if (sPendingCreates[folder_id]++ == 0)
        {
            suppress_inventory_auto_open_for_folder(folder_id, true);
        }
    }

    void release_auto_open(const LLUUID& folder_id)
    {
        auto it = sPendingCreates.find(folder_id);
        if (it == sPendingCreates.end())
        {
            return;
        }
        if (--it->second <= 0)
        {
            sPendingCreates.erase(it);
            suppress_inventory_auto_open_for_folder(folder_id, false);
        }
    }

    // ---- the LSL preprocessor on upload (SlipstreamLSLPreprocessor) ----
    // As the script editor's Save: the preprocessor's output (the source encoded inside it) is what is uploaded,
    // so the script opens with its original text. Includes resolve from inventory by name, the preprocessor's
    // include folder, and the uploaded file's own folder. A "//mono" / "//lsl2" directive picks the target.
    struct PreprocJob
    {
        std::unique_ptr<FSLSLPreprocessor> proc;
        std::vector<std::string>           errors;
        bool                               finished = false;
    };
    // Kept alive until the run ends: an include fetch holds a raw pointer to the preprocessor.
    std::set<std::shared_ptr<PreprocJob>> sPreprocJobs;

    bool preprocess_on_upload(const std::string& filename)
    {
        if (!gSavedSettings.getBOOL("SlipstreamLSLPreprocessor"))
        {
            return false;
        }
        std::string ext = gDirUtilp->getExtension(filename);
        LLStringUtil::toLower(ext);
        return ext != "lua" && ext != "luau";
    }

    // then(output, target) once the preprocessor has produced the script; fail(reason) when it stopped on an error.
    // Both run at idle, never inside the preprocessor.
    void preprocess_upload(const std::string& filename, const std::string& name, const std::string& source,
                           std::function<void(const std::string&, const char*)> then,
                           std::function<void(const std::string&)> fail)
    {
        auto job = std::make_shared<PreprocJob>();
        const std::weak_ptr<PreprocJob> weak = job;
        const char* target = FSLSLPreprocessor::mono_directive(source, true) ? kCompileTarget : kCompileTargetLsl2;

        // The run ended without output (an error, or an include fetch failed): fail once, at idle.
        auto check = [weak, fail]()
        {
            doOnIdleOneTime([weak, fail]()
            {
                std::shared_ptr<PreprocJob> j = weak.lock();
                if (!j || j->finished || j->proc->mWaving)
                {
                    return;
                }
                // Still fetching an include, no error yet: its callback resumes the run.
                if (j->errors.empty() && !j->proc->caching_files.empty())
                {
                    return;
                }
                j->finished = true;
                std::string reason;
                for (const std::string& e : j->errors)
                {
                    if (!reason.empty())
                    {
                        reason += "\n";
                    }
                    reason += e;
                }
                if (reason.empty())
                {
                    reason = LLTrans::getString("ScriptFileUploadFailed");
                }
                sPreprocJobs.erase(j);
                fail(reason);
            });
        };

        FSLSLPreprocessor::Host host;
        host.text       = [source]() { return source; };
        host.name       = [name]() { return name; };
        host.includeDir = gDirUtilp->getDirName(filename);
        host.message    = [name](const std::string& m) { LL_INFOS("FSLSLPreprocessor") << name << ": " << m << LL_ENDL; };
        host.error      = [weak, check, name](const std::string& e)
        {
            LL_WARNS("FSLSLPreprocessor") << name << ": " << e << LL_ENDL;
            if (std::shared_ptr<PreprocJob> j = weak.lock())
            {
                j->errors.push_back(e);
            }
            check();
        };
        host.done = [weak, then, target](const std::string& output)
        {
            std::shared_ptr<PreprocJob> j = weak.lock();
            if (!j || j->finished)
            {
                return;
            }
            j->finished = true;
            doOnIdleOneTime([j, then, output, target]()
            {
                sPreprocJobs.erase(j);
                then(output, target);
            });
        };
        job->proc = std::make_unique<FSLSLPreprocessor>(std::move(host));
        sPreprocJobs.insert(job);
        job->proc->preprocess_script(false, true);
        check();
    }

    // Create one script item (never replacing anything), then upload and compile its source.
    // Refused: nothing was created and nothing is reported.
    LLAdmission create_script_with_source(const std::string& name, const std::string& source, const LLUUID& folder_id,
                                          const ScriptEnd& end, const char* target = kCompileTarget)
    {
        // Released exactly once: by the create callback, or by the timer when the sim never
        // answers the create.
        auto released = std::make_shared<bool>(false);
        auto release = [folder_id, released]()
        {
            if (!*released)
            {
                *released = true;
                release_auto_open(folder_id);
            }
        };
        hold_auto_open(folder_id);
        doAfterInterval(release, 60.f);

        const std::string base = end.base;
        LLPointer<LLInventoryCallback> cb = new LLBoostFuncInventoryCallback(
            [base, source, release, end, target](const LLUUID& new_item_id)
            {
                release();

                if (new_item_id.isNull())
                {
                    LL_WARNS() << "Script upload failed for " << base << ": item create refused" << LL_ENDL;
                    end.report("ScriptFileFailed", LLTrans::getString("ScriptFileItemCreateFailed"));
                    return;
                }

                if (LLViewerInventoryItem* item = gInventory.getItem(new_item_id))
                {
                    set_default_permissions(item, "Scripts");
                    gInventory.updateItem(item);
                    gInventory.notifyObservers();
                }

                const std::string url = gAgent.getRegionCapability("UpdateScriptAgent");
                if (url.empty())
                {
                    LL_WARNS() << "Script upload failed for " << base << ": no UpdateScriptAgent capability" << LL_ENDL;
                    end.report("ScriptFileFailedEmpty", LLTrans::getString("ScriptFileNoCap"), new_item_id);
                    return;
                }

                LLResourceUploadInfo::ptr_t info = std::make_shared<LLScriptAssetUpload>(
                    new_item_id, target, source,
                    [base, end, new_item_id](LLUUID, LLUUID, LLUUID, LLSD response)
                    {
                        if (response["compiled"].asBoolean())
                        {
                            end.created(new_item_id);
                        }
                        else
                        {
                            const std::string errors = format_compile_errors(response["errors"]);
                            LL_WARNS() << "Script upload compile failed for " << base << ": " << errors << LL_ENDL;
                            end.report("ScriptFileCompileFailed", errors, new_item_id);
                        }
                    },
                    [base, end, new_item_id](LLUUID, LLUUID, LLSD, std::string reason)
                    {
                        LL_WARNS() << "Script upload failed for " << base << ": " << reason << LL_ENDL;
                        end.report("ScriptFileFailedEmpty",
                                   reason.empty() ? LLTrans::getString("ScriptFileUploadFailed") : reason, new_item_id);
                        return true;   // reported here, no second error dialog
                    });
                info->setAdditionalRetainedBytes(2 * (base.capacity() + 1) + (end.done ? 4096 : 0));
                if (end.done)
                {
                    // A step of the window's item: the bar shows it in flight, and the item's end is ours.
                    info->setBatchId(end.batch);
                    info->setCountsAsBatchItem(false);
                }
                if (!LLViewerAssetUpload::CheckAdmission(
                        LLViewerAssetUpload::EnqueueInventoryUpload(url, info)))
                    end.report("ScriptFileFailedEmpty", LLTrans::getString("ScriptFileUploadFailed"), new_item_id);
            });

        const auto admission = create_inventory_item(
            gAgentID,
            gAgentSessionID,
            folder_id,
            LLTransactionID::tnull,
            name,
            std::string(),
            LLAssetType::AT_LSL_TEXT,
            LLInventoryType::IT_LSL,
            NO_INV_SUBTYPE,
            LLFloaterPerms::getNextOwnerPerms("Scripts"),
            cb, source.capacity() + base.capacity() + 2 + (end.done ? 4096 : 0));
        if (!admission.accepted())
        {
            release();
        }
        else
        {
            end.sent();
        }
        return admission;
    }
}

void start_script_file_upload(const std::vector<std::string>& filenames)
{
    if (filenames.empty())
    {
        return;
    }

    if (gDisconnected)
    {
        report("ScriptFileFailed", gDirUtilp->getBaseFileName(filenames.front(), false),
               LLTrans::getString("SoundSplitDisconnected"));
        return;
    }

    const LLUUID folder_id = gInventory.findCategoryUUIDForType(LLFolderType::FT_LSL_TEXT);
    const bool have_cap = !gAgent.getRegionCapability("UpdateScriptAgent").empty();

    for (const std::string& filename : filenames)
    {
        const std::string base = gDirUtilp->getBaseFileName(filename, false);

        if (folder_id.isNull())
        {
            report("ScriptFileFailed", base, LLTrans::getString("ScriptFileNoFolder"));
            continue;
        }
        if (!have_cap)
        {
            // Checked before the create: no empty script item is left behind.
            report("ScriptFileFailed", base, LLTrans::getString("ScriptFileNoCap"));
            continue;
        }

        std::string source;
        std::string reason;
        if (!read_script_text(filename, source, reason))
        {
            LL_WARNS() << "Script upload refused for " << filename << ": " << reason << LL_ENDL;
            report("ScriptFileFailed", base, reason);
            continue;
        }

        ScriptEnd end;
        end.base = base;
        const std::string item_name = script_name_for(filename);
        if (preprocess_on_upload(filename))
        {
            preprocess_upload(filename, item_name, source,
                [item_name, folder_id, end, base](const std::string& output, const char* target)
                {
                    if (!LLViewerAssetUpload::CheckAdmission(create_script_with_source(item_name, output, folder_id, end, target)))
                    {
                        report("ScriptFileFailedEmpty", base, LLTrans::getString("ScriptFileUploadFailed"));
                    }
                },
                [end](const std::string& reason) { end.report("ScriptFileFailed", reason); });
            continue;
        }
        if (!LLViewerAssetUpload::CheckAdmission(create_script_with_source(item_name, source, folder_id, end)))
        {
            report("ScriptFileFailedEmpty", base, LLTrans::getString("ScriptFileUploadFailed"));
        }
    }
}

LLAdmission upload_script_file(const std::string& file, const LLUUID& dest, LLUploadTracker::batch_t batch,
                               std::function<void(const LLBulkUpload::FileOutcome&)> done, const std::string& name)
{
    ScriptEnd end;
    end.base = gDirUtilp->getBaseFileName(file, false);
    end.batch = batch;
    end.done = done;
    // Offered again only while nothing was created: as an upload of its own (no batch).
    end.retry = [file, dest, done, name]() { return LLViewerAssetUpload::CheckAdmission(upload_script_file(file, dest, 0, done, name)); };

    if (gDisconnected)
    {
        end.report("ScriptFileFailed", LLTrans::getString("SoundSplitDisconnected"));
        return LLAdmission::admitted();
    }
    const LLUUID folder_id = dest.notNull() ? dest : gInventory.findCategoryUUIDForType(LLFolderType::FT_LSL_TEXT);
    if (folder_id.isNull())
    {
        end.report("ScriptFileFailed", LLTrans::getString("ScriptFileNoFolder"));
        return LLAdmission::admitted();
    }
    if (gAgent.getRegionCapability("UpdateScriptAgent").empty())
    {
        // Checked before the create: no empty script item is left behind.
        end.report("ScriptFileFailed", LLTrans::getString("ScriptFileNoCap"));
        return LLAdmission::admitted();
    }
    std::string source;
    std::string reason;
    if (!read_script_text(file, source, reason))
    {
        LL_WARNS() << "Script upload refused for " << file << ": " << reason << LL_ENDL;
        end.report("ScriptFileFailed", reason);
        return LLAdmission::admitted();
    }
    const std::string item_name = name.empty() ? script_name_for(file) : script_item_name(name);
    if (preprocess_on_upload(file))
    {
        // Admitted now; the create follows the preprocessor (a refusal then is reported, not offered as a retry).
        preprocess_upload(file, item_name, source,
            [item_name, folder_id, end](const std::string& output, const char* target)
            {
                if (!LLViewerAssetUpload::CheckAdmission(create_script_with_source(item_name, output, folder_id, end, target)))
                {
                    end.report("ScriptFileFailedEmpty", LLTrans::getString("ScriptFileUploadFailed"));
                }
            },
            [end](const std::string& reason) { end.report("ScriptFileFailed", reason); });
        return LLAdmission::admitted();
    }
    return create_script_with_source(item_name, source, folder_id, end);
}

bool read_script_file_text(const std::string& filename, std::string& text, std::string& reason_key)
{
    return read_script_text_key(filename, text, reason_key, true);
}
