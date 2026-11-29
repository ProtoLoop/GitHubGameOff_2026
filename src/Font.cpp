#include "Font.h"

#include "Defer.h"
#include "WebGpu.h"

#include <SDL3_ttf/SDL_ttf.h>

void
Font::TTF_Font_Deleter::operator()(TTF_Font* ptr) const
{
    if(ptr)
    {
        TTF_CloseFont(ptr);
    }
}

void
Font::SDL_IOStream_Deleter::operator()(SDL_IOStream* ptr) const
{
    if(ptr)
    {
        SDL_CloseIO(ptr);
    }
}

Font::Font(const ResourceName& name,
    FontPtr&& font,
    IOStreamPtr&& ioStream,
    std::vector<std::byte>&& fontMem)
    : m_Name(name),
      m_FontMem(std::move(fontMem)),
      m_IOStream(std::move(ioStream)),
      m_Font(std::move(font))
{
    // Ensure TTF is initialized while this Font instance is alive.
    // We assume whomever called us also must have called TTF_Init() beforehand.
    // TTF_Init() can be called multiple times safely, as long as each call is matched with a
    // corresponding TTF_Quit().
    GG_VERIFYB(TTF_Init(), "Failed to initialize TTF: {}", SDL_GetError());
}

Font::~Font()
{
    // Explicitly release resources in reverse order of dependency.
    // The font depends on the IO stream and the backing memory, so it must be released first.
    m_Font.reset();
    m_IOStream.reset();
    m_FontMem.clear();

    // Ensure TTF is properly quit when this Font instance is destroyed.
    TTF_Quit();
}

Font::Font(Font&& other) noexcept
    : m_Name(other.m_Name),
      m_FontMem(std::move(other.m_FontMem)),
      m_IOStream(std::move(other.m_IOStream)),
      m_Font(std::move(other.m_Font))
{
    // Ensure TTF is initialized while this Font instance is alive.
    GG_VERIFYB(TTF_Init(), "Failed to initialize TTF: {}", SDL_GetError());
}

Font&
Font::operator=(Font&& other) noexcept
{
    if (this != &other)
    {
        m_Name = other.m_Name;

        // Make sure to move/release in the right order: font, IO stream, then backing memory.
        m_Font = std::move(other.m_Font);
        m_IOStream = std::move(other.m_IOStream);
        m_FontMem = std::move(other.m_FontMem);
    }
    return *this;
}

Result<wgpu::Texture>
Font::RenderText(WebGpu& webGpu, const std::string_view text, const float pointSize)
{
    constexpr SDL_Color kWhite{ .r = 255, .g = 255, .b = 255, .a = 255 };

    GG_CHECKB(TTF_SetFontSize(m_Font.get(), pointSize),
        "Failed to set font size: {}",
        SDL_GetError());

    SDL_Surface* surface = TTF_RenderText_Blended(m_Font.get(), text.data(), text.length(), kWhite);
    GG_CHECKB(surface, "Failed to render text: {}", SDL_GetError());

    auto cleanup = GG_DEFER
    {
        SDL_DestroySurface(surface);
    };

    const uint32_t width = static_cast<uint32_t>(surface->w);
    const uint32_t height = static_cast<uint32_t>(surface->h);
    const uint32_t rowPitch = static_cast<uint32_t>(surface->pitch);
    const size_t size = static_cast<size_t>(surface->h) * static_cast<size_t>(surface->pitch);
    const std::span<const std::byte> pixels(static_cast<const std::byte*>(surface->pixels), size);

    return webGpu.CreateTexture(width,
        height,
        rowPitch,
        wgpu::TextureFormat::BGRA8Unorm,
        pixels,
        "TextTexture");
}