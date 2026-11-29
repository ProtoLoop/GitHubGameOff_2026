#pragma once

#include "FileFetcher.h"
#include "Result.h"

class Font;
struct FontDef;

/// Loads a font resource.
class FontLoader
{
public:
    FontLoader() = delete;
    ~FontLoader() = default;
    FontLoader(const FontLoader&) = delete;
    FontLoader& operator=(const FontLoader&) = delete;
    FontLoader(FontLoader&&) = default;
    FontLoader& operator=(FontLoader&&) = default;

    static Result<FontLoader> Load(const FontDef& fontDef, FileFetcher& fileFetcher);

    bool IsPending() const;

    Result<> Update();

    Result<Font> Take();

private:
    FontLoader(const ResourceName& name, FetchRequestPtr fetchRequest)
        : m_Name(name),
          m_FetchRequest(std::move(fetchRequest))
    {
    }

    ResourceName m_Name;
    FetchRequestPtr m_FetchRequest;

    bool m_Taken{ false };
};