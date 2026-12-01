#include "LevelLoader.h"

#include "AudioClipLoader.h"
#include "Font.h"
#include "FontLoader.h"
#include "Level.h"
#include "Prop.h"
#include "Renderer.h"
#include "ResourceDefs.h"
#include "Sprite.h"

namespace
{
Result<>
CheckForDuplicateSequenceNames(const std::span<const SpriteFrameSequenceDef>& spriteSeqDefs)
{
    std::span span2 = spriteSeqDefs;

    for(const SpriteFrameSequenceDef& def : spriteSeqDefs)
    {
        span2 = span2.subspan(1);

        const auto it = std::ranges::find(span2, def.Name, &SpriteFrameSequenceDef::Name);
        GG_CHECKB(it == span2.end(), "Duplicate sprite sequence name: {}", def.Name);
    }
    return Result<>::Ok;
}

Result<>
CheckForDuplicateSpriteNames(const std::span<const SpriteDef>& spriteDefs)
{
    std::span span2 = spriteDefs;

    for(const SpriteDef& def : spriteDefs)
    {
        span2 = span2.subspan(1);

        const auto it = std::ranges::find(span2, def.Name, &SpriteDef::Name);
        GG_CHECKB(it == span2.end(), "Duplicate sprite name: {}", def.Name);
    }
    return Result<>::Ok;
}

Result<>
CheckForDuplicateAudioClipNames(const std::span<const AudioClipDef>& audioClipDefs)
{
    std::span span2 = audioClipDefs;

    for(const AudioClipDef& def : audioClipDefs)
    {
        span2 = span2.subspan(1);

        const auto itName = std::ranges::find(span2, def.Name, &AudioClipDef::Name);
        GG_CHECKB(itName == span2.end(), "Duplicate audio clip name: {}", def.Name);

        const auto itPath = std::ranges::find(span2, def.FilePath, &AudioClipDef::FilePath);
        GG_CHECKB(itPath == span2.end(), "Duplicate audio clip path: {}", def.FilePath);
    }
    return Result<>::Ok;
}

Result<>
CheckForDuplicatePropTypeNames(const std::span<const PropTypeDef>& propTypeDefs)
{
    std::span span2 = propTypeDefs;

    for(const PropTypeDef& def : propTypeDefs)
    {
        span2 = span2.subspan(1);

        const auto it = std::ranges::find(span2, def.Name, &PropTypeDef::Name);
        GG_CHECKB(it == span2.end(), "Duplicate prop type name: {}", def.Name);
    }
    return Result<>::Ok;
}

Result<>
CheckForDuplicateActorTypeNames(const std::span<const ActorTypeDef>& actorTypeDefs)
{
    std::span span2 = actorTypeDefs;

    for(const ActorTypeDef& def : actorTypeDefs)
    {
        span2 = span2.subspan(1);

        const auto it = std::ranges::find(span2, def.Name, &ActorTypeDef::Name);
        GG_CHECKB(it == span2.end(), "Duplicate actor type name: {}", def.Name);
    }
    return Result<>::Ok;
}

Result<>
ValidateScale(const std::span<const PropTypeDef>& propTypeDefs)
{
    for(const PropTypeDef& def : propTypeDefs)
    {
        GG_CHECKB(std::isfinite(def.Scale) && def.Scale > 0,
            "Invalid scale for prop type: {}",
            def.Name);
    }
    return Result<>::Ok;
}

Result<>
ValidateScale(const std::span<const ActorTypeDef>& actorTypeDefs)
{
    for(const ActorTypeDef& def : actorTypeDefs)
    {
        GG_CHECKB(std::isfinite(def.Scale) && def.Scale > 0,
            "Invalid scale for actor type: {}",
            def.Name);
    }
    return Result<>::Ok;
}

Result<>
ValidateScale(const std::span<const PropInstanceDef>& propInstDefs)
{
    for(const PropInstanceDef& def : propInstDefs)
    {
        GG_CHECKB(!def.OptScale.has_value() || (std::isfinite(*def.OptScale) && *def.OptScale > 0),
            "Invalid scale for prop instance: {}",
            def.TypeName);
    }
    return Result<>::Ok;
}

Result<>
ValidateScale(const std::span<const ActorInstanceDef>& actorInstDefs)
{
    for(const ActorInstanceDef& def : actorInstDefs)
    {
        GG_CHECKB(!def.OptScale.has_value() || (std::isfinite(*def.OptScale) && *def.OptScale > 0),
            "Invalid scale for actor instance: {}",
            def.TypeName);
    }
    return Result<>::Ok;
}

/// Prunes the list of sprite defs down to those actually used in the level by
/// props/actors.
Result<BoundedVector<SpriteDef>>
PruneSpriteDefs(const LevelDef& levelDef)
{
    BoundedVector<SpriteDef> pruned(levelDef.SpriteDefs.size());

    for(const PropInstanceDef& propInstDef : levelDef.PropInstDefs)
    {
        // Fetch the prop type defintion.

        const auto propTypeDefResult = levelDef.GetPropTypeDef(propInstDef.TypeName);
        GG_CHECK(propTypeDefResult, "Failed to get prop type definition for {}", propInstDef.TypeName);

        // Fetch the sprite definition associated with the prop type.

        const auto spriteDefResult = levelDef.GetSpriteDef(propTypeDefResult->SpriteName);
        GG_CHECK(spriteDefResult,
            "Failed to get sprite definition for {}",
            propTypeDefResult->SpriteName);

        const bool have =
            std::ranges::contains(pruned, propTypeDefResult->SpriteName, &SpriteDef::Name);
        if(!have)
        {
            pruned.push_back(*spriteDefResult);
        }
    }

    for(const ActorInstanceDef& actorInstDef : levelDef.ActorInstDefs)
    {
        // Fetch the actor type defintion.

        const auto actorTypeDefResult = levelDef.GetActorTypeDef(actorInstDef.TypeName);
        GG_CHECK(actorTypeDefResult, "Failed to get actor type definition for {}", actorInstDef.TypeName);

        // Fetch the sprite definition associated with the actor type.

        const auto spriteDefResult = levelDef.GetSpriteDef(actorTypeDefResult->SpriteName);
        GG_CHECK(spriteDefResult,
            "Failed to get sprite definition for {}",
            actorTypeDefResult->SpriteName);

        const bool have =
            std::ranges::contains(pruned, actorTypeDefResult->SpriteName, &SpriteDef::Name);
        if(!have)
        {
            pruned.push_back(*spriteDefResult);
        }
    }

    return pruned;
}

/// Prunes the list of sprite frame sequences down to those actually used in the level by
/// props/actors.
Result<BoundedVector<SpriteFrameSequenceDef>>
PruneSpriteSequences(const LevelDef& levelDef, const std::span<const SpriteDef> spriteDefs)
{
    BoundedVector<SpriteFrameSequenceDef> pruned(levelDef.SpriteSeqDefs.size());

    for(const SpriteDef& spriteDef : spriteDefs)
    {
        for(const ResourceName& seqName : spriteDef.SequenceNames)
        {
            const auto itSeqDef =
                std::ranges::find(levelDef.SpriteSeqDefs, seqName, &SpriteFrameSequenceDef::Name);
            GG_CHECK(itSeqDef != levelDef.SpriteSeqDefs.end(),
                "Missing sprite sequence: {}",
                seqName);

            const bool have = std::ranges::contains(pruned, seqName, &SpriteFrameSequenceDef::Name);
            if(!have)
            {
                pruned.push_back(*itSeqDef);
            }
        }
    }

    return pruned;
}
} // namespace
LevelLoader::LevelLoader(CellMapLoader&& cellMapLoader,
    SpriteSequenceLoader&& spriteSeqLoader,
    BoundedVector<AudioClipLoader>&& audioClipLoaders,
    BoundedVector<FontLoader>&& fontLoaders,
    BoundedVector<SpriteDef>&& spriteDefs)
    : m_CellMapLoader(std::move(cellMapLoader)),
      m_SpriteSeqLoader(std::move(spriteSeqLoader)),
      m_AudioClipLoaders(std::move(audioClipLoaders)),
      m_FontLoaders(std::move(fontLoaders)),
      m_SpriteDefs(std::move(spriteDefs))
{
}

LevelLoader::~LevelLoader() = default;
LevelLoader::LevelLoader(LevelLoader&&) noexcept = default;
LevelLoader& LevelLoader::operator=(LevelLoader&&) noexcept = default;

Result<LevelLoader>
LevelLoader::Load(
    const LevelDef& levelDef, FileFetcher& fileFetcher, Renderer& renderer, AudioPlayer& player)
{
    // Check for duplicate sprite frame sequence names.

    GG_CHECK(CheckForDuplicateSequenceNames(levelDef.SpriteSeqDefs));
    GG_CHECK(CheckForDuplicateSpriteNames(levelDef.SpriteDefs));
    GG_CHECK(CheckForDuplicatePropTypeNames(levelDef.PropTypeDefs));
    GG_CHECK(CheckForDuplicateActorTypeNames(levelDef.ActorTypeDefs));
    GG_CHECK(CheckForDuplicateAudioClipNames(levelDef.AudioClipDefs));

    GG_CHECK(ValidateScale(levelDef.PropTypeDefs));
    GG_CHECK(ValidateScale(levelDef.ActorTypeDefs));
    GG_CHECK(ValidateScale(levelDef.PropInstDefs));
    GG_CHECK(ValidateScale(levelDef.ActorInstDefs));

    // Prune the sprite definitions to those that are actually used by actors/props.

    auto prunedSpriteDefsResult = PruneSpriteDefs(levelDef);
    GG_CHECK(prunedSpriteDefsResult, "Failed to prune sprite definitions");

    // Prune sprite sequences to those actually used by the pruned sprite definitions.

    auto prunedSeqDefsResult = PruneSpriteSequences(levelDef, *prunedSpriteDefsResult);
    GG_CHECK(prunedSeqDefsResult, "Failed to prune sprite sequences");

    auto spriteSeqLoadResult =
        SpriteSequenceLoader::Load(*prunedSeqDefsResult, fileFetcher, renderer);
    GG_CHECK(spriteSeqLoadResult, "Failed to load sprites");

    // Load the cell map

    auto cellResult = CellMapLoader::Load(levelDef.CellMapDef, renderer, fileFetcher);
    GG_CHECK(cellResult, "Failed to load cell map");

    // Load the audio clips.
    BoundedVector<AudioClipLoader> audioClipLoaders(levelDef.AudioClipDefs.size());

    for(const AudioClipDef& audioClipDef : levelDef.AudioClipDefs)
    {
        auto audioClipLoadResult = AudioClipLoader::Load(audioClipDef, fileFetcher, player);
        GG_CHECK(audioClipLoadResult, "Failed to load audio clip");
        audioClipLoaders.push_back(std::move(*audioClipLoadResult));
    }

    // Load the fonts.
    BoundedVector<FontLoader> fontLoaders(levelDef.FontDefs.size());

    for(const FontDef& fontDef : levelDef.FontDefs)
    {
        auto fontLoadResult = FontLoader::Load(fontDef, fileFetcher);
        GG_CHECK(fontLoadResult, "Failed to load font");
        fontLoaders.push_back(std::move(*fontLoadResult));
    }

    return LevelLoader(std::move(*cellResult),
        std::move(*spriteSeqLoadResult),
        std::move(audioClipLoaders),
        std::move(fontLoaders),
        std::move(*prunedSpriteDefsResult));
}

bool
LevelLoader::IsPending() const
{
    if(m_CellMapLoader.IsPending() || m_SpriteSeqLoader.IsPending())
    {
        return true;
    }

    for(const AudioClipLoader& audioClipLoader : m_AudioClipLoaders)
    {
        if(audioClipLoader.IsPending())
        {
            return true;
        }
    }

    for(const FontLoader& fontLoader : m_FontLoaders)
    {
        if(fontLoader.IsPending())
        {
            return true;
        }
    }

    return false;
}

Result<>
LevelLoader::Update()
{
    if(m_CellMapLoader.IsPending())
    {
        GG_CHECK(m_CellMapLoader.Update(), "Failed to update cell map loader");
    }

    if(m_SpriteSeqLoader.IsPending())
    {
        GG_CHECK(m_SpriteSeqLoader.Update(), "Failed to update sprite loader");
    }

    for(AudioClipLoader& audioClipLoader : m_AudioClipLoaders)
    {
        if(audioClipLoader.IsPending())
        {
            GG_CHECK(audioClipLoader.Update(), "Failed to update audio clip loader");
        }
    }

    return Result<>::Ok;
}

Result<Level>
LevelLoader::Take()
{
    GG_CHECKB(!IsPending(), "Level is still loading");
    GG_CHECKB(!m_Taken, "Level has already been taken");
    m_Taken = true;

    auto spriteSeqsResult = m_SpriteSeqLoader.Take();
    GG_CHECK(spriteSeqsResult, "Failed to load sprite sequeneces");

    auto spritesResult = BuildSprites(*spriteSeqsResult);
    GG_CHECK(spritesResult, "Failed to build sprites");

    auto cellMapResult = m_CellMapLoader.Take();
    GG_CHECK(cellMapResult, "Failed to load cell map");

    auto audioClipsResult = BuildAudioClips();
    GG_CHECK(audioClipsResult, "Failed to build audio clips");

    auto fontsResult = BuildFonts();
    GG_CHECK(fontsResult, "Failed to build fonts");

    return Level(std::move(*cellMapResult),
        std::move(*spriteSeqsResult),
        std::move(*spritesResult),
        std::move(*audioClipsResult),
        std::move(*fontsResult));
}

// private:

Result<BoundedVector<Sprite>>
LevelLoader::BuildSprites(const std::span<const SpriteFrameSequence> spriteFrameSeqs) const
{
    BoundedVector<Sprite> sprites(m_SpriteDefs.size());

    for(const SpriteDef& spriteDef : m_SpriteDefs)
    {
        // Build the array of sprite frame sequences for this sprite.
        BoundedVector<const SpriteFrameSequence*> spriteSeqs(spriteDef.SequenceNames.size());

        // Find the sprite frame sequences for this sprite.
        for(const ResourceName& seqName : spriteDef.SequenceNames)
        {
            const SpriteFrameSequence* foundSeq = nullptr;
            for(const SpriteFrameSequence& seq : spriteFrameSeqs)
            {
                if(seq.GetName() == seqName)
                {
                    foundSeq = &seq;
                    break;
                }
            }
            GG_CHECKB(foundSeq, "Sprite sequence not found: {}", seqName);
            spriteSeqs.push_back(foundSeq);
        }

        GG_CHECKB(!spriteSeqs.empty(), "No sprite sequences found for sprite: {}", spriteDef.Name);

        Sprite sprite(spriteDef.Name, std::move(spriteSeqs));
        sprites.push_back(std::move(sprite));
    }
    return sprites;
}

Result<BoundedVector<AudioClip>>
LevelLoader::BuildAudioClips()
{
    BoundedVector<AudioClip> audioClips(m_AudioClipLoaders.size());

    for(AudioClipLoader& audioClipLoader : m_AudioClipLoaders)
    {
        auto audioClipResult = audioClipLoader.Take();
        GG_CHECK(audioClipResult, "Failed to load audio clip");
        audioClips.push_back(std::move(*audioClipResult));
    }

    return audioClips;
}

Result<BoundedVector<Font>>
LevelLoader::BuildFonts()
{
    BoundedVector<Font> fonts(m_FontLoaders.size());

    for(FontLoader& fontLoader : m_FontLoaders)
    {
        auto fontResult = fontLoader.Take();
        GG_CHECK(fontResult, "Failed to load font");
        fonts.push_back(std::move(*fontResult));
    }

    return fonts;
}