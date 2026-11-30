#include "Game.h"

#include "Actors/AmbientAudio.h"
#include "Actors/ScorePopup.h"
#include "AudioPlayer.h"
#include "Colors.h"
#include "Defer.h"
#include "Input.h"
#include "Renderer.h"
#include "ResourceDefs.h"
#include "Sprite.h"

#include <format>
#include <glm/ext/vector_float2.hpp>
#include <string_view>

namespace
{
constexpr const std::string_view kFontName_MainFont{ "Eater" };
constexpr const std::string_view kFontName_ScoreFont{ "Henny_Penny" };
// constexpr const std::string_view kFontName_MainFont{ "Rubik_Distressed" };
constexpr float kTitleFontSize{ 128 };
constexpr float kTitleOutlineThickness{ 10.0f };
constexpr const std::string_view kTitleText{ "Graveyard Shift" };

constexpr float kPressAnyFontSize{ 64 };
constexpr const std::string_view kPressAnyText{ "Click or press any key" };

constexpr float kScoreFontSize{ 64 };
constexpr float kScoreOutlineThickness{ 5.0f };

constexpr float kScorePopupFontSize{ 64 };
constexpr const std::string_view kScorePopupText{ "+1" };

constexpr uint32_t kTextSpritePriority{ 100 };

Result<Sprite>
CreateTextSprite(const Level& level,
    Renderer& renderer,
    const std::string_view fontName,
    const std::string_view text,
    const float fontSize,
    const glm::vec4& color,
    const float outlineThickness)
{
    auto fontResult = level.GetFont(fontName);
    GG_CHECKB(fontResult, "Failed to get font");

    auto texResult =
        renderer.RenderOutlineText(*fontResult, text, fontSize, outlineThickness, color);
    GG_CHECKB(texResult, "Failed to render text");

    auto texBgResult = renderer.CreateSpriteTextureBindGroup(*texResult);
    GG_CHECKB(texBgResult, "Failed to create text texture bind group");

    auto name = ResourceName::Create(text);
    GG_CHECKB(name, "Failed to create text sprite resource name");

    auto spriteResult = Sprite::Create(*name, std::move(*texResult), std::move(*texBgResult));
    GG_CHECKB(spriteResult, "Failed to create text sprite");

    return std::move(*spriteResult);
}

Result<Sprite>
CreateTitleLabel(const Level& level, Renderer& renderer)
{
    return CreateTextSprite(level,
        renderer,
        kFontName_MainFont,
        kTitleText,
        kTitleFontSize,
        Colors::kPaleLavender,
        kTitleOutlineThickness);
}

Result<Sprite>
CreatePressAnyLabel(const Level& level, Renderer& renderer)
{
    return CreateTextSprite(level,
        renderer,
        kFontName_MainFont,
        kPressAnyText,
        kPressAnyFontSize,
        Colors::kPaleLavender,
        kTitleOutlineThickness);
}

Result<Sprite>
CreateScoreLabel(const Level& level, Renderer& renderer, const uint32_t score, const uint32_t total)
{
    char buffer[64]; // NOLINT
    auto [end, len] = std::format_to_n(&buffer[0], sizeof(buffer), "{} / {}", score, total);

    const std::string_view scoreText(&buffer[0], static_cast<size_t>(len));

    return CreateTextSprite(level,
        renderer,
        kFontName_ScoreFont,
        scoreText,
        kScoreFontSize,
        Colors::kPaleLavender,
        kScoreOutlineThickness);
}

Result<Sprite>
CreateScorePopupLabel(const Level& level, Renderer& renderer)
{
    return CreateTextSprite(level,
        renderer,
        kFontName_ScoreFont,
        kScorePopupText,
        kScorePopupFontSize,
        Colors::kPaleLavender,
        kScoreOutlineThickness);
}

/// Calculates the position of a label in cell coordinates based on its normalized position and
/// sprite frame. normPos is the normalized position of the center of the label (0 to 1 in both x
/// and y).  0,0 corresponds to the top-left corner and 1,1 corresponds to the bottom-right corner.
/// camPos is the camera position in cell coordinates.
///
/// This is a really jacked up way to render labels, but it's what we're doing for now.
glm::vec2
CalcLabelPos(const Renderer& renderer,
    const glm::vec2& camPos,
    const glm::vec2& normPos,
    const SpriteFrame& frame)
{
    const glm::vec2 logicalDisplaySize = renderer.GetLogicalDisplaySize();
    glm::vec2 pixelPos = logicalDisplaySize * normPos - glm::vec2{ frame.GetSize() } * 0.5f;

    // Flip Y
    pixelPos *= glm::vec2{ 1, -1 };

    // Translate to center the origin at the middle of the logical display.
    pixelPos += logicalDisplaySize * glm::vec2{ -0.5f, 0.5f };

    // Apply inverse projection and convert to cell coordinates.
    const glm::mat2x2 invProj = glm::inverse(renderer.GetProjectionMatrix());
    return camPos + (invProj * pixelPos / static_cast<float>(renderer.GetCellPixelsPerSide()));
}
} // namespace

Game::Game(Input& input,
    Level&& level,
    Renderer&& renderer,
    AudioPlayer&& audioPlayer,
    BoundedVector<PropTypeDef>&& propTypeDefs,
    BoundedVector<ActorTypeDef>&& actorTypeDefs,
    BoundedVector<PropInstanceDef>&& propInstDefs,
    BoundedVector<ActorInstanceDef>&& actorInstDefs)
    : m_Input(&input),
      m_Level(std::move(level)),
      m_Renderer(std::move(renderer)),
      m_AudioPlayer(std::move(audioPlayer)),
      m_PropTypeDefs(std::move(propTypeDefs)),
      m_ActorTypeDefs(std::move(actorTypeDefs)),
      m_PropInstDefs(std::move(propInstDefs)),
      m_ActorInstDefs(std::move(actorInstDefs))
{
}

// These are defined in the .cpp so the .h doesn't need to have
// a concrete definition of types like AmbientAudio, which is forward
// declared in the header.
Game::~Game() = default;
Game::Game(Game&&) noexcept = default;
Game& Game::operator=(Game&&) noexcept = default;

Result<Game>
Game::Create(Input& input,
    const LevelDef& levelDef,
    Level&& level,
    Renderer&& renderer,
    AudioPlayer&& audioPlayer)
{
    BoundedVector<PropTypeDef> propTypeDefs{ levelDef.PropTypeDefs.size() };
    BoundedVector<ActorTypeDef> actorTypeDefs{ levelDef.ActorTypeDefs.size() };
    BoundedVector<PropInstanceDef> propInstDefs{ levelDef.PropInstDefs.size() };
    BoundedVector<ActorInstanceDef> actorInstDefs{ levelDef.ActorInstDefs.size() };

    for(const PropTypeDef& propTypeDef : levelDef.PropTypeDefs)
    {
        propTypeDefs.push_back(propTypeDef);
    }

    for(const ActorTypeDef& actorTypeDef : levelDef.ActorTypeDefs)
    {
        actorTypeDefs.push_back(actorTypeDef);
    }

    for(const PropInstanceDef& propInstDef : levelDef.PropInstDefs)
    {
        propInstDefs.push_back(propInstDef);
    }

    for(const ActorInstanceDef& actorInstDef : levelDef.ActorInstDefs)
    {
        actorInstDefs.push_back(actorInstDef);
    }

    Game game(input,
        std::move(level),
        std::move(renderer),
        std::move(audioPlayer),
        std::move(propTypeDefs),
        std::move(actorTypeDefs),
        std::move(propInstDefs),
        std::move(actorInstDefs));

    return std::move(game);
}

Result<>
Game::Begin()
{
    GG_CHECKB(m_Stage == Stage::None, "Game has already begun");

    GG_CHECKB(EnterTitlePage(), "Failed to enter title page");

    return Result<>::Ok;
}

LostSoul*
Game::TryGetLostSoul(const EntityId entityId)
{
    for(LostSoul& ls : m_LostSouls)
    {
        if(ls.GetEntityId() == entityId)
        {
            return &ls;
        }
    }
    return nullptr;
}

Tombstone*
Game::TryGetTombstone(const EntityId entityId)
{
    for(Tombstone& ts : m_Tombstones)
    {
        if(ts.GetEntityId() == entityId)
        {
            return &ts;
        }
    }
    return nullptr;
}

void
Game::AddOneToScore()
{
    GG_ASSERT(m_Score < m_TotalScore, "Score exceeds total score: {}/{}", m_Score, m_TotalScore);
    ++m_Score;
    m_ScoreLabel = CreateScoreLabel(m_Level, m_Renderer, m_Score, m_TotalScore);
}

Result<EntityId>
Game::QueueSpawnCaretaker(const Transform2D& transform)
{
    GG_CHECKB(m_Caretakers.size() < m_Caretakers.capacity(),
        "Maximum number of caretakers reached");

    GG_TRYB(caretaker, Caretaker::Create(*this), "Failed to create caretaker");
    caretaker.SetTransform(transform);

    const EntityId entityId = caretaker.GetEntityId();

    m_SpawnQueue.emplace_back(std::move(caretaker));

    return entityId;
}

Result<EntityId>
Game::QueueSpawnProp(const std::string_view spriteName, const Transform2D& transform)
{
    GG_CHECKB(m_Props.size() < m_Props.capacity(), "Maximum number of props reached");

    auto spriteResult = m_Level.GetSprite(spriteName);
    GG_CHECKB(spriteResult, "Failed to get sprite: {}", spriteName);

    auto spriteInstanceResult = spriteResult->CreateInstance();
    GG_CHECKB(spriteInstanceResult, "Failed to create sprite instance for {}", spriteName);

    Prop prop(*spriteInstanceResult, transform);

    const EntityId entityId = prop.GetEntityId();

    m_SpawnQueue.emplace_back(std::move(prop));

    return entityId;
}

Result<EntityId>
Game::QueueSpawnTombstone(const std::string_view spriteName, const Transform2D& transform)
{
    GG_CHECKB(m_Tombstones.size() < m_Tombstones.capacity(),
        "Maximum number of tombstones reached");

    GG_TRYB(tombstone,
        Tombstone::Create(*this, spriteName),
        "Failed to create tombstone: {}",
        spriteName);
    tombstone.SetTransform(transform);

    const EntityId entityId = tombstone.GetEntityId();

    m_SpawnQueue.emplace_back(std::move(tombstone));

    return entityId;
}

Result<EntityId>
Game::QueueSpawnLostSoul(const Transform2D& transform, const EntityId tombstoneEntityId)
{
    GG_CHECKB(m_LostSouls.size() < m_LostSouls.capacity(), "Maximum number of lost souls reached");

    GG_TRYB(lostSoul, LostSoul::Create(*this, tombstoneEntityId), "Failed to create lost soul");
    lostSoul.SetTransform(transform);

    const EntityId entityId = lostSoul.GetEntityId();

    m_SpawnQueue.emplace_back(std::move(lostSoul));

    return entityId;
}

Result<EntityId>
Game::QueueSpawnScorePopup(const Transform2D& transform)
{
    GG_CHECKB(m_ScorePopups.size() < m_ScorePopups.capacity(),
        "Maximum number of score popups reached");

    GG_TRYB(scorePopup,
        ScorePopup::Create(*this, *m_ScorePopupLabel),
        "Failed to create score popup");
    scorePopup.SetTransform(transform);

    const EntityId entityId = scorePopup.GetEntityId();

    m_SpawnQueue.emplace_back(std::move(scorePopup));

    return entityId;
}

Result<>
Game::QueueDespawn(const EntityId entityId)
{
    bool inQueue = false;

    for(const EntityId& id : m_DespawnQueue)
    {
        if(id == entityId)
        {
            inQueue = true;
            break;
        }
    }

    if(inQueue)
    {
        return Result<>::Ok;
    }

    bool isValid = false;

    // Not in the queue - make sure it's valid before adding to the despawn queue

    for(const ScorePopup& sp : m_ScorePopups)
    {
        if(sp.GetEntityId() == entityId)
        {
            isValid = true;
            break;
        }
    }

    if(!isValid)
    {
        for(const LostSoul& ls : m_LostSouls)
        {
            if(ls.GetEntityId() == entityId)
            {
                isValid = true;
                break;
            }
        }
    }

    GG_CHECKB(isValid, "Unsupported despawn type");

    m_DespawnQueue.push_back(entityId);

    return Result<>::Ok;
}

Result<>
Game::Tick(const float deltaTime)
{
    switch(m_Stage)
    {
        case Stage::None:
            GG_CHECKB(false, "Game is not in a valid stage");
            break;
        case Stage::TitlePage:
            GG_CHECK(TickTitlePage(deltaTime));
            break;
        case Stage::Running:
            GG_CHECK(TickRunning(deltaTime));
            break;
    }

    GG_CHECK(Render());

    GG_CHECK(m_AudioPlayer.Tick(deltaTime));

    return Result<>::Ok;
}

void
Game::ToggleDebugDraw()
{
    m_DebugDraw = !m_DebugDraw;
}

// private:

Result<>
Game::EnterTitlePage()
{
    auto amientAudioResult = AmbientAudio::Create(*this);
    GG_CHECK(amientAudioResult, "Failed to create ambient audio");
    m_AmbientAudio = std::make_unique<AmbientAudio>(std::move(*amientAudioResult));

    GG_CHECKB(AddTickable(Tickable(*m_AmbientAudio)), "Failed to add ambient audio as tickable");

    auto titleSpriteResult = CreateTitleLabel(m_Level, m_Renderer);
    GG_CHECKB(titleSpriteResult, "Failed to create title sprite");
    m_TitleLabel = std::move(*titleSpriteResult);

    auto pressAnySpriteResult = CreatePressAnyLabel(m_Level, m_Renderer);
    GG_CHECKB(pressAnySpriteResult, "Failed to create press any sprite");
    m_PressAnyLabel = std::move(*pressAnySpriteResult);

    // Clear input that might have accumulated during loading.
    m_Input->Reset();

    m_Stage = Stage::TitlePage;

    return Result<>::Ok;
}

Result<>
Game::EnterRunning()
{
    GG_CHECKB(QueueSpawnCaretaker(Transform2D{}), "Failed to spawn caretaker");

    for(const PropInstanceDef& propDef : m_PropInstDefs)
    {
        const auto propTypeDefResult = GetPropTypeDef(propDef.TypeName);
        GG_CHECK(propTypeDefResult, "Failed to get prop type definition for {}", propDef.TypeName);

        Transform2D transform = propDef.Transform;

        // Default scale is set on the type definition.
        // It can be overridden by the instance definition.
        transform.Scale = propDef.OptScale.value_or(propTypeDefResult->Scale);

        GG_CHECK(QueueSpawnProp(propTypeDefResult->SpriteName, transform),
            "Failed to spawn prop: {}",
            propTypeDefResult->SpriteName);
    }

    m_TotalScore = 0;

    for(const ActorInstanceDef& actorDef : m_ActorInstDefs)
    {
        const auto actorTypeDefResult = GetActorTypeDef(actorDef.TypeName);
        GG_CHECK(actorTypeDefResult,
            "Failed to get actor type definition for {}",
            actorDef.TypeName);

        if(GG_VERIFYB(actorTypeDefResult->ClassName == "Tombstone",
               "Unknown actor class: {}",
               actorTypeDefResult->ClassName))
        {
            Transform2D transform = actorDef.Transform;

            // Default scale is set on the type definition.
            // It can be overridden by the instance definition.
            transform.Scale = actorDef.OptScale.value_or(actorTypeDefResult->Scale);

            GG_CHECK(QueueSpawnTombstone(actorTypeDefResult->SpriteName, transform),
                "Failed to spawn tombstone: {}",
                actorTypeDefResult->SpriteName);

            // Each tombstone spawns a lost soul, so increment the total score accordingly.
            ++m_TotalScore;
        }
    }

    m_ScoreLabel = CreateScoreLabel(m_Level, m_Renderer, m_Score, m_TotalScore);
    GG_CHECKB(m_ScoreLabel, "Failed to create score label");

    m_ScorePopupLabel = CreateScorePopupLabel(m_Level, m_Renderer);
    GG_CHECKB(m_ScorePopupLabel, "Failed to create score popup label");

    m_Stage = Stage::Running;

    return Result<>::Ok;
}

Result<>
Game::TickTitlePage(float /*deltaTime*/)
{
    // Any key or mouse button press will start the game.

    if(m_Input->WasAnyPressed())
    {
        GG_CHECKB(EnterRunning(), "Failed to enter running stage");
    }
    else
    {
        GG_CHECK(RenderTitlePage());
    }

    return Result<>::Ok;
}

Result<>
Game::TickRunning(float deltaTime)
{
    GG_CHECK(CommitSpawnQueue());
    CommitDespawnQueues();

    if(deltaTime > kMaxDeltaTime)
    {
        m_TimeAccum += kMaxDeltaTime;
    }
    else
    {
        m_TimeAccum += deltaTime;
    }

    while(m_TimeAccum >= kFrameDuration)
    {
        m_Input->Update();
        m_TimeAccum -= kFrameDuration;
        GG_CHECK(TickEntities(kFrameDuration));

        float value{};
        if(m_Input->IsTriggered(Input::ActionId::DebugDraw, value))
        {
            ToggleDebugDraw();
        }

        m_Input->Reset();
    }

    CheckCollisions();

    const Caretaker& caretaker = GetCaretaker();

    m_Renderer.SetView(caretaker.GetPos().x, caretaker.GetPos().y);

    GG_CHECK(RenderScore());

    return Result<>::Ok;
}

Result<ActorTypeDef>
Game::GetActorTypeDef(const std::string_view name)
{
    const ActorTypeDef* found = nullptr;
    for(const ActorTypeDef& actorTypeDef : m_ActorTypeDefs)
    {
        if(actorTypeDef.Name == name)
        {
            found = &actorTypeDef;
            break;
        }
    }
    GG_CHECKB(found, "Actor type not found");
    return *found;
}

Result<PropTypeDef>
Game::GetPropTypeDef(const std::string_view name)
{
    const PropTypeDef* found = nullptr;
    for(const PropTypeDef& propTypeDef : m_PropTypeDefs)
    {
        if(propTypeDef.Name == name)
        {
            found = &propTypeDef;
            break;
        }
    }
    GG_CHECKB(found, "Prop type not found");
    return *found;
}

Result<>
Game::TickEntities(float deltaTime)
{
    for(Tickable& tickable : m_Tickables)
    {
        GG_CHECK(tickable.Tick(deltaTime, *this));
    }

    return Result<>::Ok;
}

Result<>
Game::AddRenderable(const Renderable& renderable)
{
    GG_CHECKB(m_Renderables.size() < m_Renderables.capacity(), "Max renderables reached");
    m_Renderables.push_back(renderable);
    return Result<>::Ok;
}

Result<>
Game::RemoveRenderable(const EntityId entityId)
{
    const Renderable* found = nullptr;
    for(Renderable& renderable : m_Renderables)
    {
        if(renderable.GetEntityId() == entityId)
        {
            renderable = m_Renderables.back();
            m_Renderables.pop_back();
            found = &renderable;
            break;
        }
    }

    GG_CHECKB(found, "Renderable not found");
    return Result<>::Ok;
}

Result<>
Game::AddTickable(const Tickable& tickable)
{
    GG_CHECKB(m_Tickables.size() < m_Tickables.capacity(), "Max tickables reached");
    m_Tickables.push_back(tickable);
    return Result<>::Ok;
}

Result<>
Game::RemoveTickable(const EntityId entityId)
{
    const Tickable* found = nullptr;
    for(Tickable& tickable : m_Tickables)
    {
        if(tickable.GetEntityId() == entityId)
        {
            tickable = m_Tickables.back();
            m_Tickables.pop_back();
            found = &tickable;
            break;
        }
    }

    GG_CHECKB(found, "Tickable not found");
    return Result<>::Ok;
}

Result<>
Game::AddCollidable(const Collidable& collidable)
{
    GG_CHECKB(m_Collidables.size() < m_Collidables.capacity(), "Max collidables reached");
    m_Collidables.push_back(collidable);
    return Result<>::Ok;
}

Result<>
Game::RemoveCollidable(const EntityId entityId)
{
    const Collidable* found = nullptr;
    for(Collidable& collidable : m_Collidables)
    {
        if(collidable.GetEntityId() == entityId)
        {
            collidable = m_Collidables.back();
            m_Collidables.pop_back();
            found = &collidable;
            break;
        }
    }

    GG_CHECKB(found, "Collidable not found");
    return Result<>::Ok;
}

Result<>
Game::RenderTitlePage()
{
    GG_CHECKB(m_TitleLabel, "Title sprite not available");
    GG_CHECKB(m_PressAnyLabel, "Press any sprite not available");

    const SpriteFrame titleFrame = m_TitleLabel->GetFrame(0.0f, Angle{});
    const SpriteFrame pressAnyFrame = m_PressAnyLabel->GetFrame(0.0f, Angle{});

    const glm::vec2 logicalDisplaySize = m_Renderer.GetLogicalDisplaySize();

    // Center horizontally, 2/5 down from the top
    constexpr glm::vec2 titleNormPos{ 0.5f, 2.0f / 5.0f };

    // Center horizontally, one title height below the title.
    const float normTitleHeight = static_cast<float>(titleFrame.GetSize().y) / logicalDisplaySize.y;
    const glm::vec2 pressAnyNormPos{ 0.5f, titleNormPos.y + normTitleHeight };

    const Transform2D titleTransform //
        {
            .Pos = CalcLabelPos(m_Renderer, glm::vec2{ 0, 0 }, titleNormPos, titleFrame),
            .Rot = Angle{},
            .Scale = 1.0f,
        };

    const Transform2D pressAnyTransform //
        {
            .Pos = CalcLabelPos(m_Renderer, glm::vec2{ 0, 0 }, pressAnyNormPos, pressAnyFrame),
            .Rot = Angle{},
            .Scale = 1.0f,
        };

    GG_CHECKB(m_Renderer.QueueSprite(m_TitleLabel->GetFrame(0.0f, Angle{}),
                  titleTransform,
                  kTextSpritePriority),
        "Failed to queue title sprite");

    GG_CHECKB(m_Renderer.QueueSprite(m_PressAnyLabel->GetFrame(0.0f, Angle{}),
                  pressAnyTransform,
                  kTextSpritePriority),
        "Failed to queue press any sprite");

    return Result<>::Ok;
}

Result<>
Game::RenderScore()
{
    GG_CHECKB(m_ScoreLabel, "Score sprite not available");

    const glm::vec2& camPos = m_Caretakers[0].GetTransform().Pos;
    const SpriteFrame spriteFrame = m_ScoreLabel->GetFrame(0.0f, Angle{});

    // Position in the upper left corner.
    glm::vec2 normScorePos =
        glm::vec2{ spriteFrame.GetSize() } / glm::vec2{ m_Renderer.GetLogicalDisplaySize() };

    // Offset a bit because the font renderer leaves alot of empty space around the glyphs.
    normScorePos -= normScorePos * glm::vec2{ 0.25f, 0.25f };
    const glm::vec2 scorePos = CalcLabelPos(m_Renderer, camPos, normScorePos, spriteFrame);

    const Transform2D scoreTransform //
        {
            .Pos = scorePos,
            .Rot = Angle{},
            .Scale = 1.0f,
        };

    GG_CHECKB(m_Renderer.QueueSprite(m_ScoreLabel->GetFrame(0.0f, Angle{}),
                  scoreTransform,
                  kTextSpritePriority),
        "Failed to queue score sprite");

    return Result<>::Ok;
}

Result<>
Game::Render()
{
    for(Renderable& renderable : m_Renderables)
    {
        GG_CHECK(renderable.Render(m_Renderer));

        if(m_DebugDraw)
        {
            const SpriteFrame& spriteFrame = renderable.GetSpriteFrame();
            const Transform2D& transform = renderable.GetTransform();
            QueueFrameRect(spriteFrame, transform);
            QueueCollisionRects(spriteFrame, transform);
        }
    }

    return Result<>::Ok;
}

void
Game::QueueFrameRect(const SpriteFrame& spriteFrame, const Transform2D& transform)
{
    static constexpr glm::vec4 kYellow{ 1, 1, 0, 1 };

    const Rectf drawRect =
        (Rectf{ spriteFrame.GetSize() } - spriteFrame.GetPivot()) * transform.Scale;

    if(!m_Renderer.QueueRectangle(drawRect, transform, kYellow))
    {
        GG_ERROR("Failed to queue rectangle for prop");
    }
}

void
Game::QueueCollisionRects(const SpriteFrame& spriteFrame, const Transform2D& transform)
{
    static constexpr glm::vec4 kMagenta{ 1, 0, 1, 1 };

    for(const Rectf colRect : spriteFrame.GetCollisionRects())
    {
        const Rectf drawRect = colRect * transform.Scale;

        if(!m_Renderer.QueueRectangle(drawRect, transform, kMagenta))
        {
            GG_ERROR("Failed to queue rectangle for prop collision rect");
            break;
        }
    }
}

namespace
{

/// Projects a rectangle from object space to screen space.
Rectf
ProjectRect(const Rectf& rect,
    const Transform2D& transform,
    const glm::mat2x2& proj,
    const glm::vec2 pixelScale)
{
    Rectf rs = rect * transform.Scale;
    rs += proj * transform.Pos * pixelScale;
    return rs;
}

} // namespace

void
Game::CheckCollisions()
{
    const float cellPixPerSide = static_cast<float>(m_Renderer.GetCellPixelsPerSide());

    // Y flip the projected map coords to convert from map space +Y up/North to screen space +Y
    // down.
    const glm::vec2 pixelScale = glm::vec2(1, -1) * cellPixPerSide;

    const glm::mat2x2& proj = m_Renderer.GetProjectionMatrix();

    Caretaker& caretaker = GetCaretaker();

    const Collidable ctCollidable(GetCaretaker());

    // Project collision bounds into screen space
    const Rectf ctBounds = ProjectRect(ctCollidable.GetCollisionBounds(),
        ctCollidable.GetTransform(),
        proj,
        pixelScale);

    for(const Collidable& otherCollidable : m_Collidables)
    {
        // Project the other collidable's collision bounds into screen space
        const Rectf otherBounds = ProjectRect(otherCollidable.GetCollisionBounds(),
            otherCollidable.GetTransform(),
            proj,
            pixelScale);

        // FIXME(KB) - not needed if both colliders only have one collision rect

        // Check the union of the collision bounds first before checking individual rects
        if(!ctBounds.Intersects(otherBounds))
        {
            continue;
        }

        float penDepth = std::numeric_limits<float>::max();
        glm::vec2 collisionNormal;
        // Entity that was hit
        std::optional<EntityId> otherHitId;

        for(const Rectf& ctColRect : ctCollidable.GetCollisionRects())
        {
            const Rectf ctRect =
                ProjectRect(ctColRect, ctCollidable.GetTransform(), proj, pixelScale);

            for(const Rectf& otherColRect : otherCollidable.GetCollisionRects())
            {
                const Rectf otherRect =
                    ProjectRect(otherColRect, otherCollidable.GetTransform(), proj, pixelScale);

                if(ctRect.Intersects(otherRect))
                {
                    // Penetration depth for the collision
                    const float depthR = otherRect.Right() - ctRect.Left();
                    const float depthL = ctRect.Right() - otherRect.Left();
                    const float depthT = ctRect.Bottom() - otherRect.Top();
                    const float depthB = otherRect.Bottom() - ctRect.Top();

                    const float minDepth = std::min({ depthR, depthL, depthT, depthB });
                    if(minDepth <= 0 || minDepth >= penDepth)
                    {
                        // Skip if this is not the closest collision
                        // or if the penetration depth is zero/negative
                        continue;
                    }

                    penDepth = minDepth;
                    if(minDepth == depthR)
                    {
                        // Right collision
                        collisionNormal = glm::vec2(1, 0);
                    }
                    else if(minDepth == depthL)
                    {
                        // Left collision
                        collisionNormal = glm::vec2(-1, 0);
                    }
                    else if(minDepth == depthT)
                    {
                        // Top collision
                        collisionNormal = glm::vec2(0, -1);
                    }
                    else if(minDepth == depthB)
                    {
                        // Bottom collision
                        collisionNormal = glm::vec2(0, 1);
                    }

                    // Unproject the collision normal.
                    collisionNormal = glm::inverse(proj) * collisionNormal;

                    otherHitId = otherCollidable.GetEntityId();
                }
            }
        }

        if(otherHitId)
        {
            caretaker.OnCollided(*this, *otherHitId, collisionNormal, penDepth);
        }
    }
}

Result<>
Game::CommitSpawnQueue()
{
    for(Spawnable& spawnable : m_SpawnQueue)
    {
        auto result = std::visit(
            [this](auto& entity) -> Result<EntityId>
            {
                if constexpr(std::is_same_v<std::decay_t<decltype(entity)>, Caretaker>)
                {
                    auto& newEntity = m_Caretakers.emplace_back(std::move(entity));

                    auto fail = GG_DEFER
                    {
                        m_Caretakers.pop_back();
                    };

                    GG_CHECKB(AddRenderable(Renderable(newEntity)),
                        "Failed to add caretaker to renderables");
                    GG_CHECKB(AddTickable(Tickable(newEntity)),
                        "Failed to add caretaker to tickables");

                    // Don't add the caretaker to collidables.

                    fail.cancel();

                    return newEntity.GetEntityId();
                }
                else if constexpr(std::is_same_v<std::decay_t<decltype(entity)>, Prop>)
                {
                    auto& newEntity = m_Props.emplace_back(std::move(entity));

                    auto fail = GG_DEFER
                    {
                        m_Props.pop_back();
                    };

                    GG_CHECKB(AddRenderable(Renderable(newEntity)),
                        "Failed to add prop to renderables");
                    GG_CHECKB(AddTickable(Tickable(newEntity)), "Failed to add prop to tickables");
                    GG_CHECKB(AddCollidable(Collidable(newEntity)),
                        "Failed to add prop to collidables");

                    fail.cancel();

                    return newEntity.GetEntityId();
                }
                else if constexpr(std::is_same_v<std::decay_t<decltype(entity)>, LostSoul>)
                {
                    auto& newEntity = m_LostSouls.emplace_back(std::move(entity));

                    auto fail = GG_DEFER
                    {
                        m_LostSouls.pop_back();
                    };

                    GG_CHECKB(AddRenderable(Renderable(newEntity)),
                        "Failed to add lost soul to renderables");
                    GG_CHECKB(AddTickable(Tickable(newEntity)),
                        "Failed to add lost soul to tickables");
                    GG_CHECKB(AddCollidable(Collidable(newEntity)),
                        "Failed to add lost soul to collidables");

                    fail.cancel();

                    return newEntity.GetEntityId();
                }
                else if constexpr(std::is_same_v<std::decay_t<decltype(entity)>, Tombstone>)
                {
                    auto& newEntity = m_Tombstones.emplace_back(std::move(entity));

                    auto fail = GG_DEFER
                    {
                        m_Tombstones.pop_back();
                    };

                    GG_CHECKB(AddRenderable(Renderable(newEntity)),
                        "Failed to add tombstone to renderables");
                    GG_CHECKB(AddTickable(Tickable(newEntity)),
                        "Failed to add tombstone to tickables");
                    GG_CHECKB(AddCollidable(Collidable(newEntity)),
                        "Failed to add tombstone to collidables");

                    fail.cancel();

                    return newEntity.GetEntityId();
                }
                else if constexpr(std::is_same_v<std::decay_t<decltype(entity)>, ScorePopup>)
                {
                    auto& newEntity = m_ScorePopups.emplace_back(std::move(entity));

                    auto fail = GG_DEFER
                    {
                        m_ScorePopups.pop_back();
                    };

                    GG_CHECKB(AddRenderable(Renderable(newEntity)),
                        "Failed to add score popup to renderables");
                    GG_CHECKB(AddTickable(Tickable(newEntity)),
                        "Failed to add score popup to tickables");

                    fail.cancel();

                    return newEntity.GetEntityId();
                }
                else
                {
                    static_assert(false, "Unhandled spawnable type");
                }
            },
            spawnable);

        GG_VERIFYB(result, "Failed to spawn entity");
    }
    m_SpawnQueue.clear();
    return Result<>::Ok;
}

void
Game::CommitDespawnQueues()
{
    for(const EntityId idToDespawn : m_DespawnQueue)
    {
        bool found = false;

        for(ScorePopup& scorePopup : m_ScorePopups)
        {
            if(scorePopup.GetEntityId() != idToDespawn)
            {
                continue;
            }

            found = true;

            GG_VERIFYB(RemoveRenderable(scorePopup.GetEntityId()), "Failed to remove renderable");
            GG_VERIFYB(RemoveTickable(scorePopup.GetEntityId()), "Failed to remove tickable");

            if(idToDespawn != m_ScorePopups.back().GetEntityId())
            {
                const EntityId movedEntityId = m_ScorePopups.back().GetEntityId();

                // Find the renderable and tickable corresponding to the moved entity
                auto itRenderable =
                    std::ranges::find(m_Renderables, movedEntityId, &Renderable::GetEntityId);

                auto itTickable =
                    std::ranges::find(m_Tickables, movedEntityId, &Tickable::GetEntityId);

                // Move the entity
                scorePopup = std::move(m_ScorePopups.back());

                // Remap the renderable and tickable to the moved entity

                if(GG_VERIFY(itRenderable != m_Renderables.end(),
                       "Failed to find renderable for lost soul"))
                {
                    *itRenderable = Renderable(scorePopup);
                }

                if(GG_VERIFY(itTickable != m_Tickables.end(),
                       "Failed to find tickable for lost soul"))
                {
                    *itTickable = Tickable(scorePopup);
                }
            }

            m_ScorePopups.pop_back();
            break;
        }

        if(!found)
        {
            for(LostSoul& lostSoul : m_LostSouls)
            {
                if(lostSoul.GetEntityId() != idToDespawn)
                {
                    continue;
                }

                GG_ASSERT_ONLY(found = true;);

                GG_VERIFYB(RemoveRenderable(lostSoul.GetEntityId()), "Failed to remove renderable");
                GG_VERIFYB(RemoveTickable(lostSoul.GetEntityId()), "Failed to remove tickable");
                GG_VERIFYB(RemoveCollidable(lostSoul.GetEntityId()), "Failed to remove collidable");

                if(idToDespawn != m_LostSouls.back().GetEntityId())
                {
                    const EntityId movedEntityId = m_LostSouls.back().GetEntityId();

                    // Find the renderable, tickable, and collidable corresponding to the moved
                    // entity
                    auto itRenderable =
                        std::ranges::find(m_Renderables, movedEntityId, &Renderable::GetEntityId);

                    auto itTickable =
                        std::ranges::find(m_Tickables, movedEntityId, &Tickable::GetEntityId);

                    auto itCollidable =
                        std::ranges::find(m_Collidables, movedEntityId, &Collidable::GetEntityId);

                    // Move the entity
                    lostSoul = std::move(m_LostSouls.back());

                    // Remap the renderable, tickable, and collidable to the moved entity

                    if(GG_VERIFY(itRenderable != m_Renderables.end(),
                           "Failed to find renderable for lost soul"))
                    {
                        *itRenderable = Renderable(lostSoul);
                    }

                    if(GG_VERIFY(itTickable != m_Tickables.end(),
                           "Failed to find tickable for lost soul"))
                    {
                        *itTickable = Tickable(lostSoul);
                    }

                    if(GG_VERIFY(itCollidable != m_Collidables.end(),
                           "Failed to find collidable for lost soul"))
                    {
                        *itCollidable = Collidable(lostSoul);
                    }
                }

                m_LostSouls.pop_back();
                break;
            }
        }

        GG_ASSERT(found, "Failed to find entity to despawn");
    }
    m_DespawnQueue.clear();
}