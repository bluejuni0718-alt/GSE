#include "stdafx.h"
#include "AssetCache.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <fstream>
#include <cstdint>
#include <cstring>

namespace
{
    constexpr uint32_t CacheVersion = 1;

    struct Header
    {
        char magic[8];
        uint32_t version, width, height, checksum;
    };

    std::wstring CachePath(const wchar_t* name)
    {
        wchar_t local[32768] = {};
        DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", local, 32768);

        if (!length || length >= 32768)
            return {};

        std::wstring folder = std::wstring(local) + L"\\Sangeuneul";
        CreateDirectoryW(folder.c_str(), nullptr);
        folder += L"\\ModelCache";
        CreateDirectoryW(folder.c_str(), nullptr);

        return folder + L"\\" + name;
    }

    uint32_t Checksum(const std::vector<unsigned char>& pixels)
    {
        uint32_t hash = 2166136261u;

        for (unsigned char value : pixels)
            hash = (hash ^ value) * 16777619u;

        return hash;
    }
}

bool AssetCache::Load(const wchar_t* name,
                      unsigned width,
                      unsigned height,
                      std::vector<unsigned char>& pixels)
{
    std::wstring path = CachePath(name);

    if (path.empty() || width > 4096 || height > 4096)
        return false;

    std::ifstream input(path.c_str(), std::ios::binary);
    Header header = {};
    input.read(reinterpret_cast<char*>(&header), sizeof(header));

    if (!input || std::memcmp(header.magic, "SGMODEL1", 8) != 0 || header.version != CacheVersion ||
        header.width != width || header.height != height)
        return false;

    std::vector<unsigned char> loaded(size_t(width) * height * 4);
    input.read(reinterpret_cast<char*>(loaded.data()), static_cast<std::streamsize>(loaded.size()));

    if (!input || input.peek() != std::char_traits<char>::eof() || Checksum(loaded) != header.checksum)
        return false;

    pixels.swap(loaded);
    return true;
}

bool AssetCache::Save(const wchar_t* name,
                      unsigned width,
                      unsigned height,
                      const std::vector<unsigned char>& pixels)
{
    std::wstring path = CachePath(name);

    if (path.empty() || pixels.size() != size_t(width) * height * 4)
        return false;

    Header header = {{'S', 'G', 'M', 'O', 'D', 'E', 'L', '1'}, CacheVersion, width, height, Checksum(pixels)};
    std::wstring temporary = path + L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";

    {
        std::ofstream output(temporary.c_str(), std::ios::binary | std::ios::trunc);
        output.write(reinterpret_cast<const char*>(&header), sizeof(header));
        output.write(reinterpret_cast<const char*>(pixels.data()),
                     static_cast<std::streamsize>(pixels.size()));
        output.flush();

        if (!output)
            return false;
    }

    return MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) !=
           0;
}
