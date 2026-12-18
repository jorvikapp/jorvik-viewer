/** Source-side experience read admission: weak UI ownership, no retry queue. */
#ifndef LL_LLEXPERIENCECONSUMER_H
#define LL_LLEXPERIENCECONSUMER_H

#include "llexperiencecache.h"
#include "llhandle.h"
#include "llnotificationsutil.h"
#include <new>

inline bool llExperienceReadFailed(const LLSD& data)
{
    return data.has(LLCoreHttpUtil::HttpCoroutineAdapter::HTTP_RESULTS)
        && !LLCoreHttpUtil::HttpCoroutineAdapter::getStatusFromLLSD(
            data[LLCoreHttpUtil::HttpCoroutineAdapter::HTTP_RESULTS]);
}

inline void llExperienceReadNotice() noexcept
{
    try
    {
        LL_WARNS("ExperienceCache") << "Experience read failed or refused; notifying" << LL_ENDL;
        LLSD args;
        args["MESSAGE"] = "Experience details are busy or unavailable. Existing model data is unchanged; refresh or reopen to retry.";
        LLNotificationsUtil::add("SystemMessageTip", args);
    }
    catch (const std::bad_alloc&) {}
}

// A read that was not admitted. Unavailable means the region (or grid) has no
// capability for it, or there is nothing to look up: a normal state, logged
// only. Busy / deferred / closed are real local failures and still notify.
inline void llExperienceRefusedNotice(const LLAdmission& admission, const char* what) noexcept
{
    if (admission.accepted()) return;
    try
    {
        LL_WARNS("ExperienceCache") << what << " not admitted (code "
            << static_cast<int>(admission.code()) << ")" << LL_ENDL;
    }
    catch (...) {}
    if (admission.code() != LLAdmission::Code::Unavailable) llExperienceReadNotice();
}

// The cache retains only a weak model/view handle and a member pointer. Opaque
// LLSD/string payload owners must instead use the explicit byte-charge API.
template<class T>
LLAdmission llRequestExperienceRefresh(const LLUUID& id, LLHandle<T> handle, void (T::*resume)())
{
    LLExperienceCache::ExperienceGetFn_t completion;
    try
    {
        completion = [handle, resume](const LLSD& data)
        {
            if (auto* owner = handle.get())
            {
                if (llExperienceReadFailed(data)) llExperienceReadNotice();
                else (owner->*resume)();
            }
        };
    }
    catch (const std::bad_alloc&)
    {
        llExperienceReadNotice();
        return LLAdmission::refused(LLAdmission::Code::AllocationDeferred);
    }
    // Cached invocation is outside the refusal catch: a callback which throws
    // already ran and must not be reported as local non-admission.
    const LLAdmission admission = LLExperienceCache::instance().get(id, completion);
    llExperienceRefusedNotice(admission, "Experience refresh");
    return admission;
}

#endif
