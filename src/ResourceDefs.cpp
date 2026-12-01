#include "ResourceDefs.h"

#include <algorithm>

Result<const SpriteFrameSequenceDef&>
LevelDef::GetSpriteFrameSequenceDef(const ResourceName& name) const
{
    auto it = std::ranges::find(SpriteSeqDefs, name, &SpriteFrameSequenceDef::Name);

    GG_CHECKB(it != SpriteSeqDefs.end(), "SpriteFrameSequenceDef not found: {}", name);
    return *it;
}

Result<const SpriteDef&>
LevelDef::GetSpriteDef(const ResourceName& name) const
{
    auto it = std::ranges::find(SpriteDefs, name, &SpriteDef::Name);

    GG_CHECKB(it != SpriteDefs.end(), "SpriteDef not found: {}", name);
    return *it;
}

Result<const PropTypeDef&>
LevelDef::GetPropTypeDef(const ResourceName& name) const
{
    auto it = std::ranges::find(PropTypeDefs, name, &PropTypeDef::Name);

    GG_CHECKB(it != PropTypeDefs.end(), "PropTypeDef not found: {}", name);
    return *it;
}

Result<const ActorTypeDef&>
LevelDef::GetActorTypeDef(const ResourceName& name) const
{
    auto it = std::ranges::find(ActorTypeDefs, name, &ActorTypeDef::Name);

    GG_CHECKB(it != ActorTypeDefs.end(), "ActorTypeDef not found: {}", name);
    return *it;
}

Result<const PropInstanceDef&>
LevelDef::GetPropInstanceDef(const ResourceName& name) const
{
    auto it = std::ranges::find(PropInstDefs, name, &PropInstanceDef::TypeName);

    GG_CHECKB(it != PropInstDefs.end(), "PropInstanceDef not found: {}", name);
    return *it;
}

Result<const ActorInstanceDef&>
LevelDef::GetActorInstanceDef(const ResourceName& name) const
{
    auto it = std::ranges::find(ActorInstDefs, name, &ActorInstanceDef::TypeName);

    GG_CHECKB(it != ActorInstDefs.end(), "ActorInstanceDef not found: {}", name);
    return *it;
}