// Classic's UI sounds in every RmlUi document (the new interface's windows and bars, Photo Studio): one listener per
// document, added as it loads, plays what ssnewuisoundrules.h says a press or click plays, through make_ui_sound, so
// Settings > Sounds' choices apply. Lives for one RmlUi session (ssrmluisession.h): registered after Rml::Initialise,
// deleted at its Rml::Shutdown, after the documents holding the listener are gone.
#pragma once

#include "llui.h"
#include "ssnewuisoundrules.h"

#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Event.h>
#include <RmlUi/Core/EventListener.h>
#include <RmlUi/Core/Plugin.h>

#include <new>
#include <vector>

namespace ssnewui
{
class UiSoundListener final : public Rml::EventListener
{
public:
    void ProcessEvent(Rml::Event& e) override
    {
        if (e.GetParameter<int>("button", 0) != 0) // (the left button: classic's controls sound for it alone)
            return;
        std::vector<ssuisound::Node> chain;
        Rml::Element* doc = e.GetCurrentElement();
        for (Rml::Element* el = e.GetTargetElement(); el && el != doc && chain.size() < 32; el = el->GetParentNode())
        {
            ssuisound::Node n;
            n.tag      = el->GetTagName();
            n.type     = el->GetAttribute<Rml::String>("type", "");
            n.classes  = el->GetClassNames();
            n.handler  = el->HasAttribute("data-event-click") || el->HasAttribute("data-event-mousedown") ||
                         el->HasAttribute("data-event-mouseup") || el->HasAttribute("data-event-dblclick");
            n.disabled = el->HasAttribute("disabled");
            chain.push_back(std::move(n));
        }
        const ssuisound::Sound s = e.GetId() == Rml::EventId::Mousedown ? ssuisound::onPress(chain) : ssuisound::onClick(chain);
        if (s == ssuisound::Sound::Click)
            make_ui_sound("UISndClick");
        else if (s == ssuisound::Sound::Release)
            make_ui_sound("UISndClickRelease");
    }
};

class UiSounds final : public Rml::Plugin
{
public:
    int  GetEventClasses() override { return EVT_BASIC | EVT_DOCUMENT; }
    void OnDocumentLoad(Rml::ElementDocument* document) override
    {
        // (capture: a control's own handler stopping the event never silences it)
        document->AddEventListener(Rml::EventId::Mousedown, &mListener, true);
        document->AddEventListener(Rml::EventId::Click, &mListener, true);
    }
    void OnDocumentUnload(Rml::ElementDocument* document) override
    {
        document->RemoveEventListener(Rml::EventId::Mousedown, &mListener, true);
        document->RemoveEventListener(Rml::EventId::Click, &mListener, true);
    }
    void OnShutdown() override { delete this; } // (unregistered by RmlUi just before)

private:
    UiSoundListener mListener;
};

// Call after Rml::Initialise, before documents load. False when out of memory (the interface is then silent).
inline bool registerUiSounds() noexcept
{
    UiSounds* sounds = new (std::nothrow) UiSounds();
    if (!sounds)
        return false;
    Rml::RegisterPlugin(sounds);
    return true;
}
} // namespace ssnewui
