#include "LostSoul.h"

#include "Game.h"
#include "Renderer.h"

#include <string_view>

namespace
{
constexpr float kTurnsPerSec = 0.5;
constexpr float kMoveSpeed = 0.5f;
constexpr float kAnimPeriod = 1.0f;
constexpr float kFlashSpawnTime = 0.25f;
constexpr float kFadeInTime = 1.5f;

constexpr float kMinIdleTime = 1.0f;
constexpr float kMaxIdleTime = 3.0f;

constexpr float kMinMoveTime = 1.0f;
constexpr float kMaxMoveTime = 3.0f;

constexpr float kMinTurnTime = 0.1f;
constexpr float kMaxTurnTime = 0.3f;

constexpr float kAboutToFlameMinTime = 0.1f;
constexpr float kAboutToFlameMaxTime = 1.0f;
constexpr float kFlamingTime = 2.0f;

// Make lost souls translucent
constexpr float kTranslucentTintAlpha = 0.4f;

// Offset to align the sprite with the isometric view.
const Angle kIsoAngleOffset(0.125f);

constexpr const std::string_view kSpriteName_hover{ "LostSoul_Hover" };
constexpr const std::string_view kSpriteName_fire_pillar{ "fire_pillar" };

constexpr const std::string_view kAudioClipName_FlameWhoosh{ "FlameWhoosh" };

} // namespace

LostSoul::LostSoul(
    const Sprites& sprites, const AudioClips& audioClips, const EntityId tombstoneEntityId)
    : m_TombstoneId(tombstoneEntityId),
      m_Sprites(sprites),
      m_AudioClips(audioClips),
      m_CurSprite(m_Sprites.Hover)
{
}

Result<LostSoul>
LostSoul::Create(Game& game, const EntityId tombstoneEntityId)
{
    const Level& level = game.GetLevel();

    GG_TRY(hoverSprite,
        level.CreateSpriteInstance(kSpriteName_hover),
        "Failed to create sprite instance for {}",
        kSpriteName_hover);

    GG_TRY(firePillarSprite,
        level.CreateSpriteInstance(kSpriteName_fire_pillar),
        "Failed to create sprite instance for {}",
        kSpriteName_fire_pillar);

    GG_TRY(clipFlameWhoosh,
        level.GetAudioClip(kAudioClipName_FlameWhoosh),
        "Failed to load audio clip: {}",
        kAudioClipName_FlameWhoosh);

    const Sprites sprites{ .Hover = hoverSprite, .FirePillar = firePillarSprite };
    const AudioClips audioClips{ .FlameWhoosh = &clipFlameWhoosh };

    return LostSoul(sprites, audioClips, tombstoneEntityId);
}

Result<>
LostSoul::Tick(const float deltaTime, Game& game)
{
    switch(m_State)
    {
        case State::Init:
            EnterFlashSpawn(game);
            m_CurSprite.SetPhase(game.GetRng().NextFloat());
            RotateTo(Angle(game.GetRng().NextFloat()));
            break;
        case State::FlashSpawn:
            TickFlashSpawn(deltaTime, game);
            break;
        case State::FadingIn:
            TickFadingIn(deltaTime, game);
            break;
        case State::Idle:
            TickIdle(deltaTime, game);
            break;
        case State::Moving:
            TickMoving(deltaTime, game);
            break;
        case State::Turning:
            TickTurning(deltaTime, game);
            break;
        case State::AboutToFlame:
            TickAboutToFlame(deltaTime, game);
            break;
        case State::Flaming:
            TickFlaming(deltaTime, game);
            break;
    }

    m_CurSprite.SetAngle(GetRot());
    m_CurSprite.Tick(deltaTime);
    m_Timer.Tick(deltaTime);

    if(game.GetMatchTimeRemaining() <= 0.0f
        && State::AboutToFlame != m_State
        && State::Flaming != m_State)
    {
        EnterAboutToFlame(game);
    }

    return Result<>::Ok;
}

Result<>
LostSoul::Render(Renderer& renderer) const
{
    // If in isometric view then apply the isometric angle offset to the sprite.
    const Angle angleOffset = renderer.GetProjectionType() == Renderer::ProjectionType::Isometric
        ? kIsoAngleOffset
        : Angle(0.0f);

    SpriteFrame spriteFrame =
        m_CurSprite.GetFrame(m_CurSprite.GetPhase(), m_CurSprite.GetAngle() + angleOffset);

    const glm::vec4 baseTint = spriteFrame.GetTint();

    glm::vec4 tint;

    if(State::Flaming == m_State)
    {
        constexpr glm::vec4 kFlameSaturation{ 5, 5, 5, 0 };
        tint = baseTint + kFlameSaturation;
    }
    else
    {
        // Saturate the base tint color to make it glow.
        const glm::vec4 glowColor =
            glm::vec4{ glm::vec3{ baseTint } + glm::vec3{ kColorTint }, kTranslucentTintAlpha };

        tint = glowColor;

        if(State::FlashSpawn == m_State)
        {
            // Saturate even more to make it flash.
            constexpr glm::vec4 kFlashColor = kColorTint * 10.0f;

            tint = glm::vec4{ glm::vec3{ glowColor } + glm::vec3{ kFlashColor }, kTranslucentTintAlpha };
        }
        else if(State::FadingIn == m_State)
        {
            const float fadeProgress =
                (m_Timer.GetDuration() - m_Timer.GetRemaining()) / m_Timer.GetDuration();

            tint.a *= fadeProgress;
        }
    }

    spriteFrame.SetTint(tint);
    GG_CHECKB(renderer.QueueSpriteAndShadow(spriteFrame, GetTransform()), "Failed to queue sprite");

    return Result<>::Ok;
}

// private:

void
LostSoul::EnterFlashSpawn(Game& /*game*/)
{
    m_State = State::FlashSpawn;
    m_Timer.Start(kFlashSpawnTime);
}

void
LostSoul::EnterFadingIn(Game& /*game*/)
{
    m_State = State::FadingIn;
    m_Timer.Start(kFadeInTime);
}

void
LostSoul::EnterIdle(Game& game)
{
    const float idleTime = game.GetRng().NextInRange(kMinIdleTime, kMaxIdleTime);

    m_State = State::Idle;
    m_Timer.Start(idleTime);
    const float phase = m_CurSprite.GetPhase();
    m_CurSprite = m_Sprites.Hover;
    m_CurSprite.SetPeriod(kAnimPeriod);
    m_CurSprite.SetPhase(phase);
}

void
LostSoul::EnterMoving(Game& game)
{
    const float moveTime = game.GetRng().NextInRange(kMinMoveTime, kMaxMoveTime);

    m_State = State::Moving;
    m_Timer.Start(moveTime);
    const float phase = m_CurSprite.GetPhase();
    m_CurSprite = m_Sprites.Hover;
    m_CurSprite.SetPeriod(kAnimPeriod);
    m_CurSprite.SetPhase(phase);
}

void
LostSoul::EnterTurning(Game& game)
{
    const float turnTime = game.GetRng().NextInRange(kMinTurnTime, kMaxTurnTime);

    m_TurnDir = game.GetRng().NextBool(0.5f) ? 1.0f : -1.0f;

    m_State = State::Turning;
    m_Timer.Start(turnTime);

    // Keep the current animation as is for turning.
}

void
LostSoul::EnterAboutToFlame(Game& game)
{
    m_State = State::AboutToFlame;
    const float aboutToFlameTime =
        game.GetRng().NextInRange(kAboutToFlameMinTime, kAboutToFlameMaxTime);
    m_Timer.Start(aboutToFlameTime);
}

void
LostSoul::EnterFlaming(Game& game)
{
    GG_VERIFYB(game.GetAudioPlayer().Play(*m_AudioClips.FlameWhoosh),
        "Failed to play audio clip: {}",
        m_AudioClips.FlameWhoosh->GetName());

    m_State = State::Flaming;
    m_Timer.Start(kFlamingTime);
    m_CurSprite = m_Sprites.FirePillar;
    m_CurSprite.SetPeriod(kFlamingTime);
    m_CurSprite.SetPhase(0);
    m_CurSprite.SetWrapMode(Sprite::Instance::WrapMode::Once);
}

void
LostSoul::TickFlashSpawn(const float deltaTime, Game& game)
{
    if(m_Timer.IsExpired())
    {
        EnterFadingIn(game);
        return;
    }

    MoveBy(GetForward() * kMoveSpeed * deltaTime);
}

void
LostSoul::TickFadingIn(const float deltaTime, Game& game)
{
    if(m_Timer.IsExpired())
    {
        EnterMoving(game);
        return;
    }

    MoveBy(GetForward() * kMoveSpeed * deltaTime);
}

void
LostSoul::TickIdle(const float /*deltaTime*/, Game& game)
{
    if(m_Timer.IsExpired())
    {
        if(game.GetRng().NextBool(0.5f)) // NOLINT
        {
            EnterMoving(game);
        }
        else
        {
            EnterTurning(game);
        }
        return;
    }
}

void
LostSoul::TickMoving(const float deltaTime, Game& game)
{
    if(m_Timer.IsExpired())
    {
        if(game.GetRng().NextBool(0.3f)) // NOLINT
        {
            EnterIdle(game);
        }
        else
        {
            EnterTurning(game);
        }
        return;
    }

    MoveBy(GetForward() * kMoveSpeed * deltaTime);
}

void
LostSoul::TickTurning(const float deltaTime, Game& game)
{
    if(m_Timer.IsExpired())
    {
        if(game.GetRng().NextBool(0.3f)) // NOLINT
        {
            EnterIdle(game);
        }
        else
        {
            EnterMoving(game);
        }
        return;
    }

    RotateBy(Angle(m_TurnDir * kTurnsPerSec * deltaTime));
}

void
LostSoul::TickAboutToFlame(const float deltaTime, Game& game)
{
    if(m_Timer.IsExpired())
    {
        EnterFlaming(game);
        return;
    }

    MoveBy(GetForward() * kMoveSpeed * deltaTime);
}

void
LostSoul::TickFlaming(const float deltaTime, Game& game)
{
    // Float upwards while flaming.
    // It's actually moving forward in the map space.
    MoveBy(glm::vec2{0,2} * kMoveSpeed * deltaTime);

    if(m_Timer.IsExpired())
    {
        GG_VERIFYB(game.QueueDespawn(GetEntityId()),
            "Failed to queue despawn for entity {}",
            GetEntityId());
    }
}