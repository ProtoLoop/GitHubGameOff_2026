#include "Caretaker.h"

#include "Actors/Tombstone.h"
#include "AudioPlayer.h"
#include "Game.h"
#include "Input.h"
#include "Renderer.h"

#include <iterator>
#include <string_view>

namespace
{
constexpr float kTurnsPerSec = 1;
constexpr float kMoveSpeed = 2.5f;
constexpr float kAnimPeriod_Run = 0.66f;
constexpr float kAnimPeriod_Idle = 2.0f;

// Offset to align the sprite with the isometric view.
const Angle kIsoAngleOffset(0.125f);

constexpr const std::string_view kSpriteName_Idle{ "Caretaker_Idle" };
constexpr const std::string_view kSpriteName_Run{ "Caretaker_Run" };
constexpr const std::string_view kSpriteName_FirePillar{ "fire_pillar" };

constexpr const std::string_view kAudioClipName_LostSoulCollect{ "LostSoulCollect" };
constexpr const std::string_view kAudioClipName_LostSoulDropoff{ "LostSoulDropoff" };

constexpr const std::string_view kAudioClipName_Footsteps[] //
    {
        "Footstep1",
        "Footstep2",
        "Footstep3",
        "Footstep4",
        "Footstep5",
        "Footstep6",
    };

constexpr AudioPlayer::PlayParams kAudioPlayParams //
    {
        .Gain = 0.5f,
    };

} // namespace

Caretaker::Caretaker(const Sprites& sprites, const AudioClips& audioClips)
    : m_Sprites(sprites),
      m_AudioClips(audioClips),
      m_CurSprite(m_Sprites.Idle),
      m_CurSpritePeriod(kAnimPeriod_Idle)
{
}

Result<Caretaker>
Caretaker::Create(Game& game)
{
    const Level& level = game.GetLevel();

    GG_TRY(idleSprite,
        level.CreateSpriteInstance(kSpriteName_Idle),
        "Failed to create sprite anim instance for {}",
        kSpriteName_Idle);

    GG_TRY(runSprite,
        level.CreateSpriteInstance(kSpriteName_Run),
        "Failed to create sprite anim instance for {}",
        kSpriteName_Run);

    GG_TRY(firePillarSprite,
        level.CreateSpriteInstance(kSpriteName_FirePillar),
        "Failed to create sprite anim instance for {}",
        kSpriteName_FirePillar);

    GG_TRY(clipLostSoulCollect,
        level.GetAudioClip(kAudioClipName_LostSoulCollect),
        "Failed to load audio clip: {}",
        kAudioClipName_LostSoulCollect);

    GG_TRY(clipLostSoulDropoff,
        level.GetAudioClip(kAudioClipName_LostSoulDropoff),
        "Failed to load audio clip: {}",
        kAudioClipName_LostSoulDropoff);

    AudioClips audioClips //
        {
            .LostSoulCollect = &clipLostSoulCollect,
            .LostSoulDropoff = &clipLostSoulDropoff,
        };

    static_assert(std::size(kAudioClipName_Footsteps) == std::size(audioClips.Footsteps));

    for(size_t i = 0; i < Caretaker::kFootstepAudioClipCount; ++i)
    {
        GG_TRY(clipFootstep,
            level.GetAudioClip(kAudioClipName_Footsteps[i]),
            "Failed to load audio clip: {}",
            kAudioClipName_Footsteps[i]);
        audioClips.Footsteps[i] = &clipFootstep;
    }

    const Sprites sprites{ .Idle = idleSprite, .Run = runSprite, .FirePillar = firePillarSprite };

    return Caretaker(sprites, audioClips);
}

Result<>
Caretaker::Tick(const float deltaTime, Game& game)
{
    const Input& input = game.GetInput();

    float value{};
    if(input.IsTriggered(Input::ActionId::RotateLeft, value))
    {
        RotateBy(Angle(-kTurnsPerSec * deltaTime));
    }
    if(input.IsTriggered(Input::ActionId::RotateRight, value))
    {
        RotateBy(Angle(kTurnsPerSec * deltaTime));
    }

    const glm::vec2& forward = GetForward();

    bool isMoving = false;
    m_Velocity = glm::vec2(0.0f);

#ifndef NDEBUG
    if(input.IsTriggered(Input::ActionId::MoveLeft, value))
    {
        m_Velocity -= glm::vec2(1, 0) * value * kMoveSpeed;
        isMoving = true;
    }
    if(input.IsTriggered(Input::ActionId::MoveRight, value))
    {
        m_Velocity += glm::vec2(1, 0) * value * kMoveSpeed;
        isMoving = true;
    }
#endif // NDEBUG
    if(input.IsTriggered(Input::ActionId::MoveForward, value))
    {
        m_Velocity += forward * value * kMoveSpeed;
        isMoving = true;
    }
    if(input.IsTriggered(Input::ActionId::MoveBackward, value))
    {
        m_Velocity -= forward * value * kMoveSpeed;
        isMoving = true;
    }

    MoveBy(m_Velocity * deltaTime);

    if(game.GetMatchTimeRemaining() <= 0.0f && CarryingLostSoul())
    {
        if(m_CurSprite.GetName() != m_Sprites.FirePillar.GetName())
        {
            m_CurSprite = m_Sprites.FirePillar;
            m_CurSprite.SetPhase(0);
            m_CurSprite.SetWrapMode(Sprite::Instance::WrapMode::Once);
        }

        m_CurSprite.Tick(deltaTime);
    }
    else
    {
        const Sprite::Instance& desiredSprite = isMoving ? m_Sprites.Run : m_Sprites.Idle;

        if(m_CurSprite.GetName() != desiredSprite.GetName())
        {
            m_CurSprite = desiredSprite;
            m_CurSprite.SetPhase(0);
            m_CurSpritePeriod = isMoving ? kAnimPeriod_Run : kAnimPeriod_Idle;
        }

        const float phase0 = m_CurSprite.GetPhase();

        m_CurSprite.SetPeriod(m_CurSpritePeriod);
        m_CurSprite.SetAngle(GetRot());
        m_CurSprite.Tick(deltaTime);

        const float phase1 = m_CurSprite.GetPhase();

        if(isMoving)
        {
            // Play a footstep sound if the animation phase crosses a contact point.
            for(const float contact : { 0.25f, 0.75f })
            {
                const bool crossed = phase1 >= phase0
                    ? (phase0 < contact && contact <= phase1)
                    : (phase0 < contact || contact <= phase1); // Cycle wrapped from 1 to 0

                if(crossed)
                {
                    PlayFootstepSound(game);
                    break;
                }
            }
        }
    }

    return Result<>::Ok;
}

Result<>
Caretaker::Render(Renderer& renderer) const
{
    // If in isometric view then apply the isometric angle offset to the sprite.
    const Angle angleOffset = renderer.GetProjectionType() == Renderer::ProjectionType::Isometric
        ? kIsoAngleOffset
        : Angle(0.0f);

    SpriteFrame spriteFrame =
        m_CurSprite.GetFrame(m_CurSprite.GetPhase(), m_CurSprite.GetAngle() + angleOffset);

    if(CarryingLostSoul())
    {
        // Glow the same color as lost souls.
        spriteFrame.SetTint(LostSoul::kColorTint);
    }

    GG_CHECKB(renderer.QueueSpriteAndShadow(spriteFrame, GetTransform()), "Failed to queue sprite");

    return Result<>::Ok;
}

void
Caretaker::OnCollided(Game& game,
    const EntityId entityId,
    const glm::vec2& /*collisionNormal*/,
    const float /*penDepth*/)
{
    if(game.GetMatchTimeRemaining() <= 0.0f)
    {
        return;
    }

    // If collided with the tombstone that owns our lost soul then drop it off.
    if(CarryingLostSoul() && entityId == *m_TombstoneId)
    {
        // Notify the tombstone that its lost soul has been dropped off.
        Tombstone* ts = game.TryGetTombstone(entityId);
        if(GG_VERIFYB(ts, "Failed to get tombstone for lost soul"))
        {
            ts->OnLostSoulDroppedOff(game, *m_LostSoulId);
        }

        PlayDropoffSound(game);

        game.AddOneToScore();

        const Transform2D popupTransform//
        {
            .Pos = ts->GetTransform().Pos,
            .Rot = Angle(0.0f)
        };
        GG_VERIFYB(game.QueueSpawnScorePopup(popupTransform), "Failed to queue spawn score popup");

        m_LostSoulId.reset();
        m_TombstoneId.reset();
    }
    else if(!CarryingLostSoul())
    {
        // If collided with a lost soul and we are not already carrying one, attempt to collect it.

        const LostSoul* ls = game.TryGetLostSoul(entityId);

        if(!ls)
        {
            return;
        }

        PlayCollectionSound(game);

        // Despawn the lost soul.
        if(!GG_VERIFYB(game.QueueDespawn(entityId), "Failed to queue despawn for lost soul"))
        {
            return;
        }

        // Notify the tombstone that its lost soul has been collected.
        Tombstone* ts = game.TryGetTombstone(ls->GetTombstoneId());
        if(!GG_VERIFYB(ts, "Failed to get tombstone for lost soul"))
        {
            return;
        }

        m_LostSoulId = entityId;
        m_TombstoneId = ts->GetEntityId();
        ts->OnLostSoulCollected(game, *m_LostSoulId);
    }
}

// private:

void
Caretaker::PlayCollectionSound(Game& game) const
{
    GG_VERIFYB(game.GetAudioPlayer().Play(*m_AudioClips.LostSoulCollect, kAudioPlayParams),
        "Failed to play audio clip: {}",
        m_AudioClips.LostSoulCollect->GetName());
}

void
Caretaker::PlayDropoffSound(Game& game) const
{
    GG_VERIFYB(game.GetAudioPlayer().Play(*m_AudioClips.LostSoulDropoff, kAudioPlayParams),
        "Failed to play audio clip: {}",
        m_AudioClips.LostSoulDropoff->GetName());
}

void
Caretaker::PlayFootstepSound(Game& game)
{
    game.GetAudioPlayer().Stop(m_FootstepTrackId);

    const uint32_t numClips = static_cast<uint32_t>(std::size(m_AudioClips.Footsteps));

    constexpr int kMaxAttempts = 3;

    // Try to select a footstep audio clip that is different from the last one played.
    for(int i = 0; i < kMaxAttempts; ++i)
    {
        const uint32_t clipIndex = game.GetRng().NextBelow(numClips);

        if(i < kMaxAttempts - 1 && clipIndex == m_LastFootstepIndex)
        {
            continue;
        }

        m_LastFootstepIndex = clipIndex;

        const auto trackIdResult =
            game.GetAudioPlayer().Play(*m_AudioClips.Footsteps[clipIndex], kAudioPlayParams);

        if(GG_VERIFYB(trackIdResult,
               "Failed to play audio clip: {}",
               m_AudioClips.Footsteps[clipIndex]->GetName()))
        {
            m_FootstepTrackId = *trackIdResult;
        }

        break;
    }
}