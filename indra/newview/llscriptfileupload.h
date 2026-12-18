/**
 * @file llscriptfileupload.h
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

#ifndef LL_LLSCRIPTFILEUPLOAD_H
#define LL_LLSCRIPTFILEUPLOAD_H

#include "llbulkupload.h"
#include "lluploadqueue.h"

#include <functional>
#include <string>
#include <vector>

// File > Upload > Script (.lsl / .txt)...: each file becomes a new LSL script in the Scripts
// folder, named after the file (extension dropped, at most 63 characters). The source is read
// as UTF-8 (BOM stripped, CRLF/CR -> LF), then uploaded and compiled as Mono through the
// region's UpdateScriptAgent capability, the same path the script editor's Save takes. A file
// that is unreadable, not valid UTF-8, or larger than the LSL source limit (64 KiB) is
// refused, never truncated. A script that fails to compile stays in inventory with its
// source saved. Free: no cost prompt. One toast per file reports the result.
void start_script_file_upload(const std::vector<std::string>& filenames);

// The Upload window (decision 27): one file as start_script_file_upload sends it (the same read,
// create and Mono compile), into dest (null: the Scripts folder), as one item of the batch, with
// done told how it ended (Sent, then Done or Failed) instead of a toast. name: the item's name
// (the row's; empty: the file's, as the classic upload names it). Refused: nothing was created;
// call again later.
LLAdmission upload_script_file(const std::string& file, const LLUUID& dest, LLUploadTracker::batch_t batch,
                               std::function<void(const LLBulkUpload::FileOutcome&)> done, const std::string& name = std::string());

// A text file read as script source: UTF-8 checked, BOM dropped, CRLF / CR -> LF, at most 64 KiB
// (never truncated). An empty file reads. false: reason_key is why, a strings.xml name (LLTrans on
// the main thread). Any thread.
bool read_script_file_text(const std::string& filename, std::string& text, std::string& reason_key);

#endif // LL_LLSCRIPTFILEUPLOAD_H
