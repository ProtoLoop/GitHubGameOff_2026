#pragma once

#include "Angle.h"
#include "BoundedVector.h"
#include "InlineVector.h"
#include "Geometry2D.h"
#include "NameTypes.h"
#include "Result.h"

#include <glm/mat2x2.hpp>
#include <glm/vec2.hpp>
#include <glm/vec4.hpp>
#include <span>
#include <webgpu/webgpu_cpp.h>

class Transform2D;

/// A lightweight representation of a sprite frame within a texture atlas.
/// Intended to be constructed on the fly and returned by value.
class SpriteFrame
{
public:
    SpriteFrame() = delete;

    /// Returns the bind group for the sprite's texture.
    const wgpu::BindGroup& GetTextureBindGroup() const { return m_TextureBindGroup; }

    /// Returns the size (width and height) of the sprite.
    glm::uvec2 GetSize() const { return m_SrcRect.Size(); }

    /// Returns the rectangle defining the bounds of the sprite within the texture atlas.
    const Rect& GetSrcRect() const { return m_SrcRect; }

    /// Returns the collision rectangles of the sprite.
    /// Collision rectangles are in "pivot-relative" space.
    /// Pivot-relative space means that the origin (0,0) is at the sprite's pivot point.
    /// Do not confuse "origin" with upper-left corner of the rectangle; the origin is at the pivot point.
    std::span<const Rectf> GetCollisionRects() const { return m_ColRects; }

    /// Returns the bounding rectangle that encompasses all the collision rectangles.
    /// The bounding rectangle is in pivot-relative space.
    /// Pivot-relative space means that the origin (0,0) is at the sprite's pivot point.
    /// Do not confuse "origin" with upper-left corner of the rectangle; the origin is at the pivot point.
    const Rectf& GetCollisionBounds() const { return m_CollisionBounds; }

    /// Sets the pivot point within the sprite's rectangle in frame local pixels.
    /// 0,0 is the top-left corner of the sprite frame.
    void SetPivot(const glm::vec2& pivot) { m_Pivot = pivot; }

    /// Returns the pivot point within the sprite's rectangle in frame local pixels.
    /// 0,0 is the top-left corner of the sprite frame.
    const glm::vec2& GetPivot() const { return m_Pivot; }

    /// Sets the color tint for the sprite.
    /// Overrides whatever tint with which the sprite was configured.
    void SetTint(const glm::vec4& tint) { m_Tint = tint; }

    /// Returns the color tint for the sprite.
    const glm::vec4& GetTint() const { return m_Tint; }

private:
    friend class SpriteFrameSequence;
    friend class Sprite;

    /// Constructs a sprite with the given bind group and rectangle.
    /// bindGroup is the bind group for the sprite's texture.
    /// rect specifies the portion of the texture to use for the sprite.
    /// colRects specifies the collision rectangles of the sprite.
    /// pivot specifies the pivot point within the sprite's rectangle.
    /// tint specifies the color tint for the sprite.
    SpriteFrame(wgpu::BindGroup bindGroup,
        const Rect& srcRect,
        const std::span<const Rectf> colRects,
        const Rectf& collisionBounds,
        const glm::vec2& pivot,
        const glm::vec4& tint);

    // Bind group for the sprite's texture.
    wgpu::BindGroup m_TextureBindGroup;
    // Source rectangle within the texture atlas for the sprite.
    Rect m_SrcRect;
    // Collection of collision rectangles of the sprite.
    // Collision rectangles are in "pivot-relative" space.
    // Pivot-relative space means that the origin (0,0) is at the sprite's pivot point.
    // Do not confuse "origin" with upper-left corner of the rectangle; the origin is at the pivot point.
    std::span<const Rectf> m_ColRects;
    // Union of collision rectangles - used for quick collision checks.
    Rectf m_CollisionBounds;
    glm::vec2 m_Pivot;
    glm::vec4 m_Tint;
};

/// Represents a sequence of sprite frames for a particular facing direction.
class SpriteFrameSequence
{
public:
    SpriteFrameSequence() = delete;

    const ResourceName& GetName() const { return m_Name; }

    /// Returns the rectangle defining the sprite sequence within the texture atlas.
    const Rect& GetSrcRect() const { return m_SrcRect; }

    /// Returns the color tint for the sprite sequence.
    const glm::vec4& GetTint() const { return m_Tint; }

    /// Returns the pivot point within the sprite's rectangle in frame local pixels.
    /// 0,0 is the top-left corner of the sprite frame.
    const glm::vec2& GetPivot() const { return m_Pivot; }

    /// Returns the sprite frame at the specified index within the sequence.
    Result<SpriteFrame> GetFrame(const uint32_t index) const;

    /// Returns the number of frames in the sequence.
    uint32_t GetFrameCount() const { return m_FrameCount; }

private:
    friend class SpriteSequenceLoader;
    friend class Sprite;

    SpriteFrameSequence(const ResourceName& name,
        wgpu::BindGroup bindGroup,
        const Dimension2D& size,
        const Rect& srcRect,
        const InlineVector<Rectf, 1>& colRects,
        const glm::vec2& pivot,
        const glm::vec4& tint);

    ResourceName m_Name;
    wgpu::BindGroup m_BindGroup;
    // W/H of each sprite within the sequence.
    Dimension2D m_Size;
    // Source rectangle of the sequence within the texture atlas.
    Rect m_SrcRect;
    // Collection of collision rectangles of the sprite.
    // Collision rectangles are in "pivot-relative" space.
    // Pivot-relative space means that the origin (0,0) is at the sprite's pivot point.
    // Do not confuse "origin" with upper-left corner of the rectangle; the origin is at the pivot point.
    InlineVector<Rectf, 1> m_ColRects;
    // Union of collision rectangles - used for quick collision checks.
    Rectf m_CollisionBounds;
    glm::vec2 m_Pivot;
    glm::vec4 m_Tint;
    uint32_t m_FrameCount;
};

/// A sprite is a collection of sprite frame sequences, each representing a different facing direction.
/// The sequence at index 0 corresponds to the sprite facing zero turns (North),
/// and subsequent indices advance by 1 / (sequence count) turns.
/// Playback selects the nearest direction based on the angle. Each sequence's frame count
/// spans one complete animation cycle.
///
/// A sprite can also consist of a single image without multiple sequences.
class Sprite
{
public:
    class Instance;

    Sprite() = delete;
    ~Sprite() = default;
    Sprite(const Sprite&) = delete;
    Sprite& operator=(const Sprite&) = delete;
    Sprite(Sprite&&) = default;
    Sprite& operator=(Sprite&&) = default;

    /// Convenience function to create a sprite from a single image texture.
    static Result<Sprite> Create(
        const ResourceName& name, wgpu::Texture texture, wgpu::BindGroup bindGroup);

    /// Returns the name of the sprite.
    const ResourceName& GetName() const;

    /// Creates an instance of the sprite.
    /// The instance can be used to control and query the state.
    Result<Instance> CreateInstance() const;

    /// Returns the sprite frame corresponding to the given phase and angle.
    /// phase is a value between 0 and 1 representing the progress through a sequence.
    /// angle is the direction (which maps to a sequence) for which to retrieve the sprite.
    ///
    /// For single-image sprites, the phase and angle are ignored.
    SpriteFrame GetFrame(const float phase, const Angle& angle) const;

private:
    friend class LevelLoader;

    Sprite(const ResourceName& name, BoundedVector<const SpriteFrameSequence*>&& spriteSeqs);

    Sprite(const ResourceName& name, wgpu::Texture texture, wgpu::BindGroup bindGroup);

    ResourceName m_Name;
    // FIXME(KB) - borrow storage from global array of sequences.
    BoundedVector<const SpriteFrameSequence*> m_SpriteSequences;

    wgpu::Texture m_Texture;
    wgpu::BindGroup m_BindGroup;
};

/// Represents an instance of a sprite.
/// An instance of a sprite can be used to control and query the sprite state, such as
/// its current phase and angle.
/// Borrows a Sprite, which must remain alive at the same address for the
/// lifetime of this instance.
class Sprite::Instance
{
public:

    enum class WrapMode
    {
        Loop,
        Once
    };

    Instance() = delete;

    const ResourceName& GetName() const;

    /// Advances the animation by delta time.
    /// deltaTime is the time elapsed since the last update.
    void Tick(const float deltaTime);

    /// Sets the period/duration of one animation cycle.
    void SetPeriod(const float period);

    /// Returns the period/duration of one animation cycle.
    float GetPeriod() const;

    /// Sets the wrap mode for the animation cycle.
    /// wrapMode specifies how the animation should behave when it reaches the end of a cycle.
    /// Default is Loop.
    void SetWrapMode(const WrapMode wrapMode);

    /// Returns the current wrap mode for the animation cycle.
    WrapMode GetWrapMode() const;

    /// Sets the current animation phase within a cycle.
    /// phase is a value between 0 and 1.
    void SetPhase(const float phase);

    /// Returns the current animation phase within a cycle.
    /// The returned value is between 0 and 1.
    float GetPhase() const;

    /// Sets the current animation angle - the direction the sprite should face.
    void SetAngle(const Angle& angle);

    /// Returns the current animation angle - the direction the sprite is facing.
    const Angle& GetAngle() const;

    /// Returns the sprite frame corresponding to the current animation phase and angle.
    SpriteFrame GetFrame() const;

    /// Returns the sprite frame corresponding to the given animation phase and angle.
    /// phase is a value between 0 and 1 representing the animation progress.
    /// angle is the direction for which to retrieve the sprite.
    SpriteFrame GetFrame(const float phase, const Angle& angle) const;

private:
    friend Sprite;

    explicit Instance(const Sprite& sprite);

    const Sprite* m_Sprite;

    float m_Period{ 1.0f }; // Duration of one animation cycle.
    float m_Phase{ 0.0f };
    Angle m_Angle;
    WrapMode m_WrapMode{ WrapMode::Loop };
};
