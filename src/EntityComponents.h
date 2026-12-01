#pragma once

#include "EntityId.h"
#include "Result.h"
#include "Sprite.h"

class Renderer;
class Game;

/// Type-erased wrapper for spawnable objects that provides a uniform interface for (de)spawning.
class Spawnable
{
public:
    template<typename T>
    explicit Spawnable(T& object)
        : m_Object(&object),
          m_OnSpawnFunc(OnSpawnImpl<T>),
          m_OnDespawnFunc(OnDespawnImpl<T>),
          m_GetEntityIdFunc(GetEntityIdImpl<T>)
    {
    }

    Result<> OnSpawn(Game& game)
    {
        return m_OnSpawnFunc(m_Object, game);
    }

    Result<> OnDespawn(Game& game)
    {
        return m_OnDespawnFunc(m_Object, game);
    }

    EntityId GetEntityId() const { return m_GetEntityIdFunc(m_Object); }

private:
    void* m_Object{ nullptr };

    template<typename T>
    static Result<> OnSpawnImpl(void* obj, Game& game)
    {
        if constexpr(requires(T& object) { object.OnSpawn(game); })
        {
            return static_cast<T*>(obj)->OnSpawn(game);
        }
        else
        {
            return Result<>::Ok;
        }
    }

    template<typename T>
    static Result<> OnDespawnImpl(void* obj, Game& game)
    {
        if constexpr(requires(T& object) { object.OnDespawn(game); })
        {
            return static_cast<T*>(obj)->OnDespawn(game);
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

    Result<> (*m_OnSpawnFunc)(void* object, Game& game);
    Result<> (*m_OnDespawnFunc)(void* object, Game& game);
    EntityId (*m_GetEntityIdFunc)(const void* object);
};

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