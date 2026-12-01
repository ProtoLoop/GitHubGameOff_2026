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

#include <algorithm>
#include <cmath>
#include <format>
#include <glm/ext/vector_float2.hpp>
#include <string_view>

namespace
{

constexpr const std::string_view kFontName_MainFont{ "Eater" };
constexpr const std::string_view kFontName_ScoreFont{ "Henny_Penny" };

constexpr float kLargeFontSize{ 128 };
constexpr float kLargeOutlineThickness{ 10.0f };

constexpr float kMediumFontSize{ 64 };
constexpr float kMediumOutlineThickness{ 5.0f };

constexpr glm::vec4 kTextColor{ Colors::kPaleLavender };

constexpr const std::string_view kTitleText{ "Graveyard Shift" };
constexpr const std::string_view kStartText{ "Start" };
constexpr const std::string_view kTryAgainText{ "Try Again" };
constexpr const std::string_view kContinueText{ "Continue" };
constexpr const std::string_view kScorePopupText{ "+1" };

constexpr uint32_t kTextSpritePriority{ 100 };

// Duration of the pre-match phase where "Night X" is displayed.
constexpr float kPreMatchDuration{ 2.0f };
constexpr float kPreMatchFadeDuration = kPreMatchDuration / 2;

// Small delay after the end of match before showing the post-match screen.

// Delay when the match was won.
constexpr float kEndOfMatchWinnerDelay{ 1.5f };

// Delay when the match was lost.  More time to show the lost soul flame outs.
constexpr float kEndOfMatchLoserDelay{ 3.0f };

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
        kLargeFontSize,
        kTextColor,
        kLargeOutlineThickness);
}

Result<Sprite>
CreateConfirmationPromptLabel(const Level& level, Renderer& renderer, const std::string_view text)
{
    return CreateTextSprite(level,
        renderer,
        kFontName_MainFont,
        text,
        kMediumFontSize,
        kTextColor,
        kMediumOutlineThickness);
}

Result<Sprite>
CreatePreMatchLabel(const Level& level, Renderer& renderer, const uint32_t levelNumber)
{
    char buffer[64]; // NOLINT
    auto [end, len] = std::format_to_n(&buffer[0], sizeof(buffer), "Night {}", levelNumber);

    const std::string_view text(&buffer[0], static_cast<size_t>(len));

    return CreateTextSprite(level,
        renderer,
        kFontName_MainFont,
        text,
        kMediumFontSize,
        kTextColor,
        kMediumOutlineThickness);
}

Result<Sprite>
CreateMatchTimerLabel(const Level& level, Renderer& renderer, const uint32_t time)
{
    char buffer[64]; // NOLINT
    auto [end, len] = std::format_to_n(&buffer[0], sizeof(buffer), "{}", time);

    const std::string_view text(&buffer[0], static_cast<size_t>(len));

    return CreateTextSprite(level,
        renderer,
        kFontName_ScoreFont,
        text,
        kMediumFontSize,
        kTextColor,
        kMediumOutlineThickness);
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
        kMediumFontSize,
        kTextColor,
        kMediumOutlineThickness);
}

Result<Sprite>
CreatePostMatchLabel(const Level& level, Renderer& renderer, const std::string_view text)
{
    return CreateTextSprite(level,
        renderer,
        kFontName_MainFont,
        text,
        kLargeFontSize,
        kTextColor,
        kLargeOutlineThickness);
}

Result<Sprite>
CreateScorePopupLabel(const Level& level, Renderer& renderer)
{
    return CreateTextSprite(level,
        renderer,
        kFontName_ScoreFont,
        kScorePopupText,
        kMediumFontSize,
        kTextColor,
        kMediumOutlineThickness);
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

Game::Game(
    Input& input, std::unique_ptr<Renderer>&& renderer, std::unique_ptr<AudioPlayer>&& audioPlayer)
    : m_FileFetcher(std::make_unique<FileFetcher>()),
      m_Renderer(std::move(renderer)),
      m_AudioPlayer(std::move(audioPlayer)),
      m_Input(&input)
{
}

// These are defined in the .cpp so the .h doesn't need to have
// a concrete definition of types like AmbientAudio, which is forward3
// declared in the header.
Game::~Game() = default;
Game::Game(Game&&) noexcept = default;

Result<Game>
Game::Create(
    Input& input, std::unique_ptr<Renderer>&& renderer, std::unique_ptr<AudioPlayer>&& audioPlayer)
{
    return Game(input, std::move(renderer), std::move(audioPlayer));
}

Result<>
Game::Begin()
{
    GG_CHECKB(m_Stage == Stage::None, "Game has already begun");

    GG_CHECKB(EnterParsingLevel(), "Failed to enter parsing level");

    return Result<>::Ok;
}

LostSoul*
Game::TryGetLostSoul(const EntityId entityId)
{
    auto it = std::ranges::find(m_LevelState->m_LostSoulPool.GetLiveList(),
        entityId,
        &LostSoul::GetEntityId);
    if(it != m_LevelState->m_LostSoulPool.GetLiveList().end())
    {
        return *it;
    }
    return nullptr;
}

Tombstone*
Game::TryGetTombstone(const EntityId entityId)
{
    auto it = std::ranges::find(m_LevelState->m_TombstonePool.GetLiveList(),
        entityId,
        &Tombstone::GetEntityId);
    if(it != m_LevelState->m_TombstonePool.GetLiveList().end())
    {
        return *it;
    }
    return nullptr;
}

void
Game::AddOneToScore()
{
    GG_ASSERT(m_LevelState->m_Score < m_LevelState->m_TargetScore,
        "Score exceeds total score: {}/{}",
        m_LevelState->m_Score,
        m_LevelState->m_TargetScore);

    ++m_LevelState->m_Score;

    auto scoreLabelResult = CreateScoreLabel(*m_LevelState->m_Level,
        *m_Renderer,
        m_LevelState->m_Score,
        m_LevelState->m_TargetScore);

    if(GG_VERIFYB(scoreLabelResult, "Failed to create score label"))
    {
        m_LevelState->m_ScoreLabel = std::move(*scoreLabelResult);
    }
}

Result<EntityId>
Game::QueueSpawnAmbientAudio()
{
    GG_CHECKB(m_LevelState->m_AmbientAudioPool.size() < m_LevelState->m_AmbientAudioPool.capacity(),
        "Maximum number of ambient audio reached");

    GG_TRYB(ambientAudio,
        m_LevelState->m_AmbientAudioPool.Create(*this),
        "Failed to create ambient audio");

    m_LevelState->m_SpawnQueue.emplace_back(ambientAudio);

    return ambientAudio->GetEntityId();
}

Result<EntityId>
Game::QueueSpawnCaretaker(const Transform2D& transform)
{
    GG_CHECKB(m_LevelState->m_CaretakerPool.size() < m_LevelState->m_CaretakerPool.capacity(),
        "Maximum number of caretakers reached");

    GG_TRYB(caretaker, m_LevelState->m_CaretakerPool.Create(*this), "Failed to create caretaker");

    caretaker->SetTransform(transform);

    m_LevelState->m_SpawnQueue.emplace_back(caretaker);

    return caretaker->GetEntityId();
}

Result<EntityId>
Game::QueueSpawnProp(const std::string_view spriteName, const Transform2D& transform)
{
    GG_CHECKB(m_LevelState->m_PropPool.size() < m_LevelState->m_PropPool.capacity(),
        "Maximum number of props reached");

    auto spriteResult = m_LevelState->m_Level->GetSprite(spriteName);
    GG_CHECKB(spriteResult, "Failed to get sprite: {}", spriteName);

    auto spriteInstanceResult = spriteResult->CreateInstance();
    GG_CHECKB(spriteInstanceResult, "Failed to create sprite instance for {}", spriteName);

    Prop* prop = m_LevelState->m_PropPool.Construct(*spriteInstanceResult, transform);

    m_LevelState->m_SpawnQueue.emplace_back(prop);

    return prop->GetEntityId();
}

Result<EntityId>
Game::QueueSpawnTombstone(const std::string_view spriteName, const Transform2D& transform)
{
    GG_CHECKB(m_LevelState->m_TombstonePool.size() < m_LevelState->m_TombstonePool.capacity(),
        "Maximum number of tombstones reached");

    GG_TRYB(tombstone,
        m_LevelState->m_TombstonePool.Create(*this, spriteName),
        "Failed to create tombstone: {}",
        spriteName);

    tombstone->SetTransform(transform);

    m_LevelState->m_SpawnQueue.emplace_back(tombstone);

    return tombstone->GetEntityId();
}

Result<EntityId>
Game::QueueSpawnLostSoul(const Transform2D& transform, const EntityId tombstoneEntityId)
{
    GG_CHECKB(m_LevelState->m_LostSoulPool.size() < m_LevelState->m_LostSoulPool.capacity(),
        "Maximum number of lost souls reached");

    GG_TRYB(lostSoul,
        m_LevelState->m_LostSoulPool.Create(*this, tombstoneEntityId),
        "Failed to create lost soul");

    lostSoul->SetTransform(transform);

    m_LevelState->m_SpawnQueue.emplace_back(lostSoul);

    return lostSoul->GetEntityId();
}

Result<EntityId>
Game::QueueSpawnScorePopup(const Transform2D& transform)
{
    GG_CHECKB(m_LevelState->m_ScorePopupPool.size() < m_LevelState->m_ScorePopupPool.capacity(),
        "Maximum number of score popups reached");

    GG_TRYB(scorePopup,
        m_LevelState->m_ScorePopupPool.Create(*this, *m_LevelState->m_ScorePopupLabel),
        "Failed to create score popup");

    scorePopup->SetTransform(transform);

    m_LevelState->m_SpawnQueue.emplace_back(scorePopup);

    return scorePopup->GetEntityId();
}

Result<>
Game::QueueDespawn(const EntityId entityId)
{
    const bool isInQueue = std::ranges::contains(m_LevelState->m_DespawnQueue, entityId);

    if(isInQueue)
    {
        return Result<>::Ok;
    }

    m_LevelState->m_DespawnQueue.push_back(entityId);

    return Result<>::Ok;
}

Result<>
Game::Tick(const float deltaTime)
{
    // On error the stage is set to Stopped to prevent further processing.
    auto stopOnError = GG_DEFER
    {
        m_Stage = Stage::Stopped;
    };

    switch(m_Stage)
    {
        case Stage::None:
            GG_CHECKB(false, "Game is not in a valid stage");
            break;

        case Stage::ParsingLevel:
            GG_CHECK(TickParsingLevel(deltaTime));
            break;

        case Stage::LoadingLevel:
            GG_CHECK(TickLoadingLevel(deltaTime));
            break;

        case Stage::PreGame:
            GG_CHECK(TickPreGame(deltaTime));
            break;

        case Stage::TitleScreen:
            GG_CHECK(TickTitleScreen(deltaTime));
            break;

        case Stage::PreMatchScreen:
            GG_CHECK(TickPreMatchScreen(deltaTime));
            break;

        case Stage::Running:
            GG_CHECK(TickRunning(deltaTime));
            break;

        case Stage::PostMatchScreen:
            GG_CHECK(TickPostMatchScreen(deltaTime));
            break;

        case Stage::Stopped:
            GG_ERROR("Game is stopped");
            return Result<>::Error;
            break;
    }

    if(m_LevelState)
    {
        GG_CHECK(Render());

        GG_CHECK(m_AudioPlayer->Tick(deltaTime));
    }

    stopOnError.cancel();

    return Result<>::Ok;
}

float
Game::GetMatchTimeRemaining() const
{
    if(!m_LevelState)
    {
        return 0.0f;
    }

    return m_LevelState->m_MatchTimer.GetRemaining();
}

void
Game::ToggleDebugDraw()
{
    m_DebugDraw = !m_DebugDraw;
}

// private:

Result<>
Game::NextLevel()
{
    if(GG_VERIFYB(Stage::PostMatchScreen == m_Stage,
           "NextLevel called when not in post match screen"))
    {
        const bool won = m_LevelState->m_Score >= m_LevelState->m_TargetScore;

        if(won)
        {
            m_CurrentLevel = m_CurrentLevel + 1;
            if(m_CurrentLevel >= kNumLevels)
            {
                m_CurrentLevel = 0;
            }
        }

        GG_CHECK(EnterParsingLevel());
    }

    return Result<>::Ok;
}

Result<>
Game::EnterParsingLevel()
{
    // Despawn all entities before resetting the level state.
    if(m_LevelState)
    {
        for(const auto& liveEntity : m_LevelState->m_LiveEntities)
        {
            GG_VERIFYB(QueueDespawn(liveEntity.id),
                "Failed to queue despawn for entity: {}",
                liveEntity.id);
        }
        CommitDespawnQueue();
    }

    m_LevelState.reset();

    constexpr size_t kLevelNameBufSize = 256;
    char levelPathBuf[kLevelNameBufSize];

    auto result =
        std::format_to_n(&levelPathBuf[0], kLevelNameBufSize, "/level{}.json", m_CurrentLevel + 1);

    const std::string_view levelPath{ &levelPathBuf[0], static_cast<size_t>(result.size) };

    m_LevelParser = LevelParser::Fetch(levelPath, *m_FileFetcher);
    GG_CHECKB(m_LevelParser, "Failed to create level parser");

    m_Stage = Stage::ParsingLevel;

    return Result<>::Ok;
}

Result<>
Game::EnterLoadingLevel()
{
    m_LevelLoader = LevelLoader::Load(m_ParsedLevel->GetLevelDef(),
        *m_FileFetcher,
        *m_Renderer,
        *m_AudioPlayer);

    GG_CHECKB(m_LevelLoader, "Failed to create level loader");

    m_Stage = Stage::LoadingLevel;

    return Result<>::Ok;
}

Result<>
Game::EnterPreGame()
{
    GG_CHECK(QueueSpawnAmbientAudio(), "Failed to spawn ambient audio");

    if(!m_ShowedTitleScreen)
    {
        m_ShowedTitleScreen = true;
        GG_CHECKB(EnterTitleScreen(), "Failed to enter title screen");
    }
    else
    {
        GG_CHECKB(EnterPreMatchScreen(), "Failed to enter pre match screen");
    }

    return Result<>::Ok;
}

Result<>
Game::EnterTitleScreen()
{
    auto titleLabelResult = CreateTitleLabel(*m_LevelState->m_Level, *m_Renderer);
    GG_CHECKB(titleLabelResult, "Failed to create title label");
    m_LevelState->m_TitleLabel = std::move(*titleLabelResult);

    auto confLabelResult =
        CreateConfirmationPromptLabel(*m_LevelState->m_Level, *m_Renderer, kStartText);
    GG_CHECKB(confLabelResult, "Failed to create confirmation prompt label");
    m_LevelState->m_ConfirmationPromptLabel = std::move(*confLabelResult);

    // Clear input that might have accumulated during loading.
    m_Input->Reset();

    m_Stage = Stage::TitleScreen;

    return Result<>::Ok;
}

Result<>
Game::EnterPreMatchScreen()
{
    auto labelResult = CreatePreMatchLabel(*m_LevelState->m_Level, *m_Renderer, m_CurrentLevel + 1);
    GG_CHECKB(labelResult, "Failed to create pre match label");
    m_LevelState->m_PreMatchLabel = std::move(*labelResult);

    m_PreMatchTimer.Start(kPreMatchDuration);

    // Clear input left over from post match screen.
    m_Input->Reset();

    m_Stage = Stage::PreMatchScreen;

    return Result<>::Ok;
}

Result<>
Game::EnterRunning()
{
    GG_CHECKB(QueueSpawnCaretaker(Transform2D{}), "Failed to spawn caretaker");

    GG_ASSERT(m_ParsedLevel.has_value());

    const LevelDef& levelDef = m_ParsedLevel->GetLevelDef();

    // Spawn props
    for(const PropInstanceDef& propDef : levelDef.PropInstDefs)
    {
        const auto propTypeDefResult = levelDef.GetPropTypeDef(propDef.TypeName);
        GG_CHECK(propTypeDefResult, "Failed to get prop type definition for {}", propDef.TypeName);

        Transform2D transform = propDef.Transform;

        // Default scale is set on the type definition.
        // It can be overridden by the instance definition.
        transform.Scale = propDef.OptScale.value_or(propTypeDefResult->Scale);

        GG_CHECK(QueueSpawnProp(propTypeDefResult->SpriteName, transform),
            "Failed to spawn prop: {}",
            propTypeDefResult->SpriteName);
    }

    m_LevelState->m_TargetScore = 0;

    // Spawn actors
    for(const ActorInstanceDef& actorDef : levelDef.ActorInstDefs)
    {
        const auto actorTypeDefResult = levelDef.GetActorTypeDef(actorDef.TypeName);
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
            ++m_LevelState->m_TargetScore;
        }
    }

    auto scoreLabelResult = CreateScoreLabel(*m_LevelState->m_Level,
        *m_Renderer,
        m_LevelState->m_Score,
        m_LevelState->m_TargetScore);
    GG_CHECKB(scoreLabelResult, "Failed to create score label");

    m_LevelState->m_ScoreLabel = std::move(*scoreLabelResult);

    auto scorePopupResult = CreateScorePopupLabel(*m_LevelState->m_Level, *m_Renderer);
    GG_CHECKB(scorePopupResult, "Failed to create score popup label");

    m_LevelState->m_ScorePopupLabel = std::move(*scorePopupResult);

    m_LevelState->m_MatchTimerValue = static_cast<uint32_t>(kMatchDurations[m_CurrentLevel]);
    m_LevelState->m_MatchTimer.Start(kMatchDurations[m_CurrentLevel]);
    auto timerLabelResult =
        CreateMatchTimerLabel(*m_LevelState->m_Level, *m_Renderer, m_LevelState->m_MatchTimerValue);
    GG_CHECKB(timerLabelResult, "Failed to create timer label");

    m_LevelState->m_MatchTimerLabel = std::move(*timerLabelResult);

    // Release the parsed level as it is no longer needed.
    m_ParsedLevel.reset();

    // Use the same RNG seed and stream for the each level.
    m_Rng = Random(m_CurrentLevel, m_CurrentLevel);

    m_Stage = Stage::Running;

    return Result<>::Ok;
}

Result<>
Game::EnterPostMatchScreen()
{
    char buffer[256]; // NOLINT
    auto [end, len] = std::format_to_n(&buffer[0],
        sizeof(buffer),
        "{}/{} Souls Saved",
        m_LevelState->m_Score,
        m_LevelState->m_TargetScore);

    const std::string_view text(&buffer[0], static_cast<size_t>(len));

    auto labelResult = CreatePostMatchLabel(*m_LevelState->m_Level, *m_Renderer, text);
    GG_CHECKB(labelResult, "Failed to create post match label");
    m_LevelState->m_PostMatchLabel = std::move(*labelResult);

    const bool won = m_LevelState->m_Score >= m_LevelState->m_TargetScore;

    const std::string_view confText = won ? kContinueText : kTryAgainText;

    auto confLabelResult =
        CreateConfirmationPromptLabel(*m_LevelState->m_Level, *m_Renderer, confText);
    GG_CHECKB(confLabelResult, "Failed to create confirmation prompt label");
    m_LevelState->m_ConfirmationPromptLabel = std::move(*confLabelResult);

    m_Stage = Stage::PostMatchScreen;

    return Result<>::Ok;
}

Result<>
Game::TickParsingLevel(float /*deltaTime*/)
{
    GG_CHECKB(m_LevelParser, "Level parser not initialized");
    GG_CHECKB(m_LevelParser->Update(), "Failed to update level parser");

    if(!m_LevelParser->IsPending())
    {
        auto parsedResult = m_LevelParser->Take();
        GG_CHECKB(parsedResult, "Failed to take parsed level from parser");

        m_ParsedLevel = std::move(*parsedResult);

        GG_CHECKB(EnterLoadingLevel(), "Failed to enter loading level");

        // Free resources.
        m_LevelParser.Reset();
    }

    return Result<>::Ok;
}

Result<>
Game::TickLoadingLevel(float /*deltaTime*/)
{
    GG_CHECKB(m_LevelLoader, "Level loader not initialized");
    GG_CHECKB(m_LevelLoader->Update(), "Failed to update level loader");

    if(!m_LevelLoader->IsPending())
    {
        m_LevelState = std::make_unique<LevelState>();

        m_LevelState->m_Level = m_LevelLoader->Take();
        GG_CHECKB(m_LevelState->m_Level, "Failed to take level from loader");

        GG_CHECKB(EnterPreGame(), "Failed to enter pre game");

        // Free resources.
        m_LevelLoader.Reset();
    }

    return Result<>::Ok;
}

Result<>
// NOLINTNEXTLINE(readability-convert-member-functions-to-static)
Game::TickPreGame(float /*deltaTime*/)
{
    GG_ASSERT(false, "Pre-game logic not implemented");

    return Result<>::Ok;
}

Result<>
Game::TickTitleScreen(float /*deltaTime*/)
{
    // Any key or mouse button press will start the game.

    if(m_Input->WasAnyPressed())
    {
        GG_CHECKB(EnterPreMatchScreen(), "Failed to enter pre match screen");
    }
    else
    {
        GG_CHECK(RenderTitle());
        GG_CHECK(RenderConfirmationPrompt());
    }

    return Result<>::Ok;
}

Result<>
Game::TickPreMatchScreen(float deltaTime)
{
    GG_CHECK(RenderPreMatch());

    m_PreMatchTimer.Tick(deltaTime);

    if(m_PreMatchTimer.IsExpired())
    {
        GG_CHECKB(EnterRunning(), "Failed to enter running stage");
    }

    return Result<>::Ok;
}

Result<>
Game::TickRunning(float deltaTime)
{
    GG_CHECK(CommitSpawnQueue());
    CommitDespawnQueue();

    if(deltaTime > kMaxDeltaTime)
    {
        m_TimeAccum += kMaxDeltaTime;
    }
    else
    {
        m_TimeAccum += deltaTime;
    }

    bool debugEndLevel{ false };

    while(m_TimeAccum >= kFrameDuration)
    {
        m_Input->Update();
        m_TimeAccum -= kFrameDuration;
        GG_CHECK(TickEntities(kFrameDuration));

        if(float value{}; m_Input->IsTriggered(Input::ActionId::DebugDraw, value))
        {
            ToggleDebugDraw();
        }

        if(float value{}; m_Input->IsTriggered(Input::ActionId::DebugEndLevel, value))
        {
            // Defer ending the level until finished ticking.
            debugEndLevel = true;
        }

        m_Input->Reset();
    }

    if(debugEndLevel)
    {
        // GG_VERIFYB(NextLevel(), "Failed to go to next level");
        GG_VERIFYB(EnterPostMatchScreen(), "Failed to end level");

        // Skip the rest of the tick and go to the next level immediately.

        return Result<>::Ok;
    }

    CheckCollisions();

    const Caretaker& caretaker = GetCaretaker();

    m_Renderer->SetCameraPos(caretaker.GetPos());

    if(!m_LevelState->m_MatchEnded)
    {
        GG_CHECK(TickMatchTimer(deltaTime));
    }

    GG_CHECK(RenderScore());
    GG_CHECK(RenderMatchTimer());

    if(m_LevelState->m_Score >= m_LevelState->m_TargetScore && !m_LevelState->m_MatchEnded)
    {
        m_LevelState->m_MatchEnded = true;
        m_LevelState->m_EndOfMatchDelayTimer.Start(kEndOfMatchWinnerDelay);
    }
    else if(m_LevelState->m_MatchTimer.IsExpired() && !m_LevelState->m_MatchEnded)
    {
        m_LevelState->m_MatchEnded = true;
        m_LevelState->m_EndOfMatchDelayTimer.Start(kEndOfMatchLoserDelay);
    }
    else if(m_LevelState->m_MatchEnded)
    {
        // Delay before entering the post-match screen after reaching the target score.
        m_LevelState->m_EndOfMatchDelayTimer.Tick(deltaTime);
        if(m_LevelState->m_EndOfMatchDelayTimer.IsExpired())
        {
            GG_CHECKB(EnterPostMatchScreen(), "Failed to enter post match screen");
        }
    }

    return Result<>::Ok;
}

Result<>
Game::TickPostMatchScreen(float /*deltaTime*/)
{
    // Any key or mouse button press will go to the next level.

    if(m_Input->WasAnyPressed())
    {
        GG_CHECKB(NextLevel(), "Failed to go to next level");
    }
    else
    {
        GG_CHECK(RenderPostMatch());
        GG_CHECK(RenderConfirmationPrompt());
    }

    return Result<>::Ok;
}

Result<>
Game::TickMatchTimer(float deltaTime)
{
    m_LevelState->m_MatchTimer.Tick(deltaTime);

    const uint32_t timeRemaining =
        static_cast<uint32_t>(std::ceil(m_LevelState->m_MatchTimer.GetRemaining()));

    if(timeRemaining < m_LevelState->m_MatchTimerValue)
    {
        while(timeRemaining < m_LevelState->m_MatchTimerValue)
        {
            m_LevelState->m_MatchTimerValue--;
        }

        auto timerLabelResult = CreateMatchTimerLabel(*m_LevelState->m_Level,
            *m_Renderer,
            m_LevelState->m_MatchTimerValue);
        GG_CHECKB(timerLabelResult, "Failed to create timer label");

        m_LevelState->m_MatchTimerLabel = std::move(*timerLabelResult);
    }

    return Result<>::Ok;
}

Result<>
Game::TickEntities(float deltaTime)
{
    for(Tickable& tickable : m_LevelState->m_Tickables)
    {
        GG_CHECK(tickable.Tick(deltaTime, *this));
    }

    return Result<>::Ok;
}

Result<>
Game::AddSpawnable(Spawnable spawnable)
{
    GG_CHECKB(m_LevelState->m_Spawnables.size() < m_LevelState->m_Spawnables.capacity(),
        "Max spawnables reached");

    GG_CHECK(spawnable.OnSpawn(*this));

    m_LevelState->m_Spawnables.push_back(spawnable);

    return Result<>::Ok;
}

void
Game::RemoveSpawnable(EntityId entityId)
{
    auto it = std::ranges::find(m_LevelState->m_Spawnables, entityId, &Spawnable::GetEntityId);
    if(it != m_LevelState->m_Spawnables.end())
    {
        GG_VERIFYB(it->OnDespawn(*this), "Failed to despawn spawnable");

        *it = m_LevelState->m_Spawnables.back();
        m_LevelState->m_Spawnables.pop_back();
    }
}

Result<>
Game::AddRenderable(const Renderable& renderable)
{
    GG_CHECKB(m_LevelState->m_Renderables.size() < m_LevelState->m_Renderables.capacity(),
        "Max renderables reached");
    m_LevelState->m_Renderables.push_back(renderable);
    return Result<>::Ok;
}

void
Game::RemoveRenderable(const EntityId entityId)
{
    auto it = std::ranges::find(m_LevelState->m_Renderables, entityId, &Renderable::GetEntityId);
    if(it != m_LevelState->m_Renderables.end())
    {
        *it = m_LevelState->m_Renderables.back();
        m_LevelState->m_Renderables.pop_back();
    }
}

Result<>
Game::AddTickable(const Tickable& tickable)
{
    GG_CHECKB(m_LevelState->m_Tickables.size() < m_LevelState->m_Tickables.capacity(),
        "Max tickables reached");
    m_LevelState->m_Tickables.push_back(tickable);
    return Result<>::Ok;
}

void
Game::RemoveTickable(const EntityId entityId)
{
    auto it = std::ranges::find(m_LevelState->m_Tickables, entityId, &Tickable::GetEntityId);
    if(it != m_LevelState->m_Tickables.end())
    {
        *it = m_LevelState->m_Tickables.back();
        m_LevelState->m_Tickables.pop_back();
    }
}

Result<>
Game::AddCollidable(const Collidable& collidable)
{
    GG_CHECKB(m_LevelState->m_Collidables.size() < m_LevelState->m_Collidables.capacity(),
        "Max collidables reached");
    m_LevelState->m_Collidables.push_back(collidable);
    return Result<>::Ok;
}

void
Game::RemoveCollidable(const EntityId entityId)
{
    auto it = std::ranges::find(m_LevelState->m_Collidables, entityId, &Collidable::GetEntityId);
    if(it != m_LevelState->m_Collidables.end())
    {
        *it = m_LevelState->m_Collidables.back();
        m_LevelState->m_Collidables.pop_back();
    }
}

Result<>
Game::RenderTitle()
{
    GG_CHECKB(m_LevelState->m_TitleLabel, "Title label not available");

    const SpriteFrame spriteFrame = m_LevelState->m_TitleLabel->GetFrame(0.0f, Angle{});

    const glm::vec2 logicalDisplaySize = m_Renderer->GetLogicalDisplaySize();

    // Center horizontally, 2/5 down from the top
    constexpr glm::vec2 normPos{ 0.5f, 2.0f / 5.0f };

    const glm::vec2& camPos = m_Renderer->GetCameraPos();

    const Transform2D transform //
        {
            .Pos = CalcLabelPos(*m_Renderer, camPos, normPos, spriteFrame),
            .Rot = Angle{},
            .Scale = 1.0f,
        };

    GG_CHECKB(m_Renderer->QueueSprite(spriteFrame, transform, kTextSpritePriority),
        "Failed to queue title label");

    return Result<>::Ok;
}

Result<>
Game::RenderConfirmationPrompt()
{
    GG_CHECKB(m_LevelState->m_ConfirmationPromptLabel, "Confirmation label not available");

    const SpriteFrame spriteFrame = m_LevelState->m_ConfirmationPromptLabel->GetFrame(0.0f, Angle{});

    const glm::vec2 logicalDisplaySize = m_Renderer->GetLogicalDisplaySize();

    // Center horizontally, 3/5 down from the top
    const glm::vec2 normPos{ 0.5f, 3.0f / 5.0f };

    const glm::vec2& camPos = m_Renderer->GetCameraPos();

    const Transform2D transform //
        {
            .Pos = CalcLabelPos(*m_Renderer, camPos, normPos, spriteFrame),
            .Rot = Angle{},
            .Scale = 1.0f,
        };

    GG_CHECKB(m_Renderer->QueueSprite(spriteFrame, transform, kTextSpritePriority),
        "Failed to queue confirmation label");

    return Result<>::Ok;
}

Result<>
Game::RenderScore()
{
    GG_CHECKB(m_LevelState->m_ScoreLabel, "Score label not available");
    const SpriteFrame spriteFrame = m_LevelState->m_ScoreLabel->GetFrame(0.0f, Angle{});

    // Position in the upper left corner.
    glm::vec2 normPos =
        glm::vec2{ spriteFrame.GetSize() } / glm::vec2{ m_Renderer->GetLogicalDisplaySize() };

    // Offset a bit because the font renderer leaves alot of empty space around the glyphs.
    normPos -= normPos * glm::vec2{ 0.25f, 0.25f };

    const glm::vec2& camPos = m_Renderer->GetCameraPos();

    const Transform2D scoreTransform //
        {
            .Pos = CalcLabelPos(*m_Renderer, camPos, normPos, spriteFrame),
            .Rot = Angle{},
            .Scale = 1.0f,
        };

    GG_CHECKB(m_Renderer->QueueSprite(spriteFrame, scoreTransform, kTextSpritePriority),
        "Failed to queue score sprite");

    return Result<>::Ok;
}

Result<>
Game::RenderPreMatch()
{
    GG_CHECKB(m_LevelState->m_PreMatchLabel, "Pre match label not available");

    SpriteFrame spriteFrame = m_LevelState->m_PreMatchLabel->GetFrame(0.0f, Angle{});

    const glm::vec2 logicalDisplaySize = m_Renderer->GetLogicalDisplaySize();

    // Center horizontally/vertically
    constexpr glm::vec2 normPos{ 0.5f, 0.5f };

    const glm::vec2& camPos = m_Renderer->GetCameraPos();

    const Transform2D transform //
        {
            .Pos = CalcLabelPos(*m_Renderer, camPos, normPos, spriteFrame),
            .Rot = Angle{},
            .Scale = 1.0f,
        };

    if(m_PreMatchTimer.GetRemaining() < kPreMatchFadeDuration)
    {
        // Fade out
        const float alpha = m_PreMatchTimer.GetRemaining() / kPreMatchFadeDuration;
        const glm::vec4 tint = spriteFrame.GetTint();
        spriteFrame.SetTint(glm::vec4{ tint.r, tint.g, tint.b, alpha });
    }

    GG_CHECKB(m_Renderer->QueueSprite(spriteFrame, transform, kTextSpritePriority),
        "Failed to queue pre match sprite");

    return Result<>::Ok;
}

Result<>
Game::RenderPostMatch()
{
    GG_CHECKB(m_LevelState->m_PostMatchLabel, "Post match label not available");

    const SpriteFrame spriteFrame = m_LevelState->m_PostMatchLabel->GetFrame(0.0f, Angle{});

    const glm::vec2 logicalDisplaySize = m_Renderer->GetLogicalDisplaySize();

    // Center horizontally, 2/5 down from the top
    constexpr glm::vec2 normPos{ 0.5f, 2.0f / 5.0f };

    const glm::vec2& camPos = m_Renderer->GetCameraPos();

    const Transform2D transform //
        {
            .Pos = CalcLabelPos(*m_Renderer, camPos, normPos, spriteFrame),
            .Rot = Angle{},
            .Scale = 1.0f,
        };

    GG_CHECKB(m_Renderer->QueueSprite(spriteFrame, transform, kTextSpritePriority),
        "Failed to queue post match sprite");

    return Result<>::Ok;
}

Result<>
Game::RenderMatchTimer()
{
    GG_CHECKB(m_LevelState->m_MatchTimerLabel, "Timer label not available");
    const SpriteFrame spriteFrame = m_LevelState->m_MatchTimerLabel->GetFrame(0.0f, Angle{});

    // Position in the upper left corner.
    glm::vec2 normPos =
        glm::vec2{ spriteFrame.GetSize() } / glm::vec2{ m_Renderer->GetLogicalDisplaySize() };

    // Shift to the right side of the screen.
    normPos += glm::vec2{ 0.85f, 0 };//NOLINT
    // Offset a bit because the font renderer leaves alot of empty space around the glyphs.
    normPos -= normPos * glm::vec2{ 0, 0.25f };//NOLINT

    const glm::vec2& camPos = m_Renderer->GetCameraPos();

    const Transform2D scoreTransform //
        {
            .Pos = CalcLabelPos(*m_Renderer, camPos, normPos, spriteFrame),
            .Rot = Angle{},
            .Scale = 1.0f,
        };

    GG_CHECKB(m_Renderer->QueueSprite(spriteFrame, scoreTransform, kTextSpritePriority),
        "Failed to queue score sprite");

    return Result<>::Ok;
}

Result<>
Game::Render()
{
    for(Renderable& renderable : m_LevelState->m_Renderables)
    {
        GG_CHECK(renderable.Render(*m_Renderer));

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
    const Rectf drawRect =
        (Rectf{ spriteFrame.GetSize() } - spriteFrame.GetPivot()) * transform.Scale;

    if(!m_Renderer->QueueRectangle(drawRect, transform, Colors::kYellow))
    {
        GG_ERROR("Failed to queue rectangle for prop");
    }
}

void
Game::QueueCollisionRects(const SpriteFrame& spriteFrame, const Transform2D& transform)
{
    for(const Rectf colRect : spriteFrame.GetCollisionRects())
    {
        const Rectf drawRect = colRect * transform.Scale;

        if(!m_Renderer->QueueRectangle(drawRect, transform, Colors::kMagenta))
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
    const float cellPixPerSide = static_cast<float>(m_Renderer->GetCellPixelsPerSide());

    // Y flip the projected map coords to convert from map space +Y up/North to screen space +Y
    // down.
    const glm::vec2 pixelScale = glm::vec2(1, -1) * cellPixPerSide;

    const glm::mat2x2& proj = m_Renderer->GetProjectionMatrix();

    Caretaker& caretaker = GetCaretaker();

    const Collidable ctCollidable(GetCaretaker());

    // Project collision bounds into screen space
    const Rectf ctBounds = ProjectRect(ctCollidable.GetCollisionBounds(),
        ctCollidable.GetTransform(),
        proj,
        pixelScale);

    for(const Collidable& otherCollidable : m_LevelState->m_Collidables)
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
    for(EntityPtr& entityPtr : m_LevelState->m_SpawnQueue)
    {
        auto result = std::visit(
            [this](auto& entity) -> Result<EntityId>
            {
                if constexpr(std::is_same_v<std::decay_t<decltype(entity)>, AmbientAudio*>)
                {
                    auto fail = GG_DEFER
                    {
                        m_LevelState->m_AmbientAudioPool.Deallocate(entity);
                    };

                    // FIXME(KB) - Entities should add/remove their own components.

                    GG_CHECKB(AddSpawnable(Spawnable(*entity)),
                        "Failed to add ambient audio to spawnables");
                    GG_CHECKB(AddTickable(Tickable(*entity)),
                        "Failed to add ambient audio to tickables");

                    m_LevelState->m_LiveEntities.emplace_back(entity);

                    fail.cancel();

                    return entity->GetEntityId();
                }
                else if constexpr(std::is_same_v<std::decay_t<decltype(entity)>, Caretaker*>)
                {
                    auto fail = GG_DEFER
                    {
                        m_LevelState->m_CaretakerPool.Deallocate(entity);
                    };

                    GG_CHECKB(AddSpawnable(Spawnable(*entity)),
                        "Failed to add caretaker to spawnables");
                    GG_CHECKB(AddRenderable(Renderable(*entity)),
                        "Failed to add caretaker to renderables");
                    GG_CHECKB(AddTickable(Tickable(*entity)),
                        "Failed to add caretaker to tickables");

                    // Don't add the caretaker to collidables.

                    m_LevelState->m_LiveEntities.emplace_back(entity);

                    fail.cancel();

                    return entity->GetEntityId();
                }
                else if constexpr(std::is_same_v<std::decay_t<decltype(entity)>, Prop*>)
                {
                    auto fail = GG_DEFER
                    {
                        m_LevelState->m_PropPool.Deallocate(entity);
                    };

                    GG_CHECKB(AddSpawnable(Spawnable(*entity)), "Failed to add prop to spawnables");
                    GG_CHECKB(AddRenderable(Renderable(*entity)),
                        "Failed to add prop to renderables");
                    GG_CHECKB(AddTickable(Tickable(*entity)), "Failed to add prop to tickables");
                    GG_CHECKB(AddCollidable(Collidable(*entity)),
                        "Failed to add prop to collidables");

                    m_LevelState->m_LiveEntities.emplace_back(entity);

                    fail.cancel();

                    return entity->GetEntityId();
                }
                else if constexpr(std::is_same_v<std::decay_t<decltype(entity)>, LostSoul*>)
                {
                    auto fail = GG_DEFER
                    {
                        m_LevelState->m_LostSoulPool.Deallocate(entity);
                    };

                    GG_CHECKB(AddSpawnable(Spawnable(*entity)),
                        "Failed to add lost soul to spawnables");
                    GG_CHECKB(AddRenderable(Renderable(*entity)),
                        "Failed to add lost soul to renderables");
                    GG_CHECKB(AddTickable(Tickable(*entity)),
                        "Failed to add lost soul to tickables");
                    GG_CHECKB(AddCollidable(Collidable(*entity)),
                        "Failed to add lost soul to collidables");

                    m_LevelState->m_LiveEntities.emplace_back(entity);

                    fail.cancel();

                    return entity->GetEntityId();
                }
                else if constexpr(std::is_same_v<std::decay_t<decltype(entity)>, Tombstone*>)
                {
                    auto fail = GG_DEFER
                    {
                        m_LevelState->m_TombstonePool.Deallocate(entity);
                    };

                    GG_CHECKB(AddSpawnable(Spawnable(*entity)),
                        "Failed to add tombstone to spawnables");
                    GG_CHECKB(AddRenderable(Renderable(*entity)),
                        "Failed to add tombstone to renderables");
                    GG_CHECKB(AddTickable(Tickable(*entity)),
                        "Failed to add tombstone to tickables");
                    GG_CHECKB(AddCollidable(Collidable(*entity)),
                        "Failed to add tombstone to collidables");

                    m_LevelState->m_LiveEntities.emplace_back(entity);

                    fail.cancel();

                    return entity->GetEntityId();
                }
                else if constexpr(std::is_same_v<std::decay_t<decltype(entity)>, ScorePopup*>)
                {
                    auto fail = GG_DEFER
                    {
                        m_LevelState->m_ScorePopupPool.Deallocate(entity);
                    };

                    GG_CHECKB(AddSpawnable(Spawnable(*entity)),
                        "Failed to add score popup to spawnables");
                    GG_CHECKB(AddRenderable(Renderable(*entity)),
                        "Failed to add score popup to renderables");
                    GG_CHECKB(AddTickable(Tickable(*entity)),
                        "Failed to add score popup to tickables");

                    m_LevelState->m_LiveEntities.emplace_back(entity);

                    fail.cancel();

                    return entity->GetEntityId();
                }
                else
                {
                    static_assert(false, "Unhandled spawnable type");
                }
            },
            entityPtr);

        GG_VERIFYB(result, "Failed to spawn entity");
    }
    m_LevelState->m_SpawnQueue.clear();
    return Result<>::Ok;
}

void
Game::CommitDespawnQueue()
{
    for(const EntityId idToDespawn : m_LevelState->m_DespawnQueue)
    {
        auto it = std::ranges::find(m_LevelState->m_LiveEntities, idToDespawn, &LiveEntity::id);
        if(!GG_VERIFYB(it != m_LevelState->m_LiveEntities.end(), "Entity to despawn not found"))
        {
            continue;
        }

        LiveEntity& liveEntity = *it;

        // Call this first so despawning entities still have all
        // their components registered.
        RemoveSpawnable(liveEntity.id);

        RemoveRenderable(liveEntity.id);
        RemoveTickable(liveEntity.id);
        RemoveCollidable(liveEntity.id);

        std::visit(
            [this](auto& entity)
            {
                using T = std::decay_t<decltype(entity)>;
                if constexpr(std::is_same_v<T, AmbientAudio*>)
                {
                    m_LevelState->m_AmbientAudioPool.Deallocate(entity);
                }
                else if constexpr(std::is_same_v<T, Caretaker*>)
                {
                    m_LevelState->m_CaretakerPool.Deallocate(entity);
                }
                else if constexpr(std::is_same_v<T, Prop*>)
                {
                    m_LevelState->m_PropPool.Deallocate(entity);
                }
                else if constexpr(std::is_same_v<T, LostSoul*>)
                {
                    m_LevelState->m_LostSoulPool.Deallocate(entity);
                }
                else if constexpr(std::is_same_v<T, Tombstone*>)
                {
                    m_LevelState->m_TombstonePool.Deallocate(entity);
                }
                else if constexpr(std::is_same_v<T, ScorePopup*>)
                {
                    m_LevelState->m_ScorePopupPool.Deallocate(entity);
                }
                else
                {
                    static_assert(false, "Unhandled spawnable type");
                }
            },
            liveEntity.entity);

        liveEntity = m_LevelState->m_LiveEntities.back();
        m_LevelState->m_LiveEntities.pop_back();
    }

    m_LevelState->m_DespawnQueue.clear();
}