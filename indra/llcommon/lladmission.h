/** Local operation admission. Refusal never means a server request failed. */
#ifndef LL_LLADMISSION_H
#define LL_LLADMISSION_H

#include "lluuid.h"

class [[nodiscard]] LLAdmission
{
public:
    enum class Code
    {
        Accepted,
        Busy,
        AllocationDeferred,
        Closed,
        TooLarge,
        Unavailable,
        Unsupported
    };

    static LLAdmission admitted(const LLUUID& id = LLUUID::null)
    {
        return LLAdmission(Code::Accepted, id);
    }
    static LLAdmission refused(Code code) { return LLAdmission(code, LLUUID::null); }
    bool accepted() const noexcept { return mCode == Code::Accepted; }
    bool retryLater() const noexcept
    {
        return mCode == Code::Busy || mCode == Code::AllocationDeferred;
    }
    Code code() const noexcept { return mCode; }
    const LLUUID& id() const noexcept { return mId; }

private:
    LLAdmission(Code code, const LLUUID& id) : mCode(code), mId(id) {}
    Code mCode;
    LLUUID mId;
};

// Short code name for logs.
inline const char* lladmission_code_name(LLAdmission::Code code) noexcept
{
    switch (code)
    {
    case LLAdmission::Code::Accepted: return "accepted";
    case LLAdmission::Code::Busy: return "busy";
    case LLAdmission::Code::AllocationDeferred: return "allocation-deferred";
    case LLAdmission::Code::Closed: return "closed";
    case LLAdmission::Code::TooLarge: return "too-large";
    case LLAdmission::Code::Unavailable: return "unavailable";
    case LLAdmission::Code::Unsupported: return "unsupported";
    }
    return "unknown";
}

// One plain sentence for users: why an operation was not started.
inline const char* lladmission_refusal_reason(LLAdmission::Code code) noexcept
{
    switch (code)
    {
    case LLAdmission::Code::Accepted: return "";
    case LLAdmission::Code::Busy: return "Slipstream is still busy with earlier inventory changes.";
    case LLAdmission::Code::AllocationDeferred: return "Slipstream is short of memory for inventory work right now.";
    case LLAdmission::Code::Closed: return "You are logging out or disconnecting.";
    case LLAdmission::Code::TooLarge: return "The change is larger than Slipstream can do in one step.";
    case LLAdmission::Code::Unavailable:
        return "The inventory service, or an item the change needs, is not available right now.";
    case LLAdmission::Code::Unsupported: return "This change cannot be made to these items.";
    }
    return "";
}

#endif
