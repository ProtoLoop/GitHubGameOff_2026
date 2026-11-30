#include "ScorePopup.h"

#include "Game.h"
#include "Renderer.h"

namespace
{

constexpr float kFadeDuration = 1.0f;
constexpr float kSpeed = 2.0f;  // cells per second

} // namespace

ScorePopup::ScorePopup(const Sprite::Instance& sprite)
    : m_Sprite(sprite)
{
}

Result<ScorePopup>
ScorePopup::Create(Game& /*game*/, const Sprite& sprite)
{
    GG_TRY(spriteInstance, sprite.CreateInstance(),
        "Failed to create sprite instance for {}",
        sprite.GetName());

    return ScorePopup(spriteInstance);
}

Result<>
ScorePopup::Tick(const float deltaTime, Game& game)
{
    switch(m_State)
    {
        case State::Init:
            m_FadeTimer.Start(kFadeDuration);
            m_State = State::Running;
            break;
        case State::Running:
            m_FadeTimer.Tick(deltaTime);
            if(m_FadeTimer.IsExpired())
            {
                GG_CHECKB(game.QueueDespawn(GetEntityId()), "Failed to queue despawn");
            }

            MoveBy(0, kSpeed * deltaTime);
            break;
    }

    return Result<>::Ok;
}

Result<>
ScorePopup::Render(Renderer& renderer) const
{
    constexpr uint32_t kRenderPriority = 1;

    SpriteFrame spriteFrame = GetSpriteFrame();

    // The default pivot is the top-left corner, so we adjust it to be centered horizontally and at
    // the bottom vertically.
    const glm::vec2 pivot = glm::vec2{ spriteFrame.GetSize() } * glm::vec2{ 0.5f, 1.0f };
    spriteFrame.SetPivot(pivot);

    GG_CHECKB(renderer.QueueSprite(spriteFrame, GetTransform(), kRenderPriority),
        "Failed to queue sprite");

    return Result<>::Ok;
}

// private: