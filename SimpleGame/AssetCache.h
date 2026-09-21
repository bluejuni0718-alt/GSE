#pragma once

#include <string>
#include <vector>

// Versioned, validated RGBA model caches; independent of the launch directory.
namespace AssetCache
{
    bool Load(const wchar_t* name, unsigned width, unsigned height, std::vector<unsigned char>& pixels);
    bool Save(const wchar_t* name, unsigned width, unsigned height, const std::vector<unsigned char>& pixels);
}
