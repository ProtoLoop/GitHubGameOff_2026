#pragma once

#include "NameTypes.h"

#include <memory>
#include <vector>

struct TTF_Font;
struct SDL_IOStream;

namespace wgpu
{
class Texture;
}

class WebGpu;

/// Represents a loaded font resource. Provides functionality to render text using the font.
class Font
{
public:
    Font() = delete;
    ~Font();
    Font(const Font&) = delete;
    Font& operator=(const Font&) = delete;
    Font(Font&&) noexcept;
    Font& operator=(Font&&) noexcept;

    TTF_Font* GetFont() const { return m_Font.get(); }

    const ResourceName& GetName() const { return m_Name; }

    Result<wgpu::Texture> RenderText(
        WebGpu& webGpu, const std::string_view text, const float pointSize);

private:
    friend class FontLoader;

    struct TTF_Font_Deleter
    {
        void operator()(TTF_Font* ptr) const;
    };

    struct SDL_IOStream_Deleter
    {
        void operator()(SDL_IOStream* ptr) const;
    };

    using FontPtr = std::unique_ptr<TTF_Font, TTF_Font_Deleter>;
    using IOStreamPtr = std::unique_ptr<SDL_IOStream, SDL_IOStream_Deleter>;

    friend class FontLoader;

    Font(const ResourceName& name,
        FontPtr&& font,
        IOStreamPtr&& ioStream,
        std::vector<std::byte>&& fontMem);

    ResourceName m_Name;

    // Backing memory for the font data.
    // Must remain alive as long as the font is in use.
    std::vector<std::byte> m_FontMem;

    // SDL_IOStream used to load the font from memory.
    // Must remain alive as long as the font is in use.
    IOStreamPtr m_IOStream;

    FontPtr m_Font;
};