#pragma once

#include "CellMap.h"
#include "Sprite.h"
#include "SpriteSequenceLoader.h"

#include <memory>

class Level;
class Prop;
class AudioPlayer;
class AudioClipLoader;
class AudioClip;
class Font;
class FontLoader;
struct LevelDef;
struct SpriteDef;

class LevelLoader
{
public:
    LevelLoader() = delete;
    ~LevelLoader();
    LevelLoader(const LevelLoader&) = delete;
    LevelLoader& operator=(const LevelLoader&) = delete;
    LevelLoader(LevelLoader&&) noexcept;
    LevelLoader& operator=(LevelLoader&&) noexcept;

    static Result<LevelLoader> Load(const LevelDef& levelDef,
        FileFetcher& fileFetcher,
        Renderer& renderer,
        WebGpu& webGpu,
        AudioPlayer& player);

    bool IsPending() const;

    Result<> Update();

    Result<std::unique_ptr<Level>> Take();

private:
    LevelLoader(CellMapLoader&& cellMapLoader,
        SpriteSequenceLoader&& spriteSeqLoader,
        BoundedVector<AudioClipLoader>&& audioClipLoaders,
        BoundedVector<FontLoader>&& fontLoaders,
        BoundedVector<SpriteDef>&& spriteDefs);

    Result<BoundedVector<Sprite>> BuildSprites(
        const std::span<const SpriteFrameSequence> spriteFrameSeqs) const;

    Result<BoundedVector<AudioClip>> BuildAudioClips();
    Result<BoundedVector<Font>> BuildFonts();

    CellMapLoader m_CellMapLoader;
    SpriteSequenceLoader m_SpriteSeqLoader;
    BoundedVector<AudioClipLoader> m_AudioClipLoaders;
    BoundedVector<FontLoader> m_FontLoaders;
    BoundedVector<SpriteDef> m_SpriteDefs;

    bool m_Taken{ false };
};