/**
 * @file jvcurrency.h
 * @brief The name of the money on the grid we are on
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Jorvik Viewer Source Code
 * Copyright (C) 2026, Xuruh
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
 * $/LicenseInfo$
 */

#ifndef JV_CURRENCY_H
#define JV_CURRENCY_H

#include <atomic>
#include <string>

// The viewer's own words say L$. OpenSim grids have money of their own, and say what
// it is called; text() puts that name in. Only ever give it the viewer's own words
// (windows, strings, notification templates), before names, chat or item text go in.
// Header only: the rule tests of the new interface compile without the viewer.
namespace JVCurrency
{
    inline const std::string& linden()
    {
        static const std::string name("L$");
        return name;
    }

    inline std::atomic<const std::string*>& current()
    {
        static std::atomic<const std::string*> name(&linden());
        return name;
    }

    inline const std::string& symbol() { return *current().load(std::memory_order_acquire); }
    inline bool isLinden() { return current().load(std::memory_order_acquire) == &linden(); }

    // A grid's own name for its money, or empty if it cannot be shown: it goes into
    // window text, where brackets and markup would mean something.
    inline std::string cleaned(const std::string& name)
    {
        const size_t begin = name.find_first_not_of(' ');
        if (begin == std::string::npos)
        {
            return std::string();
        }
        const std::string out = name.substr(begin, name.find_last_not_of(' ') - begin + 1);
        if (out.size() > 24)
        {
            return std::string();
        }
        for (const char ch : out)
        {
            const unsigned char c = static_cast<unsigned char>(ch);
            const bool letter = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
            if (!letter && c < 0x80 && c != ' ' && c != '$' && c != '.' && c != '-' && c != '_')
            {
                return std::string();
            }
        }
        return out;
    }

    // Empty or unusable: L$. True when the name changed.
    inline bool set(const std::string& name)
    {
        const std::string wanted = cleaned(name);
        const std::string& now = symbol();
        if (wanted == now || (wanted.empty() && isLinden()))
        {
            return false;
        }
        // The old name is left alone: another thread may still be reading it, and it changes
        // only when the grid does.
        current().store(wanted.empty() || wanted == linden() ? &linden() : new std::string(wanted), std::memory_order_release);
        return true;
    }

    inline bool endsInLetter(const std::string& s)
    {
        const unsigned char c = s.empty() ? 0 : static_cast<unsigned char>(s.back());
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
    }

    // Written against a number: "L$" 100, but "Globits " 100.
    inline std::string prefix() { return endsInLetter(symbol()) ? symbol() + " " : symbol(); }

    inline std::string text(std::string words)
    {
        if (isLinden())
        {
            return words;
        }
        const std::string& name = symbol();
        for (size_t at = words.find("L$"); at != std::string::npos; at = words.find("L$", at))
        {
            if (at > 0 && endsInLetter(words.substr(at - 1, 1)))
            {
                at += 2;
                continue;
            }
            const char next = at + 2 < words.size() ? words[at + 2] : '\0';
            const bool number = (next >= '0' && next <= '9') || next == '[' || next == '{' || next == '*';
            const std::string in = number ? prefix() : name;
            words.replace(at, 2, in);
            at += in.size();
        }
        return words;
    }

    // Words already shown with one name, given another. Only whole names: money called
    // "Rod" leaves "Product" alone.
    inline std::string renamed(std::string words, const std::string& from, const std::string& to)
    {
        const auto letter = [](char ch) { return endsInLetter(std::string(1, ch)); };
        if (from.empty())
        {
            return words;
        }
        for (size_t at = words.find(from); at != std::string::npos; at = words.find(from, at))
        {
            const size_t end = at + from.size();
            const char   next = end < words.size() ? words[end] : '\0';
            if ((at > 0 && letter(words[at - 1]) && letter(from.front())) || (letter(next) && letter(from.back()))
                || (at > 0 && letter(words[at - 1]) && from == linden()))
            {
                at = end;
                continue;
            }
            const bool  number = (next >= '0' && next <= '9') || next == '[' || next == '*';
            std::string in = to;
            if (number && endsInLetter(to))
            {
                in += ' ';
            }
            words.replace(at, from.size(), in);
            at += in.size();
        }
        return words;
    }
}

#endif // JV_CURRENCY_H
