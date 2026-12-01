#include "Tombstone.h"

#include "Colors.h"
#include "Game.h"
#include "Renderer.h"

#include <numbers>

namespace
{

constexpr const std::string_view kAudioClipName_LostSoulSpawn{ "LostSoulSpawn" };

constexpr float kMinLostSoulSpawnWait = 1.0f;
constexpr float kMaxLostSoulSpawnWait = 15.0f;
constexpr float kLostSoulSpawnOffsetY = 1.0f;

constexpr float kShimmerPeriod = 1.0f;

constexpr AudioPlayer::PlayParams kAudioPlayParams //
    {
        .Gain = 0.5f,
    };

void
StartSpawnTimer(Game& game, CountdownTimer& timer)
{
    const float duration =
        game.GetRng().NextInRange(kMinLostSoulSpawnWait, kMaxLostSoulSpawnWait);
    timer.Start(duration);
}

} // namespace

Tombstone::Tombstone(const Sprite::Instance& curSprite, const AudioClips& audioClips)
    : m_CurSprite(curSprite),
      m_AudioClips(audioClips)
{
}

Result<Tombstone>
Tombstone::Create(Game& game, const std::string_view spriteName)
{
    const Level& level = game.GetLevel();

    GG_TRY(spriteInstance,
        level.CreateSpriteInstance(spriteName),
        "Failed to create sprite instance for {}",
        spriteName);

    GG_TRY(clipLostSoulSpawn,
        level.GetAudioClip(kAudioClipName_LostSoulSpawn),
        "Failed to load audio clip: {}",
        kAudioClipName_LostSoulSpawn);

    const AudioClips audioClips //
        {
            .LostSoulSpawn = &clipLostSoulSpawn,
        };

    return Tombstone(spriteInstance, audioClips);
}

Result<>
Tombstone::Tick(const float deltaTime, Game& game)
{
    switch(m_State)
    {
        case State::Init:
            EnterWaitingToSpawnLostSoul(game);
            m_CurSprite.SetPhase(game.GetRng().NextFloat());
            break;
        case State::WaitingToSpawnLostSoul:
            TickWaitingToSpawnLostSoul(deltaTime, game);
            break;
        case State::WaitingForCollection:
            TickWaitingForCollection(deltaTime, game);
            break;
        case State::WaitingForDropoff:
            TickWaitingForDropoff(deltaTime, game);
            break;
        case State::Dormant:
            TickDormant(deltaTime, game);
            break;
    }

    m_ShimmerCycle += deltaTime;

    m_ShimmerCycle = fmod(m_ShimmerCycle, kShimmerPeriod);

    return Result<>::Ok;
}

Result<>
Tombstone::Render(Renderer& renderer) const
{
    SpriteFrame spriteFrame = m_CurSprite.GetFrame();

    const glm::vec4 baseTint = spriteFrame.GetTint();
    constexpr glm::vec3 glow = glm::vec3{Colors::kEctoplasmGreen} * 5.0f;

    if(m_State == State::WaitingForCollection)
    {
        // Glow while waiting for collection

        const glm::vec4 tint{ glm::vec3(baseTint) + glow, baseTint.a };
        spriteFrame.SetTint(tint);
    }
    else if(m_State == State::WaitingForDropoff)
    {
        // Shimmer while waiting for dropoff
        float shimmer =
            std::cos(m_ShimmerCycle * 2.0f * std::numbers::pi_v<float> / kShimmerPeriod);

        // Convert cosine output from [-1, 1] to [0, 1] for shimmer effect.
        shimmer = (shimmer + 1) * 0.5f;

        // Shimmer in the same color as lost souls.
        glm::vec3 shimmerColor = glm::vec3{LostSoul::kColorTint} * shimmer;

        // Amplify the shimmer color.
        shimmerColor *= 2;//NOLINT

        const glm::vec4 tint{ glm::vec3(baseTint) + shimmerColor, baseTint.a };
        spriteFrame.SetTint(tint);
    }

    GG_CHECKB(renderer.QueueSpriteAndShadow(spriteFrame, GetTransform()), "Failed to queue sprite");

    return Result<>::Ok;
}

void
Tombstone::OnLostSoulCollected(Game& game, const EntityId GG_ASSERT_ONLY(lostSoulId))
{
    GG_ASSERT(State::WaitingForCollection == m_State);
    GG_ASSERT(m_LostSoulId.has_value() && m_LostSoulId.value() == lostSoulId);

    EnterWaitingForDropoff(game);
}
void
Tombstone::OnLostSoulDroppedOff(Game& game, const EntityId GG_ASSERT_ONLY(lostSoulId))
{
    GG_ASSERT(State::WaitingForDropoff == m_State);
    GG_ASSERT(m_LostSoulId.has_value() && *m_LostSoulId == lostSoulId);

    EnterDormant(game);
}

// private:

void
Tombstone::EnterWaitingToSpawnLostSoul(Game& game)
{
    StartSpawnTimer(game, m_SpawnTimer);
    m_State = State::WaitingToSpawnLostSoul;
}

void
Tombstone::EnterWaitingForCollection(Game& /*game*/)
{
    m_State = State::WaitingForCollection;
}

void
Tombstone::EnterWaitingForDropoff(Game& /*game*/)
{
    m_State = State::WaitingForDropoff;
}

void
Tombstone::EnterDormant(Game& /*game*/)
{

    m_State = State::Dormant;
}

void
Tombstone::TickWaitingToSpawnLostSoul(const float deltaTime, Game& game)
{
    if(game.GetMatchTimeRemaining() <= 0.0f)
    {
        return;
    }

    m_SpawnTimer.Tick(deltaTime);

    if(m_SpawnTimer.IsExpired())
    {
        Transform2D transform = GetTransform();
        transform.Pos.y += kLostSoulSpawnOffsetY;
        transform.Scale = 1; // FIXME(KB) - get the scale from the lost soul actor type definition.
        auto entityIdResult = game.QueueSpawnLostSoul(transform, GetEntityId());
        if(!GG_VERIFYB(entityIdResult, "Failed to spawn lost soul"))
        {
            // Try again
            StartSpawnTimer(game, m_SpawnTimer);
            return;
        }

        GG_VERIFYB(game.GetAudioPlayer().Play(*m_AudioClips.LostSoulSpawn, kAudioPlayParams),
            "Failed to play audio clip: {}",
            m_AudioClips.LostSoulSpawn->GetName());

        m_LostSoulId = *entityIdResult;

        EnterWaitingForCollection(game);
    }
}

void
Tombstone::TickWaitingForDropoff(const float /*deltaTime*/, Game& /*game*/)
{
}

void
Tombstone::TickWaitingForCollection(const float /*deltaTime*/, Game& /*game*/)
{
}

void
Tombstone::TickDormant(const float /*deltaTime*/, Game& /*game*/)
{
}