#pragma once

#include "Actors/Caretaker.h"
#include "Actors/LostSoul.h"
#include "Actors/ScorePopup.h"
#include "Actors/Tombstone.h"
#include "EntityComponents.h"
#include "Level.h"
#include "LevelLoader.h"
#include "LevelParser.h"
#include "Pool.h"
#include "Prop.h"
#include "Random.h"
#include "Timer.h"

#include <memory>
#include <optional>
#include <variant>

class Input;
class Renderer;
class AudioPlayer;
class AmbientAudio;

class Game
{
public:
    static constexpr float kFrameDuration = 1.0f / 60.0f;
    /// The maximum allowed delta time for a single tick to prevent large time steps.
    static constexpr float kMaxDeltaTime = 0.25f;

    static constexpr uint32_t kNumLevels = 5;

    static constexpr std::array<float, kNumLevels> kMatchDurations //
        {
            60.0f,
            80.0f,
            120.0f,
            150.0f,
            180.0f,
        };

    Game() = delete;
    ~Game();
    Game(const Game&) = delete;
    Game& operator=(const Game&) = delete;
    Game(Game&&) noexcept;
    // Move assignment is unsafe due to destruction order members.
    // Members like m_FileFetcher are destroyed before their dependents
    // like LevelLoader.
    Game& operator=(Game&&) = delete;

    static Result<Game> Create(Input& input,
        std::unique_ptr<Renderer>&& renderer,
        std::unique_ptr<AudioPlayer>&& audioPlayer);

    Result<> Begin();

    Input& GetInput() { return *m_Input; }
    const Input& GetInput() const { return *m_Input; }

    Renderer& GetRenderer() { return *m_Renderer; }
    const Renderer& GetRenderer() const { return *m_Renderer; }

    Level& GetLevel() { return *m_LevelState->m_Level; }
    const Level& GetLevel() const { return *m_LevelState->m_Level; }

    AudioPlayer& GetAudioPlayer() { return *m_AudioPlayer; }
    const AudioPlayer& GetAudioPlayer() const { return *m_AudioPlayer; }

    LostSoul* TryGetLostSoul(const EntityId entityId);

    Tombstone* TryGetTombstone(const EntityId entityId);

    void AddOneToScore();

    Random& GetEntityRng() { return m_EntityRng; }

    Result<EntityId> QueueSpawnCaretaker(const Transform2D& transform);

    Result<EntityId> QueueSpawnProp(const std::string_view spriteName,
        const Transform2D& transform);

    Result<EntityId> QueueSpawnTombstone(const std::string_view spriteName,
        const Transform2D& transform);

    Result<EntityId> QueueSpawnLostSoul(const Transform2D& transform,
        const EntityId tombstoneEntityId);

    Result<EntityId> QueueSpawnScorePopup(const Transform2D& transform);

    Result<> QueueDespawn(const EntityId entityId);

    Result<> Tick(const float deltaTime);

    float GetMatchTimeRemaining() const;

    void ToggleDebugDraw();

    bool IsLevelLoaded() const
    {
        return m_Stage != Stage::LoadingLevel && m_LevelState && m_LevelState->m_Level;
    }

    bool IsRunning() const { return m_Stage == Stage::Running; }

private:
    static constexpr size_t kMaxAmbientAudio = 1;
    static constexpr size_t kMaxCareTakers = 1;
    static constexpr size_t kMaxLostSouls = 16;
    static constexpr size_t kMaxTombstones = kMaxLostSouls;
    static constexpr size_t kMaxProps = 128;
    static constexpr size_t kMaxScorePopups = 16;
    static constexpr size_t kMaxEntities =
        kMaxAmbientAudio + kMaxCareTakers + kMaxLostSouls + kMaxTombstones + kMaxProps + kMaxScorePopups;

    enum class Stage
    {
        None,
        ParsingLevel,
        LoadingLevel,
        PreGame,
        TitleScreen,
        PreMatchScreen,
        Running,
        PostMatchScreen,
        Stopped
    };

    Game(Input& input,
        std::unique_ptr<Renderer>&& renderer,
        std::unique_ptr<AudioPlayer>&& audioPlayer);

    Result<> NextLevel();

    Result<EntityId> QueueSpawnAmbientAudio();

    Result<> EnterParsingLevel();
    Result<> EnterLoadingLevel();
    Result<> EnterPreGame();
    Result<> EnterTitleScreen();
    Result<> EnterPreMatchScreen();
    Result<> EnterRunning();
    Result<> EnterPostMatchScreen();

    Result<> TickParsingLevel(float deltaTime);
    Result<> TickLoadingLevel(float deltaTime);
    Result<> TickPreGame(float deltaTime);
    Result<> TickTitleScreen(float deltaTime);
    Result<> TickPreMatchScreen(float deltaTime);
    Result<> TickRunning(float deltaTime);
    Result<> TickPostMatchScreen(float deltaTime);
    Result<> TickMatchTimer(float deltaTime);

    Result<> TickEntities(float deltaTime);

    Caretaker& GetCaretaker()
    {
        GG_ASSERT(!m_LevelState->m_CaretakerPool.GetLiveList().empty(), "No caretaker available");
        return *m_LevelState->m_CaretakerPool.GetLiveList()[0];
    }
    const Caretaker& GetCaretaker() const
    {
        GG_ASSERT(!m_LevelState->m_CaretakerPool.GetLiveList().empty(), "No caretaker available");
        return *m_LevelState->m_CaretakerPool.GetLiveList()[0];
    }

    Result<> AddSpawnable(Spawnable spawnable);
    void RemoveSpawnable(EntityId entityId);

    Result<> AddRenderable(const Renderable& renderable);
    void RemoveRenderable(const EntityId entityId);

    Result<> AddTickable(const Tickable& tickable);
    void RemoveTickable(const EntityId entityId);

    Result<> AddCollidable(const Collidable& collidable);
    void RemoveCollidable(const EntityId entityId);

    Result<> RenderTitle();
    Result<> RenderPressAny();
    Result<> RenderScore();
    Result<> RenderPreMatch();
    Result<> RenderPostMatch();
    Result<> RenderMatchTimer();

    Result<> Render();

    void QueueFrameRect(const SpriteFrame& spriteFrame, const Transform2D& transform);

    void QueueCollisionRects(const SpriteFrame& spriteFrame, const Transform2D& transform);

    void CheckCollisions();

    Result<> CommitSpawnQueue();

    void CommitDespawnQueue();

    Stage m_Stage{ Stage::None };

    std::unique_ptr<FileFetcher> m_FileFetcher;
    std::unique_ptr<Renderer> m_Renderer;
    std::unique_ptr<AudioPlayer> m_AudioPlayer;

    Input* m_Input;
    Result<LevelParser> m_LevelParser;
    std::optional<ParsedLevel> m_ParsedLevel;
    Result<LevelLoader> m_LevelLoader;
    
    using EntityPtr = std::variant<AmbientAudio*, Caretaker*, Prop*, LostSoul*, Tombstone*, ScorePopup*>;
    struct LiveEntity
    {
        template<typename T>
        explicit LiveEntity(T* entity)
            : id(entity->GetEntityId()),
              entity(entity)
        {
        }
        EntityId id;
        EntityPtr entity;
    };

    // State of the current level.
    // FIXME(KB) - Propose LevelState be moved into Level, and the stuff in Level should
    // be in some sort of resource manager.
    struct LevelState
    {
        Result<Level> m_Level;

        BoundedVector<EntityPtr> m_SpawnQueue{ kMaxEntities };

        BoundedVector<EntityId> m_DespawnQueue{ kMaxEntities };

        Pool<AmbientAudio> m_AmbientAudioPool{ kMaxAmbientAudio };
        Pool<Caretaker> m_CaretakerPool{ kMaxCareTakers };
        Pool<Prop> m_PropPool{ kMaxProps };
        Pool<LostSoul> m_LostSoulPool{ kMaxLostSouls };
        Pool<Tombstone> m_TombstonePool{ kMaxTombstones };
        Pool<ScorePopup> m_ScorePopupPool{ kMaxScorePopups };

        BoundedVector<LiveEntity> m_LiveEntities{ kMaxEntities };

        BoundedVector<Spawnable> m_Spawnables{ kMaxEntities };
        BoundedVector<Renderable> m_Renderables{ kMaxEntities };
        BoundedVector<Tickable> m_Tickables{ kMaxEntities };
        BoundedVector<Collidable> m_Collidables{ kMaxEntities };

        std::optional<Sprite> m_TitleLabel;
        std::optional<Sprite> m_PressAnyLabel;
        std::optional<Sprite> m_PreMatchLabel;
        std::optional<Sprite> m_ScoreLabel;
        std::optional<Sprite> m_ScorePopupLabel;
        std::optional<Sprite> m_PostMatchLabel;
        std::optional<Sprite> m_MatchTimerLabel;

        uint32_t m_Score{ 0 };
        uint32_t m_TargetScore{ 0 };
        uint32_t m_MatchTimerValue{ 0 };
        CountdownTimer m_MatchTimer;
        CountdownTimer m_EndOfMatchDelayTimer;

        bool m_TargetScoreReached{ false };
    };

    std::unique_ptr<LevelState> m_LevelState;

    uint32_t m_CurrentLevel{ 0 };

    CountdownTimer m_PreMatchTimer;

    float m_TimeAccum{ 0.0f };

    static constexpr uint64_t EntityRngSeed = 42;
    static constexpr uint64_t EntityRngStream = 54;
    Random m_EntityRng{ EntityRngSeed, EntityRngStream };

    bool m_ShowedTitleScreen{ false };

    bool m_DebugDraw{ false };
};