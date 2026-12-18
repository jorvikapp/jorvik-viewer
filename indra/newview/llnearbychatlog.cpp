// #703 Nearby chat as a model (see llnearbychatlog.h).
#include "llviewerprecompiledheaders.h"
#include "llnearbychatlog.h"

LLNearbyChatLog& LLNearbyChatLog::instance()
{
    static LLNearbyChatLog log;
    return log;
}

void LLNearbyChatLog::add(const std::string& from, const LLUUID& fromID, const std::string& text,
                          const std::string& time, int source, int type)
{
    add(from, fromID, text, time, source, type, Presentation{});
}

void LLNearbyChatLog::add(const std::string& from, const LLUUID& fromID, const std::string& text,
                          const std::string& time, int source, int type, const Presentation& presentation)
{
    // Fully construct before changing the lines or notifying either view.
    Line next;
    next.from = from; next.fromID = fromID; next.text = text; next.time = time;
    next.source = source; next.type = type; next.presentation = presentation;
    mLines.push_back(std::move(next));
    if (mLines.size() > kCapacity) mLines.pop_front();
    ++mRevision;
    mChanged();
}
