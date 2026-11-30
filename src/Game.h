#pragma once

#include "Actors/Caretaker.h"
#include "Actors/LostSoul.h"
#include "Actors/ScorePopup.h"
#include "Actors/Tombstone.h"
#include "AudioPlayer.h"
#include "Level.h"
#include "Pool.h"
#include "Prop.h"
#include "Random.h"
#include "Renderer.h"

#include <memory>
#include <variant>

class Input;
class Renderer;
class AudioPlayer;
class AmbientAudio;
struct LevelDef;
struct PropTypeDef;
struct ActorTypeDef;
struct PropInstanceDef;
struct ActorInstanceDef;

/// Type-erased wrapper for renderable objects that provides a uniform interface for rendering,
/// allowing objects with a Render method to be managed polymorphically.
class Renderable
{
public:
    template<typename T>
    explicit Renderable(T& object)
        : m_Object(&object),
          m_RenderFunc(RenderImpl<T>),
          m_GetEntityIdFunc(GetEntityIdImpl<T>),
          m_GetSpriteFrameFunc(GetSpriteFrameImpl<T>),
          m_GetTransformFunc(GetTransformImpl<T>)
    {
        static_assert(
            requires(T& t) { t.Render(std::declval<Renderer&>()); },
            "Renderable object must have a Render method with signature Result<> Render(Renderer&)");
    }

    Result<> Render(Renderer& renderer) { return m_RenderFunc(m_Object, renderer); }

    SpriteFrame GetSpriteFrame() const { return m_GetSpriteFrameFunc(m_Object); }

    const Transform2D& GetTransform() const { return m_GetTransformFunc(m_Object); }

    EntityId GetEntityId() const { return m_GetEntityIdFunc(m_Object); }

private:
    const void* m_Object{ nullptr };

    template<typename T>
    static Result<> RenderImpl(const void* obj, Renderer& renderer)
    {
        return static_cast<const T*>(obj)->Render(renderer);
    }

    template<typename T>
    static const Transform2D& GetTransformImpl(const void* obj)
    {
        return static_cast<const T*>(obj)->GetTransform();
    }

    template<typename T>
    static EntityId GetEntityIdImpl(const void* obj)
    {
        return static_cast<const T*>(obj)->GetEntityId();
    }

    template<typename T>
    static SpriteFrame GetSpriteFrameImpl(const void* obj)
    {
        return static_cast<const T*>(obj)->GetSpriteFrame();
    }

    Result<> (*m_RenderFunc)(const void* object, Renderer& renderer);
    EntityId (*m_GetEntityIdFunc)(const void* object);
    SpriteFrame (*m_GetSpriteFrameFunc)(const void* object);
    const Transform2D& (*m_GetTransformFunc)(const void* object);
};

/// Type-erased wrapper for tickable objects that provides a uniform interface for ticking,
/// allowing objects with a Tick method to be managed polymorphically.
class Tickable
{
public:
    template<typename T>
    explicit Tickable(T& object)
        : m_Object(&object),
          m_TickFunc(TickImpl<T>),
          m_GetEntityIdFunc(GetEntityIdImpl<T>)
    {
    }

    Result<> Tick(const float deltaTime, Game& game)
    {
        return m_TickFunc(m_Object, deltaTime, game);
    }

    EntityId GetEntityId() const { return m_GetEntityIdFunc(m_Object); }

private:
    void* m_Object{ nullptr };

    template<typename T>
    static Result<> TickImpl(void* obj, const float deltaTime, Game& game)
    {
        if constexpr(requires(T& object) { object.Tick(deltaTime, game); })
        {
            return static_cast<T*>(obj)->Tick(deltaTime, game);
        }
        else
        {
            return Result<>::Ok;
        }
    }

    template<typename T>
    static EntityId GetEntityIdImpl(const void* obj)
    {
        return static_cast<const T*>(obj)->GetEntityId();
    }

    Result<> (*m_TickFunc)(void* object, const float deltaTime, Game& game);
    EntityId (*m_GetEntityIdFunc)(const void* object);
};

/// Type-erased wrapper for collision objects that provides a uniform interface for
/// performing collision checks.
class Collidable
{
public:
    template<typename T>
    explicit Collidable(const T& object)
        : m_Object(&object),
          m_GetCollisionBoundsFunc(GetCollisionBoundsImpl<T>),
          m_GetTransformFunc(GetTransformImpl<T>),
          m_GetCollisionRectsFunc(GetCollisionRectsImpl<T>),
          m_GetEntityIdFunc(GetEntityIdImpl<T>)
    {
    }

    Rectf GetCollisionBounds() const { return m_GetCollisionBoundsFunc(m_Object); }

    const Transform2D& GetTransform() const { return m_GetTransformFunc(m_Object); }

    std::span<const Rectf> GetCollisionRects() const { return m_GetCollisionRectsFunc(m_Object); }

    EntityId GetEntityId() const { return m_GetEntityIdFunc(m_Object); }

private:
    const void* m_Object{ nullptr };

    template<typename T>
    static Rectf GetCollisionBoundsImpl(const void* obj)
    {
        return static_cast<const T*>(obj)->GetCollisionBounds();
    }

    template<typename T>
    static const Transform2D& GetTransformImpl(const void* obj)
    {
        return static_cast<const T*>(obj)->GetTransform();
    }

    template<typename T>
    static std::span<const Rectf> GetCollisionRectsImpl(const void* obj)
    {
        return static_cast<const T*>(obj)->GetCollisionRects();
    }

    template<typename T>
    static EntityId GetEntityIdImpl(const void* obj)
    {
        return static_cast<const T*>(obj)->GetEntityId();
    }

    Rectf (*m_GetCollisionBoundsFunc)(const void* object);
    const Transform2D& (*m_GetTransformFunc)(const void* object);
    std::span<const Rectf> (*m_GetCollisionRectsFunc)(const void* object);
    EntityId (*m_GetEntityIdFunc)(const void* object);
};

class Game
{
public:
    static constexpr float kFrameDuration = 1.0f / 60.0f;
    /// The maximum allowed delta time for a single tick to prevent large time steps.
    static constexpr float kMaxDeltaTime = 0.25f;

    Game() = delete;
    ~Game();
    Game(const Game&) = delete;
    Game& operator=(const Game&) = delete;
    Game(Game&&) noexcept;
    Game& operator=(Game&&) noexcept;

    static Result<Game> Create(Input& input,
        const LevelDef& levelDef,
        Level&& level,
        Renderer&& renderer,
        AudioPlayer&& audioPlayer);

    Result<> Begin();

    Input& GetInput() { return *m_Input; }
    const Input& GetInput() const { return *m_Input; }

    Renderer& GetRenderer() { return m_Renderer; }
    const Renderer& GetRenderer() const { return m_Renderer; }

    Level& GetLevel() { return m_Level; }
    const Level& GetLevel() const { return m_Level; }

    AudioPlayer& GetAudioPlayer() { return m_AudioPlayer; }
    const AudioPlayer& GetAudioPlayer() const { return m_AudioPlayer; }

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

    void ToggleDebugDraw();

    bool IsRunning() const { return m_Stage == Stage::Running; }

private:
    static constexpr size_t kMaxCareTakers = 1;
    static constexpr size_t kMaxLostSouls = 16;
    static constexpr size_t kMaxTombstones = kMaxLostSouls;
    static constexpr size_t kMaxProps = 128;
    static constexpr size_t kMaxScorePopups = 16;
    static constexpr size_t kMaxEntities =
        kMaxCareTakers + kMaxProps + kMaxLostSouls + kMaxTombstones + kMaxScorePopups;

    enum class Stage
    {
        None,
        TitlePage,
        Running,
    };

    Game(Input& input,
        Level&& level,
        Renderer&& renderer,
        AudioPlayer&& audioPlayer,
        BoundedVector<PropTypeDef>&& propTypeDefs,
        BoundedVector<ActorTypeDef>&& actorTypeDefs,
        BoundedVector<PropInstanceDef>&& propInstDefs,
        BoundedVector<ActorInstanceDef>&& actorInstDefs);

    Result<> EnterTitlePage();
    Result<> EnterRunning();

    Result<> TickTitlePage(float deltaTime);
    Result<> TickRunning(float deltaTime);

    Result<ActorTypeDef> GetActorTypeDef(const std::string_view name);

    Result<PropTypeDef> GetPropTypeDef(const std::string_view name);

    Result<> TickEntities(float deltaTime);

    Caretaker& GetCaretaker() { return *m_CaretakerPool.GetLiveList()[0]; }
    const Caretaker& GetCaretaker() const { return *m_CaretakerPool.GetLiveList()[0]; }

    Result<> AddRenderable(const Renderable& renderable);
    void RemoveRenderable(const EntityId entityId);

    Result<> AddTickable(const Tickable& tickable);
    void RemoveTickable(const EntityId entityId);

    Result<> AddCollidable(const Collidable& collidable);
    void RemoveCollidable(const EntityId entityId);

    Result<> RenderTitlePage();
    Result<> RenderScore();

    Result<> Render();

    void QueueFrameRect(const SpriteFrame& spriteFrame, const Transform2D& transform);

    void QueueCollisionRects(const SpriteFrame& spriteFrame, const Transform2D& transform);

    void CheckCollisions();

    Result<> CommitSpawnQueue();

    void CommitDespawnQueues();

    Stage m_Stage{ Stage::None };

    Input* m_Input;
    Level m_Level;
    Renderer m_Renderer;
    AudioPlayer m_AudioPlayer;

    BoundedVector<PropTypeDef> m_PropTypeDefs;
    BoundedVector<ActorTypeDef> m_ActorTypeDefs;
    BoundedVector<PropInstanceDef> m_PropInstDefs;
    BoundedVector<ActorInstanceDef> m_ActorInstDefs;

    std::unique_ptr<AmbientAudio> m_AmbientAudio;

    using EntityPtr = std::variant<Caretaker*, Prop*, LostSoul*, Tombstone*, ScorePopup*>;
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

    BoundedVector<EntityPtr> m_SpawnQueue{ kMaxEntities };

    BoundedVector<EntityId> m_DespawnQueue{ kMaxEntities };

    Pool<Caretaker> m_CaretakerPool{ kMaxCareTakers };
    Pool<Prop> m_PropPool{ kMaxProps };
    Pool<LostSoul> m_LostSoulPool{ kMaxLostSouls };
    Pool<Tombstone> m_TombstonePool{ kMaxTombstones };
    Pool<ScorePopup> m_ScorePopupPool{ kMaxScorePopups };

    BoundedVector<LiveEntity> m_LiveEntities{ kMaxEntities };

    BoundedVector<Renderable> m_Renderables{ kMaxEntities };
    BoundedVector<Tickable> m_Tickables{ kMaxEntities };
    BoundedVector<Collidable> m_Collidables{ kMaxEntities };

    Result<Sprite> m_TitleLabel;
    Result<Sprite> m_PressAnyLabel;
    Result<Sprite> m_ScoreLabel;
    Result<Sprite> m_ScorePopupLabel;

    uint32_t m_Score{ 0 };
    uint32_t m_TotalScore{ 0 };

    float m_TimeAccum{ 0.0f };

    static constexpr uint64_t EntityRngSeed = 42;
    static constexpr uint64_t EntityRngStream = 54;
    Random m_EntityRng{ EntityRngSeed, EntityRngStream };

    bool m_DebugDraw{ false };
};