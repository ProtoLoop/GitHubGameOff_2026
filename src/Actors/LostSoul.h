#pragma once

#include "Colors.h"
#include "EntityId.h"
#include "Sprite.h"
#include "Timer.h"
#include "Transform2D.h"

class Game;
class Renderer;
class AudioClip;

class LostSoul : public Transform2DLike<LostSoul>
{
public:

    /// Ethereal color tint for the lost soul.
    static constexpr glm::vec4 kColorTint = glm::vec4{ glm::vec3{ Colors::kCyan } * 10.f, 1 };

    LostSoul() = delete;
    ~LostSoul() = default;
    LostSoul(const LostSoul&) = delete;
    LostSoul& operator=(const LostSoul&) = delete;
    LostSoul(LostSoul&&) = default;
    LostSoul& operator=(LostSoul&&) = default;

    static Result<LostSoul> Create(Game& game, const EntityId tombstoneEntityId);

    EntityId GetEntityId() const { return m_EntityId; }

    /// Returns the ID of the tombstone associated with this lost soul.
    EntityId GetTombstoneId() const { return m_TombstoneId; }

    SpriteFrame GetSpriteFrame() const { return m_CurSprite.GetFrame(); }

    Result<> Tick(const float deltaTime, Game& game);

    Result<> Render(Renderer& renderer) const;

    Rectf GetCollisionBounds() const { return GetSpriteFrame().GetCollisionBounds(); }

    std::span<const Rectf> GetCollisionRects() const
    {
        return GetSpriteFrame().GetCollisionRects();
    }

    Transform2D& GetTransform() { return m_Transform; }
    const Transform2D& GetTransform() const { return m_Transform; }

private:

    enum class State
    {
        Init,
        FlashSpawn,
        FadingIn,
        Idle,
        Moving,
        Turning,
        // Random delay before flaming
        // so all lost souls don't flame simultaneously.
        AboutToFlame,
        Flaming
    };

    void EnterFlashSpawn(Game& game);
    void EnterFadingIn(Game& game);
    void EnterIdle(Game& game);
    void EnterMoving(Game& game);
    void EnterTurning(Game& game);
    void EnterAboutToFlame(Game& game);
    void EnterFlaming(Game& game);

    void TickFlashSpawn(const float deltaTime, Game& game);
    void TickFadingIn(const float deltaTime, Game& game);
    void TickIdle(const float deltaTime, Game& game);
    void TickMoving(const float deltaTime, Game& game);
    void TickTurning(const float deltaTime, Game& game);
    void TickAboutToFlame(const float deltaTime, Game& game);
    void TickFlaming(const float deltaTime, Game& game);

    struct Sprites
    {
        Sprite::Instance Hover;
        Sprite::Instance FirePillar;
    };

    struct AudioClips
    {
        const AudioClip* FlameWhoosh{};
    };

    LostSoul(const Sprites& sprites, const AudioClips& audioClips, const EntityId tombstoneEntityId);

    EntityId m_EntityId{ EntityId::NextId() };

    // The ID of the tombstone associated with this lost soul.
    EntityId m_TombstoneId;

    CountdownTimer m_Timer;

    Transform2D m_Transform;

    float m_TurnDir{ 1.0f };

    Sprites m_Sprites;
    AudioClips m_AudioClips;
    Sprite::Instance m_CurSprite;
    State m_State{ State::Init };
};