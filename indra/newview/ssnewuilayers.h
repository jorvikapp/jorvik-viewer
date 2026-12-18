// #703 BOM layers (decision 37, boards 45 and 45b): what Appearance's Wearing (ssnewuioutfits.cpp) and the layer editor
// (ssnewuilayeredit.cpp) share.
#pragma once

#include "llwearabletype.h"

#include <string>
#include <vector>

class LLUUID;

// A bake channel's name as the interface says it ("Upper", "Left arm"), by EBakedTextureIndex; "" none.
const char* ssLayerChannelName(int baked);
// The texture slot whose color params hold a layer's tint (the classic editor's Color/Tint); -1 none (skin, alpha).
S32 ssLayerTintTe(LLWearableType::EType type);
// The worn body: the attachment showing the most bake channels, and the channels the worn attachments show, in bake
// order (names, and when asked their EBakedTextureIndex). Empty when no worn mesh shows a bake.
void ssCollectBody(std::string& name, std::vector<std::string>& reads, std::vector<int>* baked);
// The layer editor (board 45b) opens for a worn skin, tattoo or universal (LLAgentWearables::editWearable asks first);
// false when it does not (the new interface is off, another kind, or the classic editor was asked for by name).
bool ssNewUIOpenLayerEditor(const LLUUID& item);
// The next editWearable goes to the classic editor (the layer editor's "Classic editor" row).
void ssNewUILayerEditorBypassOnce();
