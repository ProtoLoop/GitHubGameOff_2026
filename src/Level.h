#pragma once

#include "CellMap.h"
#include "Sprite.h"

#include <string_view>

class AudioClip;
class Font;

/// Owns resources for the level.
class Level
{
public:
    Level() = delete;
    ~Level();
    Level(const Level&) = delete;
    Level& operator=(const Level&) = delete;
    Level(Level&&) noexcept;
    Level& operator=(Level&&) noexcept;

    const CellMap& GetCellMap() const;

    Result<const Sprite&> GetSprite(const std::string_view name) const;

    Result<Sprite::Instance> CreateSpriteInstance(const std::string_view name) const;

    Result<const AudioClip&> GetAudioClip(const std::string_view name) const;

    Result<const Font&> GetFont(const std::string_view name) const;

private:
    friend class LevelLoader;

    Level(CellMap&& cellMap,
        BoundedVector<SpriteFrameSequence>&& spriteSeqs,
        BoundedVector<Sprite>&& sprites,
        BoundedVector<AudioClip>&& audioClips,
        BoundedVector<Font>&& fonts);

    CellMap m_CellMap;
    BoundedVector<SpriteFrameSequence> m_SpriteSeqs;
    BoundedVector<Sprite> m_Sprites;
    BoundedVector<AudioClip> m_AudioClips;
    BoundedVector<Font> m_Fonts;
};
