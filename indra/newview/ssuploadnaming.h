/**
 * @file ssuploadnaming.h
 * @brief Level-of-detail naming for model uploads, from the settings and the files (#703, decision 27).
 *
 * The viewer side of ssuploadnames.h: reads MeshLodNaming, MeshLodNamingUnsure and the five Mesh*Suffix
 * settings (Custom's patterns; only this file reads them) and the picked file's folder, and gives the model
 * preview, the local mesh and the bulk uploader one suffix array per load.
 */

#ifndef SS_UPLOADNAMING_H
#define SS_UPLOADNAMING_H

#include "ssuploadnames.h"

#include "llmodelloader.h"

#include <map>
#include <string>
#include <vector>

// Once, on MeshLodNamingConverted: classic's saved suffixes become MeshLodNaming (Automatic for the SL standard,
// the preset they match, else Custom). Runs at startup. Nothing else writes MeshLodNaming: later changes to the
// suffix settings (classic's uploader, Settings' Cancel restoring a pattern) never move the naming.
void ssUploadNamingMigrate();

// The five Mesh*Suffix settings as saved (without '_'): Custom's patterns, and physics for every naming.
ssuploadnames::Suffixes ssUploadCustomSuffixes();

// The suffixes for loading picked_path: under Automatic, read from the model files beside it (same base name,
// non-recursive) plus object_names (the objects a first load found in it). *sure is false when Automatic found
// no level names or only _LOD1/_LOD2. The array is LLModelLoader::LODSuffixArray.
ssuploadnames::Suffixes ssUploadSuffixes(const std::string& picked_path, const std::vector<std::string>& object_names,
                                         bool* sure = nullptr);

// After a High load that was not sure of its order and so read the object names as written (an empty suffix
// array): resolve the order again with those names (one file holding chair_LOD0..LOD3 is the game-engine order)
// and name the models (base + High's suffix) and their instances (base) as the loader would have. Shared by the
// model preview and the local mesh. Returns the suffixes; *sure as ssUploadSuffixes.
ssuploadnames::Suffixes ssUploadResolveAfterLoad(const std::string& picked_path, LLModelLoader::model_list& models,
                                                 LLModelLoader::scene& scene, bool* sure = nullptr);

// The bulk uploader: each model's order, by ssuploadnames::modelKey of a file's stem, read from that model's own
// files in the list (under Automatic), so SL-standard and game-engine models can share a folder.
std::map<std::string, ssuploadnames::Suffixes> ssUploadSuffixesByModel(const std::vector<std::string>& files);

// Settings' Try a name: the level and the order a name reads as under the current naming ("Lowest, game
// engine"); "" for an empty name.
std::string ssUploadTryCaption(const std::string& name);

#endif // SS_UPLOADNAMING_H
