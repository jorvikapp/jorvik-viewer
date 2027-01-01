/**
 * @file jvhoplink.h
 * @brief Reads hop:// links to places on other OpenSim grids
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

#ifndef JV_HOPLINK_H
#define JV_HOPLINK_H

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <string>

// hop://grid.example:8002/Region%20Name/128/128/24, as OpenSimWorld and other
// viewers write it. The simulator resolves such a place when it is asked for the
// region called "grid.example:8002:Region Name", and answers with that same name.
// No viewer types here: scripts/check/test_hop_link.cpp compiles this on its own.
namespace JVHopLink
{
    struct Link
    {
        std::string host;
        int         port = 80;
        std::string region; // empty: the grid's default region
        bool        hasPos = false;
        float       x = 128.f, y = 128.f, z = 0.f;

        std::string lookupName() const
        {
            return host + ":" + std::to_string(port) + (region.empty() ? std::string() : ":" + region);
        }

        std::string url() const
        {
            std::string out = "hop://" + host + ":" + std::to_string(port) + "/";
            for (const char ch : region)
            {
                const unsigned char c = static_cast<unsigned char>(ch);
                if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~')
                {
                    out += ch;
                }
                else
                {
                    char hex[4];
                    std::snprintf(hex, sizeof(hex), "%%%02X", unsigned(c));
                    out += hex;
                }
            }
            if (hasPos && !region.empty())
            {
                out += "/" + std::to_string(int(x)) + "/" + std::to_string(int(y)) + "/" + std::to_string(int(z));
            }
            return out;
        }
    };

    inline bool isHop(const std::string& text)
    {
        static const char prefix[] = "hop://";
        if (text.size() < sizeof(prefix) - 1)
        {
            return false;
        }
        for (size_t i = 0; i < sizeof(prefix) - 1; ++i)
        {
            if (std::tolower(static_cast<unsigned char>(text[i])) != prefix[i])
            {
                return false;
            }
        }
        return true;
    }

    // Links come from web pages: anything odd is refused, not repaired.
    inline bool parse(const std::string& text, Link& out)
    {
        out = Link();
        if (!isHop(text) || text.size() > 1024)
        {
            return false;
        }
        std::string rest = text.substr(6);
        rest = rest.substr(0, rest.find_first_of("?#"));

        const size_t slash = rest.find('/');
        std::string  authority = rest.substr(0, slash);
        std::string  path = slash == std::string::npos ? std::string() : rest.substr(slash + 1);

        const size_t colon = authority.find(':');
        if (colon != std::string::npos)
        {
            const std::string port = authority.substr(colon + 1);
            if (port.empty() || port.size() > 5 || port.find_first_not_of("0123456789") != std::string::npos)
            {
                return false;
            }
            out.port = std::atoi(port.c_str());
            if (out.port < 1 || out.port > 65535)
            {
                return false;
            }
            authority.resize(colon);
        }
        if (authority.empty())
        {
            return false;
        }
        for (const char ch : authority)
        {
            const unsigned char c = static_cast<unsigned char>(ch);
            if (c >= 0x80 || (!std::isalnum(c) && c != '.' && c != '-'))
            {
                return false;
            }
        }
        out.host = authority;

        const size_t name_end = path.find('/');
        const std::string name = path.substr(0, name_end);
        for (size_t i = 0; i < name.size(); ++i)
        {
            if (name[i] == '%' && i + 2 < name.size() && std::isxdigit(static_cast<unsigned char>(name[i + 1]))
                && std::isxdigit(static_cast<unsigned char>(name[i + 2])))
            {
                out.region += static_cast<char>(std::strtol(name.substr(i + 1, 2).c_str(), nullptr, 16));
                i += 2;
            }
            else
            {
                out.region += name[i];
            }
        }
        while (!out.region.empty() && out.region.back() == ' ')
        {
            out.region.pop_back();
        }
        while (!out.region.empty() && out.region.front() == ' ')
        {
            out.region.erase(0, 1);
        }
        if (out.region.size() > 128)
        {
            return false;
        }
        for (const char ch : out.region)
        {
            const unsigned char c = static_cast<unsigned char>(ch);
            if (c < 0x20 || c == 0x7f || c == '<' || c == '>') // < and > would be markup in the question asked
            {
                return false;
            }
        }

        // x/y/z, each optional. OpenSim regions can be up to 8192 m wide; past that is brought back.
        float* const axes[3] = { &out.x, &out.y, &out.z };
        const float  most[3] = { 8191.f, 8191.f, 4096.f };
        size_t       at = name_end;
        for (int i = 0; i < 3 && at != std::string::npos; ++i)
        {
            const size_t      next = path.find('/', at + 1);
            const std::string part = path.substr(at + 1, next == std::string::npos ? next : next - at - 1);
            at = next;
            if (part.empty())
            {
                break;
            }
            const size_t dot = part.find('.');
            if (part.size() > 16 || part.find_first_not_of("0123456789.") != std::string::npos || dot == 0
                || (dot != std::string::npos && part.find('.', dot + 1) != std::string::npos))
            {
                return false;
            }
            const float value = float(std::atoi(part.substr(0, dot).substr(0, 7).c_str()));
            *axes[i]   = value > most[i] ? most[i] : value;
            out.hasPos = true;
        }
        return true;
    }
}

#endif // JV_HOPLINK_H
