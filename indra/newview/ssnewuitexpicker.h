// #703 The texture and material picker in the new interface (proposal 32, boards 38 and 38b): the viewer side's door.
// The Edit window asks for it with what the slot is, what its faces have and how to send, preview and put back a choice
// (the face model's calls, SLFaceEdit); Profile (its photos) and About this place (the parcel's picture and media
// texture) ask for a picture, set through their own `choose` on Choose. The picker never touches what asked itself.
// Behind the same flag as the Edit window (the routing table's "texpicker" row); while it is off the caller opens
// classic's picker as before.
#pragma once

#include "ssnewuitexpickerrules.h"

#include "lluuid.h"

#include <functional>
#include <string>

struct SSTexPickRequest
{
    sstexpick::Slot slot = sstexpick::Slot::Diffuse;
    std::string     owner;               // the asking window's key: the picker closes with it, opens beside it
    std::string     title;               // the header's title ("" the slot's: sstexpick::slotTitle)
    std::string     subject;             // where it goes ("Headboard, faces 2, 4"): the header's status
    LLUUID          current;             // what the faces have (a texture's or a material's asset)
    bool            currentSame = true;  // the faces agree
    bool            allBaked    = false; // every face carries a Bake channel (IMG_USE_BAKED_*): it opens on Bake
    bool            attachment  = false; // worn: only items you can copy and transfer (sstexpick::needsCopyTransfer)
    LLUUID          defaultId, blankId, transparentId; // what Now's buttons put on (None: nothing)
    // A choice shown on the faces before Choose (Preview on the faces), and the faces put back as they were (Cancel);
    // none for a picture.
    std::function<void(const LLUUID& asset, const LLUUID& item)> preview;
    std::function<void()>                                        revert;
    // Choose: the choice sent for good (`item` an inventory item when it came from one, else null).
    std::function<void(const LLUUID& asset, const LLUUID& item)> choose;
    // What it was asked for still holds (else the picker goes without touching it).
    std::function<bool()> valid;
    // The picker's window could not open: classic's picker for the same slot instead.
    std::function<void()> fallback;
    // The asking slot is outlined while the picker is open for it (true), and not after (false).
    std::function<void(bool)> asking;
};

// The native picker can open now (the new interface's windows run and the routing table lets it).
bool ssNewUITexPickerOn();
// Opens the picker for `request` (one picker: a new request replaces the one open, which puts its faces back first).
// False when it cannot open: the caller opens classic's picker.
bool ssNewUIOpenTexPicker(SSTexPickRequest request);
// The window `owner` closes: the picker it asked for goes too, putting the faces back when it previewed something.
void ssNewUICloseTexPicker(const std::string& owner);
