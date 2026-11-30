#pragma once

#include "EntityId.h"
#include "Sprite.h"
#include "Timer.h"
#include "Transform2D.h"

class Game;
class Renderer;
class AudioClip;

class ScorePopup : public Transform2DLike<ScorePopup>
{
public:
    ScorePopup() = delete;
    ~ScorePopup() = default;
    ScorePopup(const ScorePopup&) = delete;
    ScorePopup& operator=(const ScorePopup&) = delete;
    ScorePopup(ScorePopup&&) = default;
    ScorePopup& operator=(ScorePopup&&) = default;

    static Result<ScorePopup> Create(Game& game, const Sprite& sprite);

    EntityId GetEntityId() const { return m_EntityId; }

    SpriteFrame GetSpriteFrame() const { return m_Sprite.GetFrame(); }

    Result<> Tick(const float deltaTime, Game& game);

    Result<> Render(Renderer& renderer) const;

    Transform2D& GetTransform() { return m_Transform; }
    const Transform2D& GetTransform() const { return m_Transform; }

private:

    enum class State
    {
        Init,
        Running,
    };

    explicit ScorePopup(const Sprite::Instance& sprite);

    EntityId m_EntityId{ EntityId::NextId() };

    CountdownTimer m_FadeTimer;

    Transform2D m_Transform;

    Sprite::Instance m_Sprite;

    State m_State{ State::Init };
};