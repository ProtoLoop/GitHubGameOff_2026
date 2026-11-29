#include "FontLoader.h"

#include "Defer.h"
#include "Font.h"

#include <SDL3/SDL_iostream.h>
#include <SDL3_ttf/SDL_ttf.h>

namespace
{

constexpr float kDefaultFontSize = 32.0f;

} // namespace

Result<FontLoader>
FontLoader::Load(const FilePath& path, FileFetcher& fileFetcher)
{
    // Create the resource name from the file path

    const std::string_view stem = path.GetStem();

    GG_TRY(resName, ResourceName::Create(stem));

    auto fetchResult = fileFetcher.Fetch(path);
    GG_CHECK(fetchResult, "Failed to fetch file: {}", path);

    return FontLoader(resName, std::move(*fetchResult));
}

bool
FontLoader::IsPending() const
{
    return m_FetchRequest && m_FetchRequest->IsPending();
}

Result<>
FontLoader::Update()
{
    if(m_FetchRequest && m_FetchRequest->IsPending())
    {
        // auto result = m_FetchRequest->Update();
        // GG_CHECK(result, "Failed to update fetch request");
    }
    return Result<>::Ok;
}

Result<Font>
FontLoader::Take()
{
    GG_CHECKB(!m_Taken, "Font has already been taken");
    GG_CHECKB(!IsPending(), "Font fetch request is still pending");

    m_Taken = true;

    // We call TTF_Init()/Quit() here so we can call TTF functions.
    // We also call TTF_Init() in the Font ctor, and TTF_Quit() in the Font dtor.
    // This should ensure TTF is live as long as there is an instance of Font in use.
    GG_CHECKB(TTF_Init(), "Failed to initialize TTF: {}", SDL_GetError());

    auto cleanup = GG_DEFER
    {
        TTF_Quit();
    };

    // The backing data for the font must outlive the font itself,
    // so we take ownership of that data from the fetch request.
    auto dataResult = m_FetchRequest->TakeData();
    GG_CHECKB(dataResult, "Failed to get fetch data");

    SDL_IOStream* ioStream = SDL_IOFromConstMem(dataResult->data(), dataResult->size());
    GG_CHECKB(ioStream, "Failed to create SDL_IOStream from memory: {}", SDL_GetError());

    // The IO stream must also outlive the font, so we wrap it in a unique_ptr.
    Font::IOStreamPtr ioStreamPtr(ioStream);

    TTF_Font* font = TTF_OpenFontIO(ioStream,
        /*closeio=*/false,
        /*ptsize=*/kDefaultFontSize);
    GG_CHECKB(font, "Failed to load font: {}", SDL_GetError());

    return Font(m_Name, Font::FontPtr(font), std::move(ioStreamPtr), std::move(*dataResult));
}