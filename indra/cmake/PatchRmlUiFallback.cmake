# Preserve fallback requests even when the host already loaded that family/style.
# Extra arguments: hashes of later patch states of the same file (already patched further: done).
function(sl_rml_fallback_patch name before after needle replacement)
  set(source "${RMLUI_SOURCE_DIR}/Source/Core/FontEngineDefault/${name}")
  file(SHA256 "${source}" hash)
  if(hash STREQUAL after OR hash IN_LIST ARGN)
    return()
  endif()
  if(NOT hash STREQUAL before)
    message(FATAL_ERROR "RmlUi fallback patch requires pinned 6.3 ${name}")
  endif()
  file(READ "${source}" text)
  string(REPLACE "${needle}" "${replacement}" text "${text}")
  file(WRITE "${source}" "${text}")
  file(SHA256 "${source}" hash)
  if(NOT hash STREQUAL after)
    message(FATAL_ERROR "Unexpected RmlUi fallback output ${name}")
  endif()
endfunction()
sl_rml_fallback_patch("FontFamily.cpp" "27750d10658c077fbc83ee73bcf4f2a89a3dac78321593acdc64b0852107aa84" "9725c23030c0f4f02bd509f7aba663aecc0acedd820fb29674855632f716a48a" [=[return {FontProvider::FontFaceLoadResult::Duplicate, nullptr};]=] [=[return {FontProvider::FontFaceLoadResult::Duplicate, face.face.get()};]=] d60d262ae4f5f9a8cf737672a7a008987ef172cc558a2133b5e9931720d8358c)
sl_rml_fallback_patch("FontProvider.cpp" "314e8be0e6f2012fe8ea6ee58cd9c0495d49df58f181ce1d55df2b23a08a03ab" "cbbcba45242ab7beb67fc8128a527662ba0a9a49ee2a06438a82ec6c8799ee79" [=[if (result != FontFaceLoadResult::Success)
		return result;]=] [=[if (result == FontFaceLoadResult::Error)
		return result;]=] "08172ebb33801f54a89d26c218ccc9f6584127ef74ed11be90820ad25f4eed25" "367a5be688843d62e42feeafcbe1527f09bdc06d2c08dffe10f790b999f76321" 42e81a91b183736175a28aa4d52ff24fbd66ade15f7dbe5618f65917dc3fa45a)

# #1788: a variable font's weights load in a loop over ONE file buffer. The buffer went to the first
# weight's AddFace by value; a Duplicate (that weight already loaded, e.g. the family reached through
# another path) destroyed it, and the next weight's FT_New_Memory_Face read freed memory (SIGSEGV at
# login with Noto Serif CJK on Fedora). AddFace now takes the buffer by reference and moves it only
# into a face it keeps; a Duplicate leaves it for the next weight, and it is freed at the end if no
# weight kept it.
sl_rml_fallback_patch("FontFamily.h" "f46eea0d8a5038c553a953851264f829dae3037f4449d71aa683a2d21e030abf" "a286c7bddb5fcdf57828d652479411d4b55b50fc8bc26a6a7e6889d071019dfe"
  [=[UniquePtr<byte[]> face_memory);]=] [=[UniquePtr<byte[]>& face_memory);]=])
sl_rml_fallback_patch("FontFamily.cpp" "9725c23030c0f4f02bd509f7aba663aecc0acedd820fb29674855632f716a48a" "d60d262ae4f5f9a8cf737672a7a008987ef172cc558a2133b5e9931720d8358c"
  "Style::FontWeight weight, UniquePtr<byte[]> face_memory)\n\t-> AddFaceResult" "Style::FontWeight weight, UniquePtr<byte[]>& face_memory)\n\t-> AddFaceResult")
sl_rml_fallback_patch("FontProvider.h" "9fe8bd5835535341df670ebfa3afc89cd05291b017aeefd1ba374da51b9feffa" "d338397cd1dc69da15f2745216610e8b6d21e4cda1568ef3dd7ef53f80c2f214"
  [=[bool fallback_face, UniquePtr<byte[]> face_memory);]=] [=[bool fallback_face, UniquePtr<byte[]>& face_memory);]=])
sl_rml_fallback_patch("FontProvider.cpp" "cbbcba45242ab7beb67fc8128a527662ba0a9a49ee2a06438a82ec6c8799ee79" "08172ebb33801f54a89d26c218ccc9f6584127ef74ed11be90820ad25f4eed25"
  "\tUniquePtr<byte[]> face_memory) -> FontFaceLoadResult" "\tUniquePtr<byte[]>& face_memory) -> FontFaceLoadResult"
  "367a5be688843d62e42feeafcbe1527f09bdc06d2c08dffe10f790b999f76321" "42e81a91b183736175a28aa4d52ff24fbd66ade15f7dbe5618f65917dc3fa45a")
sl_rml_fallback_patch("FontProvider.cpp" "08172ebb33801f54a89d26c218ccc9f6584127ef74ed11be90820ad25f4eed25" "367a5be688843d62e42feeafcbe1527f09bdc06d2c08dffe10f790b999f76321"
  [=[font_family->AddFace(face, style, weight, std::move(face_memory));]=] [=[font_family->AddFace(face, style, weight, face_memory);]=]
  "42e81a91b183736175a28aa4d52ff24fbd66ade15f7dbe5618f65917dc3fa45a")
sl_rml_fallback_patch("FontProvider.cpp" "367a5be688843d62e42feeafcbe1527f09bdc06d2c08dffe10f790b999f76321" "42e81a91b183736175a28aa4d52ff24fbd66ade15f7dbe5618f65917dc3fa45a"
  [=[variation_weight, fallback_face, std::move(face_memory));]=] [=[variation_weight, fallback_face, face_memory);]=])

# Application-owned, on-demand fallback, after the pinned engine's eager chain.
set(_source "${RMLUI_SOURCE_DIR}/Source/Core/FontEngineDefault/FontFaceHandleDefault.cpp")
file(READ "${_source}" _text)
file(SHA256 "${_source}" _before)
if(_before STREQUAL "6cdabe6cf9700e2ff2e441d4e9412d289a48097a22a346f8b14fd87c91bef6d4")
  return()
endif()
if(NOT _before STREQUAL "ba935cc21d8484d7c2a67057bdef89e13562b970b639fedf995d6cde7b55c332")
  message(FATAL_ERROR "RmlUi fallback hook requires pinned 6.3 source")
endif()
set(_anchor "namespace Rml {")
set(_hook [=[namespace Rml {

using SlFallbackResolver = bool (*)(unsigned int);
static SlFallbackResolver slFallbackResolver = nullptr;
extern "C" void slRmlSetFallbackResolver(SlFallbackResolver resolver)
{
    slFallbackResolver = resolver;
}
]=])
string(REPLACE "${_anchor}" "${_hook}" _text "${_text}")
set(_anchor "			// If we still have not found a glyph, use the replacement character.")
set(_hook [=[            // Ask the application's classic/system resolver only after eager faces fail.
            // A successful callback adds a new fallback face; retry once through that chain.
            if (it_glyph == glyphs.end() && slFallbackResolver &&
                slFallbackResolver(static_cast<unsigned int>(character)))
                return GetOrAppendGlyph(character, true);

]=])
string(FIND "${_text}" "${_anchor}" _found)
if(_found LESS 0)
  message(FATAL_ERROR "Pinned fallback insertion point changed")
endif()
string(REPLACE "${_anchor}" "${_hook}${_anchor}" _text "${_text}")
file(WRITE "${_source}" "${_text}")
file(SHA256 "${_source}" _after)
if(NOT _after STREQUAL "6cdabe6cf9700e2ff2e441d4e9412d289a48097a22a346f8b14fd87c91bef6d4")
  message(FATAL_ERROR "Unexpected RmlUi fallback hook output")
endif()
