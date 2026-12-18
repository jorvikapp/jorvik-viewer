// Host-check stand-in for indra/llcommon/fsyspath.h (which needs boost): a std::filesystem::path
// built from a UTF-8 std::string. Enough for the viewer importer core fixture (viewer_import_keys.py).
#pragma once

#include <filesystem>
#include <string>
#include <string_view>

class fsyspath : public std::filesystem::path
{
    using super = std::filesystem::path;

public:
    fsyspath() {}
    fsyspath(std::string_view p) : super(std::u8string(p.begin(), p.end())) {}
    fsyspath(const std::string& p) : fsyspath(std::string_view(p)) {}
    fsyspath(const char* p) : fsyspath(std::string_view(p)) {}
    fsyspath(const super& p) : super(p) {}

    std::string string() const
    {
        const auto u = u8string();
        return std::string(u.begin(), u.end());
    }
    operator std::string() const { return string(); }
};
