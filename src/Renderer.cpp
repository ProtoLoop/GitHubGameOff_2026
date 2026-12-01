#include "Renderer.h"

#include "Defer.h"
#include "Font.h"
#include "GpuErrorScope.h"
#include "Level.h"
#include "WebGpu.h"

#include <glm/ext/vector_float4.hpp>
#include <glm/mat2x2.hpp>
#include <SDL3_ttf/SDL_ttf.h>
#include <string_view>
#include <webgpu/webgpu_cpp.h>

namespace
{

struct ShaderInfo
{
    std::string_view Label;
    const char* Code;
};

#include "Shaders/RectangleShader.wgsl"
#include "Shaders/SpriteShader.wgsl"
#include "Shaders/TileMapShader.wgsl"

constexpr uint32_t kVerticesPerQuad = 6;

constexpr const char* kVertexEntry = "vs_main";
/// Entry point for the fragment shader when outputting to a non-sRGB framebuffer.
constexpr const char* kFragmentEntry_non_srgb = "fs_main_non_srgb";
/// Entry point for the fragment shader when outputting to an sRGB framebuffer.
constexpr const char* kFragmentEntry_srgb = "fs_main_srgb";

// Key used to identify the shadow pass pipeline override.
constexpr const char* kPipelineOverrideKey_shadowPass = "shadowPass";

/// 1:1 Orthographic projection matrix.
[[maybe_unused]] constexpr glm::mat2x2 kOrthographicProj //
    {
        glm::vec2(1, 0), // +X east -> right
        glm::vec2(0, 1), // +Y north -> up
    };

/// 2:1 (45 degree yaw, 30 degree pitch) isometric projection matrix.
[[maybe_unused]] constexpr glm::mat2x2 kIsometricProj //
    {
        glm::vec2(0.5, -0.25), // +X east -> right/down
        glm::vec2(0.5, 0.25),  // +Y north -> right/up
    };

/// 3/4 (0 degree yaw, 45 degree pitch) projection matrix.
[[maybe_unused]] constexpr glm::mat2x2 kThreeQuarterProj //
    {
        glm::vec2(1.0f, 0.0f),        // +X east -> right
        glm::vec2(0.0f, 0.70710678f), // +Y north -> up
    };

wgpu::ShaderModule
CreateShaderModule(const wgpu::Device& gpuDevice, const ShaderInfo& shaderInfo)
{
    const wgpu::StringView shaderCode{ shaderInfo.Code };
    const wgpu::ShaderSourceWGSL wgsl{ { .code = shaderCode } };
    const wgpu::ShaderModuleDescriptor shaderModelDesc{ .nextInChain = &wgsl,
        .label = shaderInfo.Label };

    return gpuDevice.CreateShaderModule(&shaderModelDesc);
}

Result<wgpu::BindGroupLayout>
CreateSpriteShaderBindGroupLayout0(const wgpu::Device& gpuDevice)
{
    const wgpu::BindGroupLayoutEntry entries[] = {
        {
            .binding = 0,
            .visibility = wgpu::ShaderStage::Vertex,
            .buffer = { .type = wgpu::BufferBindingType::ReadOnlyStorage },
        },
        {
            .binding = 1,
            .visibility = wgpu::ShaderStage::Vertex,
            .buffer = { .type = wgpu::BufferBindingType::Uniform },
        },
    };
    const wgpu::BindGroupLayoutDescriptor bgLayoutDesc //
        {
            .label = "SpriteShaderBindGroup0",
            .entryCount = std::size(entries),
            .entries = &entries[0],
        };

    return gpuDevice.CreateBindGroupLayout(&bgLayoutDesc);
}

Result<wgpu::BindGroupLayout>
CreateSpriteShaderBindGroupLayout1(const wgpu::Device& gpuDevice)
{
    const wgpu::BindGroupLayoutEntry entries[] = {
        {
            .binding = 0,
            .visibility = wgpu::ShaderStage::Fragment | wgpu::ShaderStage::Vertex,
            .texture = //
            {
                .sampleType = wgpu::TextureSampleType::Float,
                .viewDimension = wgpu::TextureViewDimension::e2DArray,
            },
        },
        {
            .binding = 1,
            .visibility = wgpu::ShaderStage::Fragment,
            .sampler = { .type = wgpu::SamplerBindingType::Filtering },
        },
    };
    const wgpu::BindGroupLayoutDescriptor bgLayoutDesc //
        {
            .label = "SpriteShaderBindGroup1",
            .entryCount = std::size(entries),
            .entries = &entries[0],
        };

    return gpuDevice.CreateBindGroupLayout(&bgLayoutDesc);
}

Result<wgpu::PipelineLayout>
CreateSpriteShaderRenderPipelineLayout(const wgpu::Device& gpuDevice)
{
    auto bg0LayoutResult = CreateSpriteShaderBindGroupLayout0(gpuDevice);
    GG_CHECK(bg0LayoutResult, "Failed to create bind group layout 0");
    auto bg1LayoutResult = CreateSpriteShaderBindGroupLayout1(gpuDevice);
    GG_CHECK(bg1LayoutResult, "Failed to create bind group layout 1");

    const wgpu::BindGroupLayout bindGroupLayouts[] //
        {
            *bg0LayoutResult,
            *bg1LayoutResult,
        };

    const wgpu::PipelineLayoutDescriptor desc //
        {
            .label = "RenderPipelineLayout",
            .bindGroupLayoutCount = std::size(bindGroupLayouts),
            .bindGroupLayouts = &bindGroupLayouts[0],
        };

    return gpuDevice.CreatePipelineLayout(&desc);
}

Result<wgpu::RenderPipeline>
CreateRenderPipeline(const wgpu::Device& gpuDevice,
    wgpu::TextureFormat targetFormat,
    const ShaderInfo& shaderInfo,
    const wgpu::PipelineLayout& pipelineLayout,
    const std::span<const wgpu::ConstantEntry> vsConstantEntries,
    const std::span<const wgpu::ConstantEntry> fsConstantEntries)
{
    wgpu::FrontFace frontFace = wgpu::FrontFace::CW;

    // Determine if this render pipeline is for the shadow pass
    // because triangle winding is reversed for the shadow pass.
    for(const wgpu::ConstantEntry& entry : vsConstantEntries)
    {
        if(std::string_view(entry.key) == kPipelineOverrideKey_shadowPass && entry.value != 0)
        {
            frontFace = wgpu::FrontFace::CCW;
            break;
        }
    }

    static constexpr wgpu::BlendState blendState //
    {
        .color =
        {
            .operation = wgpu::BlendOperation::Add,
            .srcFactor = wgpu::BlendFactor::SrcAlpha,
            .dstFactor = wgpu::BlendFactor::OneMinusSrcAlpha,
        },
        .alpha =
        {
            .operation = wgpu::BlendOperation::Add,
            .srcFactor = wgpu::BlendFactor::One,
            .dstFactor = wgpu::BlendFactor::Zero,
        },
    };

    const wgpu::ColorTargetState colorTargetState //
        {
            .format = targetFormat,
            .blend = &blendState,
            .writeMask = wgpu::ColorWriteMask::All,
        };

    const char* fragmentEntry = nullptr;

    const wgpu::ShaderModule shader = CreateShaderModule(gpuDevice, shaderInfo);
    GG_CHECK(shader, "Failed to create shader module");

    if(wgpu::TextureFormat::RGBA8UnormSrgb == targetFormat
        || wgpu::TextureFormat::BGRA8UnormSrgb == targetFormat)
    {
        fragmentEntry = kFragmentEntry_srgb;
    }
    else
    {
        fragmentEntry = kFragmentEntry_non_srgb;
    }

    const wgpu::FragmentState fragmentState //
        {
            .module = shader,
            .entryPoint = fragmentEntry,
            .constantCount = static_cast<uint32_t>(fsConstantEntries.size()),
            .constants = fsConstantEntries.data(),
            .targetCount = 1,
            .targets = &colorTargetState,
        };

    const wgpu::RenderPipelineDescriptor desc//
    {
        .label = shaderInfo.Label,
        .layout = pipelineLayout,
        .vertex =
        {
            .module = shader,
            .entryPoint = kVertexEntry,
            .constantCount = static_cast<uint32_t>(vsConstantEntries.size()),
            .constants = vsConstantEntries.data(),
            .bufferCount = 0,
            .buffers = nullptr,
        },
        .primitive =
        {
            .topology = wgpu::PrimitiveTopology::TriangleList,
            .stripIndexFormat = wgpu::IndexFormat::Undefined,
            .frontFace = frontFace,
            .cullMode = wgpu::CullMode::Back,
            .unclippedDepth = false,
        },
        .depthStencil = nullptr, // No depth/stencil for this pipeline
        .multisample =
        {
            .count = 1,
            .mask = 0xFFFFFFFF,
            .alphaToCoverageEnabled = false,
        },
        .fragment = &fragmentState,
    };

    auto pipeline = gpuDevice.CreateRenderPipeline(&desc);

    return pipeline;
}

/// NOTE: Safari barfs if we configure pipeline overrides that aren't used in a shader stage.
// E.g. if we pass "foo" as an override but the fragment shader doesn't use it, Safari will
// complain. Each stage (vertex/fragment) needs its own set of overrides.

Result<wgpu::RenderPipeline>
CreateSpritePipeline(const wgpu::Device& gpuDevice,
    const wgpu::PipelineLayout& pipelineLayout,
    const wgpu::TextureFormat targetFormat,
    const Renderer::Params& params)
{
    constexpr ShaderInfo kShaderInfo{ .Label = "SpriteShader", .Code = kSpriteShaderCode };

    // Vertex shader overrides
    const wgpu::ConstantEntry vsOverrides[] //
        {
            {
                .key = "logicalTargetWidth",
                .value = static_cast<double>(params.LogicalDisplayWidth),
            },
            {
                .key = "logicalTargetHeight",
                .value = static_cast<double>(params.LogicalDisplayHeight),
            },
            {
                .key = "cellPixelsPerSide",
                .value = static_cast<double>(params.CellPixelsPerSide),
            },
            {
                .key = kPipelineOverrideKey_shadowPass,
                .value = 0,
            },
        };

    // Fragment shader overrides
    const wgpu::ConstantEntry fsOverrides[] //
        {
            {
                .key = kPipelineOverrideKey_shadowPass,
                .value = 0,
            },
        };

    GG_GPU_ERROR_SCOPE(gpuDevice, kShaderInfo.Label);

    auto pipelineResult = CreateRenderPipeline(gpuDevice,
        targetFormat,
        kShaderInfo,
        pipelineLayout,
        vsOverrides,
        fsOverrides);

    GG_CHECK(pipelineResult, "Failed to create render pipeline: {}", kShaderInfo.Label);

    return pipelineResult;
}

Result<wgpu::RenderPipeline>
CreateSpriteShadowPipeline(const wgpu::Device& gpuDevice,
    const wgpu::PipelineLayout& pipelineLayout,
    const wgpu::TextureFormat targetFormat,
    const Renderer::Params& params)
{
    constexpr ShaderInfo kShaderInfo{ .Label = "SpriteShadowShader", .Code = kSpriteShaderCode };

    // Vertex shader overrides
    const wgpu::ConstantEntry vsOverrides[] //
        {
            {
                .key = "logicalTargetWidth",
                .value = static_cast<double>(params.LogicalDisplayWidth),
            },
            {
                .key = "logicalTargetHeight",
                .value = static_cast<double>(params.LogicalDisplayHeight),
            },
            {
                .key = "cellPixelsPerSide",
                .value = static_cast<double>(params.CellPixelsPerSide),
            },
            {
                .key = kPipelineOverrideKey_shadowPass,
                .value = 1,
            },
        };

    // Fragment shader overrides
    const wgpu::ConstantEntry fsOverrides[] //
        {
            {
                .key = kPipelineOverrideKey_shadowPass,
                .value = 1,
            },
        };

    GG_GPU_ERROR_SCOPE(gpuDevice, kShaderInfo.Label);

    auto pipelineResult = CreateRenderPipeline(gpuDevice,
        targetFormat,
        kShaderInfo,
        pipelineLayout,
        vsOverrides,
        fsOverrides);

    GG_CHECK(pipelineResult, "Failed to create render pipeline: {}", kShaderInfo.Label);

    return pipelineResult;
}

Result<wgpu::RenderPipeline>
CreateTileMapPipeline(const wgpu::Device& gpuDevice,
    const wgpu::TextureFormat targetFormat,
    const Renderer::Params& params)
{
    const ShaderInfo kShaderInfo{ .Label = "TileMapShader", .Code = kTileMapShaderCode };

    // Vertex shader overrides
    const wgpu::ConstantEntry vsOverrides[] //
        {
            {
                .key = "logicalTargetWidth",
                .value = static_cast<double>(params.LogicalDisplayWidth),
            },
            {
                .key = "logicalTargetHeight",
                .value = static_cast<double>(params.LogicalDisplayHeight),
            },
            {
                .key = "cellPixelsPerSide",
                .value = static_cast<double>(params.CellPixelsPerSide),
            },
            {
                .key = "sheetTilesPerSide",
                .value = static_cast<double>(params.SheetTilesPerSide),
            },
        };

    // Fragment shader overrides (empty)
    const std::span<const wgpu::ConstantEntry> fsOverrides;

    GG_GPU_ERROR_SCOPE(gpuDevice, kShaderInfo.Label);

    auto pipelineResult = CreateRenderPipeline(gpuDevice,
        targetFormat,
        kShaderInfo,
        nullptr,
        vsOverrides,
        fsOverrides);

    GG_CHECK(pipelineResult, "Failed to create render pipeline: {}", kShaderInfo.Label);

    return pipelineResult;
}

Result<wgpu::RenderPipeline>
CreateRectanglePipeline(const wgpu::Device& gpuDevice,
    const wgpu::TextureFormat targetFormat,
    const Renderer::Params& params)
{
    const ShaderInfo kShaderInfo{ .Label = "RectangleShader", .Code = kRectangleShaderCode };

    // Vertex shader overrides
    const wgpu::ConstantEntry vsOverrides[] //
        {
            {
                .key = "logicalTargetWidth",
                .value = static_cast<double>(params.LogicalDisplayWidth),
            },
            {
                .key = "logicalTargetHeight",
                .value = static_cast<double>(params.LogicalDisplayHeight),
            },
            {
                .key = "cellPixelsPerSide",
                .value = static_cast<double>(params.CellPixelsPerSide),
            },
        };

    // Fragment shader overrides (empty)
    const std::span<const wgpu::ConstantEntry> fsOverrides;

    GG_GPU_ERROR_SCOPE(gpuDevice, kShaderInfo.Label);

    auto pipelineResult = CreateRenderPipeline(gpuDevice,
        targetFormat,
        kShaderInfo,
        nullptr,
        vsOverrides,
        fsOverrides);

    GG_CHECK(pipelineResult, "Failed to create render pipeline: {}", kShaderInfo.Label);

    return pipelineResult;
}

wgpu::RenderPassEncoder
CreateRenderPassEncoder(const wgpu::CommandEncoder& cmdEncoder,
    const wgpu::Texture& renderTarget,
    const wgpu::TextureFormat targetFormat)
{
    const wgpu::TextureViewDescriptor viewDesc //
        {
            .format = targetFormat,
        };

    const wgpu::RenderPassColorAttachment attachment //
        {
            .view = renderTarget.CreateView(&viewDesc),
            .loadOp = wgpu::LoadOp::Clear,
            .storeOp = wgpu::StoreOp::Store,
            .clearValue = { .r = 0.0f, .g = 0.0f, .b = 0.0f, .a = 1.0f },
        };

    const wgpu::RenderPassDescriptor renderPassDesc //
        {
            .label = "Renderer",
            .colorAttachmentCount = 1,
            .colorAttachments = &attachment,
        };

    return cmdEncoder.BeginRenderPass(&renderPassDesc);
}

wgpu::BindGroup
CreateSpriteShaderBindGroup0(const wgpu::Device& gpuDevice,
    const wgpu::BindGroupLayout& layout,
    const wgpu::Buffer& spriteStateBuffer,
    const wgpu::Buffer& cellMapParamsBuffer)
{
    const wgpu::BindGroupEntry entries[] //
        { {
              .binding = 0,
              .buffer = spriteStateBuffer,
          },
            {
                .binding = 1,
                .buffer = cellMapParamsBuffer,
            } };

    const wgpu::BindGroupDescriptor desc //
        {
            .label = "SpriteShaderBindGroup0",
            .layout = layout,
            .entryCount = std::size(entries),
            .entries = &entries[0],
        };

    return gpuDevice.CreateBindGroup(&desc);
}

wgpu::BindGroup
CreateMapShaderBindGroup0(const wgpu::Device& gpuDevice,
    const wgpu::BindGroupLayout& layout,
    const wgpu::Buffer& cellMapParamsBuffer)
{
    const wgpu::BindGroupEntry entries[] //
        {
            {
                .binding = 0,
                .buffer = cellMapParamsBuffer,
            },
        };

    const wgpu::BindGroupDescriptor desc //
        {
            .label = "MapShaderBindGroup0",
            .layout = layout,
            .entryCount = std::size(entries),
            .entries = &entries[0],
        };

    return gpuDevice.CreateBindGroup(&desc);
}

wgpu::BindGroup
CreateRectangleShaderBindGroup0(const wgpu::Device& gpuDevice,
    const wgpu::BindGroupLayout& layout,
    const wgpu::Buffer& rectangleStateBuffer,
    const wgpu::Buffer& cellMapParamsBuffer)
{
    const wgpu::BindGroupEntry entries[] //
        { {
              .binding = 0,
              .buffer = rectangleStateBuffer,
          },
            {
                .binding = 1,
                .buffer = cellMapParamsBuffer,
            } };

    const wgpu::BindGroupDescriptor desc //
        {
            .label = "RectangleShaderBindGroup0",
            .layout = layout,
            .entryCount = std::size(entries),
            .entries = &entries[0],
        };

    return gpuDevice.CreateBindGroup(&desc);
}
} // namespace

Result<Renderer>
Renderer::Create(const Params& params, const WebGpu& webGpu)
{
    return Renderer{ params, webGpu };
}

Renderer::Renderer(const Params& params, const WebGpu& webGpu)
    : m_Params(params),
      m_WebGpu(&webGpu)
{
}

const WebGpu&
Renderer::GetWebGpu() const
{
    return *m_WebGpu;
}

glm::uvec2
Renderer::GetLogicalDisplaySize() const
{
    return glm::uvec2{ m_Params.LogicalDisplayWidth, m_Params.LogicalDisplayHeight };
}

uint32_t
Renderer::GetCellPixelsPerSide() const
{
    return m_Params.CellPixelsPerSide;
}

Renderer::ProjectionType
// NOLINTNEXTLINE(readability-convert-member-functions-to-static)
Renderer::GetProjectionType() const
{
    return ProjectionType::ThreeQuarter;
}

const glm::mat2x2&
Renderer::GetProjectionMatrix() const
{
    switch(GetProjectionType())
    {
        case ProjectionType::Orthographic:
            return kOrthographicProj;
        case ProjectionType::Isometric:
            return kIsometricProj;
        case ProjectionType::ThreeQuarter:
            return kThreeQuarterProj;
    }
}

Result<>
Renderer::QueueSprite(const SpriteFrame& spriteFrame, const Transform2D& transform)
{
    return QueueSprite(spriteFrame, transform, 0);
}

Result<>
Renderer::QueueSprite(
    const SpriteFrame& spriteFrame, const Transform2D& transform, const uint32_t priority)
{
    GG_CHECKB(m_SpriteDrawQueue.size() < m_SpriteDrawQueue.capacity(),
        "Exceeded sprite draw queue");

    m_SpriteDrawQueue.push_back( //
        {
            .Transform = transform,
            .SpriteFrame = spriteFrame,
            .SortTieBreaker = m_SpriteDrawQueue.size(),
            .Priority = priority,
        });

    return Result<>::Ok;
}
Result<>
Renderer::QueueSpriteAndShadow(const SpriteFrame& spriteFrame, const Transform2D& transform)
{
    GG_CHECKB(m_SpriteDrawQueue.size() < m_SpriteDrawQueue.capacity(),
        "Exceeded sprite draw queue");
    GG_CHECKB(m_SpriteShadowQueue.size() < m_SpriteShadowQueue.capacity(),
        "Exceeded sprite draw queue");

    m_SpriteDrawQueue.push_back( //
        {
            .Transform = transform,
            .SpriteFrame = spriteFrame,
            .SortTieBreaker = m_SpriteDrawQueue.size(),
        });

    m_SpriteShadowQueue.push_back( //
        {
            .Transform = transform,
            .SpriteFrame = spriteFrame,
            .SortTieBreaker = m_SpriteShadowQueue.size(),
        });

    return Result<>::Ok;
}

Result<>
Renderer::QueueRectangle(
    const Rectf& rectangle, const Transform2D& transform, const glm::vec4& color)
{
    GG_CHECKB(m_RectangleDrawQueue.size() < m_RectangleDrawQueue.capacity(),
        "Exceeded rectangle draw queue");

    m_RectangleDrawQueue.push_back( //
        {
            .Transform = transform,
            .Rectangle = rectangle,
            .color = color,
        });

    return Result<>::Ok;
}

Result<wgpu::Texture>
Renderer::RenderText(const Font& font,
    const std::string_view text,
    const float fontSize,
    const glm::vec4& color) const
{
    const SDL_Color sdlColor //
        {
            .r = static_cast<Uint8>(color.r * 255.0f),
            .g = static_cast<Uint8>(color.g * 255.0f),
            .b = static_cast<Uint8>(color.b * 255.0f),
            .a = static_cast<Uint8>(color.a * 255.0f),
        };

    // FIXME(KB) - this purges the glyph cache in SDL_ttf, which can be expensive if done
    // frequently.
    GG_CHECKB(TTF_SetFontSize(font.GetFont(), fontSize),
        "Failed to set font size: {}",
        SDL_GetError());

    SDL_Surface* surface =
        TTF_RenderText_Blended(font.GetFont(), text.data(), text.length(), sdlColor);
    GG_CHECKB(surface, "Failed to render text: {}", SDL_GetError());

    auto cleanup = GG_DEFER
    {
        SDL_DestroySurface(surface);
    };

    const uint32_t width = static_cast<uint32_t>(surface->w);
    const uint32_t height = static_cast<uint32_t>(surface->h);
    const uint32_t rowPitch = static_cast<uint32_t>(surface->pitch);
    const size_t size = static_cast<size_t>(surface->h) * static_cast<size_t>(surface->pitch);
    const std::span<const std::byte> pixels(static_cast<const std::byte*>(surface->pixels), size);

    return m_WebGpu->CreateTexture(width,
        height,
        rowPitch,
        // SDL use ARGB format for the surface pixels,
        // which is the same as BGRA8Unorm on little endian.
        wgpu::TextureFormat::BGRA8Unorm,
        pixels,
        "TextTexture");
}

Result<wgpu::Texture>
Renderer::RenderOutlineText(const Font& font,
    const std::string_view text,
    const float fontSize,
    const float outlineThickness,
    const glm::vec4& color) const
{
    if(0 == outlineThickness)
    {
        return RenderText(font, text, fontSize, color);
    }

    constexpr SDL_Color sdlOutlineColor //
        {
            .r = 0,
            .g = 0,
            .b = 0,
            .a = 255,
        };
    const SDL_Color sdlColor //
        {
            .r = static_cast<Uint8>(color.r * 255.0f),
            .g = static_cast<Uint8>(color.g * 255.0f),
            .b = static_cast<Uint8>(color.b * 255.0f),
            .a = static_cast<Uint8>(color.a * 255.0f),
        };

    // FIXME(KB) - this purges the glyph cache in SDL_ttf, which can be expensive if done
    // frequently.
    GG_CHECKB(TTF_SetFontSize(font.GetFont(), fontSize),
        "Failed to set font size: {}",
        SDL_GetError());

    GG_CHECKB(TTF_SetFontOutline(font.GetFont(), static_cast<int>(outlineThickness)),
        "Failed to set font outline: {}",
        SDL_GetError());

    auto restoreFont = GG_DEFER
    {
        // On error restore the font to no outline.
        TTF_SetFontOutline(font.GetFont(), 0);
    };

    SDL_Surface* outline =
        TTF_RenderText_Blended(font.GetFont(), text.data(), text.length(), sdlOutlineColor);
    GG_CHECKB(outline, "Failed to render text: {}", SDL_GetError());

    auto cleanupOutline = GG_DEFER
    {
        SDL_DestroySurface(outline);
    };

    GG_CHECKB(TTF_SetFontOutline(font.GetFont(), 0),
        "Failed to set font outline: {}",
        SDL_GetError());

    SDL_Surface* fill =
        TTF_RenderText_Blended(font.GetFont(), text.data(), text.length(), sdlColor);
    GG_CHECKB(fill, "Failed to render text: {}", SDL_GetError());

    auto cleanupFill = GG_DEFER
    {
        SDL_DestroySurface(fill);
    };

    const SDL_Rect dst //
        {
            .x = static_cast<int>(outlineThickness),
            .y = static_cast<int>(outlineThickness),
            .w = fill->w,
            .h = fill->h,
        };
    GG_CHECKB(SDL_SetSurfaceBlendMode(fill, SDL_BLENDMODE_BLEND),
        "Failed to set surface blend mode: {}",
        SDL_GetError());

    GG_CHECKB(SDL_BlitSurface(fill, nullptr, outline, &dst),
        "Failed to blit surface: {}",
        SDL_GetError());

    const uint32_t width = static_cast<uint32_t>(outline->w);
    const uint32_t height = static_cast<uint32_t>(outline->h);
    const uint32_t rowPitch = static_cast<uint32_t>(outline->pitch);
    const size_t size = static_cast<size_t>(outline->h) * static_cast<size_t>(outline->pitch);

    const std::span<const std::byte> pixels(static_cast<const std::byte*>(outline->pixels), size);

    return m_WebGpu->CreateTexture(width,
        height,
        rowPitch,
        // SDL use ARGB format for the surface pixels,
        // which is the same as BGRA8Unorm on little endian.
        wgpu::TextureFormat::BGRA8Unorm,
        pixels,
        "TextTexture");
}

Result<wgpu::BindGroup>
Renderer::CreateSpriteTextureBindGroup(const wgpu::Texture& texture)
{
    GG_CHECK(EnsurePipelines(), "Failed to ensure pipelines");

    const wgpu::TextureViewDescriptor viewDesc //
        {
            .dimension = wgpu::TextureViewDimension::e2DArray,
        };

    const wgpu::BindGroupEntry entries[] //
        {
            {
                .binding = 0,
                .textureView = texture.CreateView(&viewDesc),
            },
            {
                .binding = 1,
                .sampler = m_WebGpu->GetDefaultSampler(),
            },
        };

    const wgpu::BindGroupDescriptor desc //
        {
            .label = "SpriteShaderBindGroup1",
            .layout = m_SpritePipeline.GetBindGroupLayout(1),
            .entryCount = std::size(entries),
            .entries = &entries[0],
        };

    return m_WebGpu->GetDevice().CreateBindGroup(&desc);
}

Result<wgpu::BindGroup>
Renderer::CreateTileSetTextureBindGroup(const wgpu::Texture& texture)
{
    GG_CHECK(EnsurePipelines(), "Failed to ensure pipelines");

    const wgpu::TextureViewDescriptor viewDesc //
        {
            .dimension = wgpu::TextureViewDimension::e2DArray,
        };

    const wgpu::BindGroupEntry entries[] //
        {
            {
                .binding = 0,
                .textureView = texture.CreateView(&viewDesc),
            },
            {
                .binding = 1,
                .sampler = m_WebGpu->GetDefaultSampler(),
            },
        };

    const wgpu::BindGroupDescriptor desc //
        {
            .label = "MapShaderBindGroup1",
            .layout = m_MapPipeline.GetBindGroupLayout(1),
            .entryCount = std::size(entries),
            .entries = &entries[0],
        };

    return m_WebGpu->GetDevice().CreateBindGroup(&desc);
}

void
Renderer::SetCameraPos(const glm::vec2& pos)
{
    m_CellMapParams.viewXY = pos;
}

const glm::vec2&
Renderer::GetCameraPos() const
{
    return m_CellMapParams.viewXY;
}

Result<>
Renderer::Render(const Level& level)
{
    auto cleanup = GG_DEFER
    {
        m_GpuSpriteStates.clear();
        m_RectangleStates.clear();
        m_SpriteDrawQueue.clear();
        m_SpriteShadowQueue.clear();
        m_RectangleDrawQueue.clear();
    };

    const wgpu::CommandEncoder cmdEncoder = m_WebGpu->GetDevice().CreateCommandEncoder();
    GG_CHECKB(cmdEncoder, "Failed to create command encoder");

    auto renderTargetResult = m_WebGpu->GetSwapchainTexture();
    GG_CHECK(renderTargetResult, "Failed to acquire swapchain texture");
    const wgpu::Texture& renderTarget = *renderTargetResult;

    const wgpu::RenderPassEncoder renderPass = CreateRenderPassEncoder(cmdEncoder,
        renderTarget,
        m_WebGpu->GetSwapchainTextureViewFormat());
    GG_CHECK(renderPass, "Failed to create render pass");

    GG_CHECK(SetViewport(renderTarget, renderPass), "Failed to set viewport");

    GG_CHECK(EnsurePipelines(), "Failed to ensure pipeline");

    GG_CHECK(CommitSpriteDrawQueueToGpu(), "Failed to commit sprite draw queue to GPU");

    GG_CHECK(RenderCellMap(level.GetCellMap(), renderPass), "Failed to render map");
    GG_CHECK(RenderShadows(renderPass), "Failed to render shadows");
    GG_CHECK(RenderSprites(renderPass), "Failed to render sprites");
    GG_CHECK(RenderRectangles(renderPass), "Failed to render rectangles");

    renderPass.End();

    const wgpu::CommandBuffer commandBuffer = cmdEncoder.Finish();
    GG_CHECK(commandBuffer, "Failed to finish command buffer");

    m_WebGpu->GetQueue().Submit(1, &commandBuffer);

    return Result<>::Ok;
}

// private:

Result<>
Renderer::CommitSpriteDrawQueueToGpu()
{
    if(m_SpriteDrawQueue.empty() && m_SpriteShadowQueue.empty())
    {
        return Result<>::Ok;
    }

    // Sort sprites.  Shadows don't need to be sorted.
    if(GetProjectionType() == ProjectionType::Isometric)
    {
        // Sort so that sprites render in the correct order for an isometric projection.
        std::ranges::sort(m_SpriteDrawQueue,
            [](const SpriteDrawRecord& a, const SpriteDrawRecord& b)
            {
                if(a.Priority != b.Priority)
                {
                    // Higher priority sprites are rendered on top of lower priority ones,
                    // so render lower priority sprites first.
                    return a.Priority < b.Priority;
                }

                const float aval = a.Transform.Pos.y - a.Transform.Pos.x;
                const float bval = b.Transform.Pos.y - b.Transform.Pos.x;

                if(aval != bval)
                {
                    return aval > bval;
                }
                return std::less<>()(a.SortTieBreaker, b.SortTieBreaker);
            });
    }
    else
    {
        // Sort so that sprites render in the correct order for a top-down projection.
        std::ranges::sort(m_SpriteDrawQueue,
            [](const SpriteDrawRecord& a, const SpriteDrawRecord& b)
            {
                if(a.Priority != b.Priority)
                {
                    // Higher priority sprites are rendered on top of lower priority ones,
                    // so render lower priority sprites first.
                    return a.Priority < b.Priority;
                }

                const float aval = a.Transform.Pos.y;
                const float bval = b.Transform.Pos.y;

                if(aval != bval)
                {
                    return aval > bval;
                }
                return std::less<>()(a.SortTieBreaker, b.SortTieBreaker);
            });
    }

    GG_ASSERT(m_GpuSpriteStates.empty());

    // Copy sprite data to GPU

    const std::span<const SpriteDrawRecord> queues[] //
        {
            { m_SpriteDrawQueue },
            { m_SpriteShadowQueue },
        };

    for(const std::span<const SpriteDrawRecord>& queue : queues)
    {
        for(const SpriteDrawRecord& rec : queue)
        {
            const SpriteFrame& spriteFrame = rec.SpriteFrame;
            GpuSpriteState& spriteState = m_GpuSpriteStates.emplace_back();

            spriteState.cellXY = rec.Transform.Pos;

            spriteState.pivot = spriteFrame.GetPivot();

            spriteState.tint = spriteFrame.GetTint();

            const Rect& srcRect = spriteFrame.GetSrcRect();

            spriteState.srcRect = glm::vec4{ srcRect.Origin(), srcRect.Size() };

            spriteState.dstRect =
                glm::vec4{ -spriteFrame.GetPivot(), srcRect.Size() } * rec.Transform.Scale;
        }
    }

    GG_CHECK(EnsureSpriteStateBuffer(sizeof(GpuSpriteState) * m_GpuSpriteStates.size()),
        "Failed to ensure sprite state buffer");

    // Update the sprite state buffer with the current sprite states
    m_WebGpu->GetQueue().WriteBuffer(m_SpriteStateBuffer,
        0,
        m_GpuSpriteStates.data(),
        sizeof(GpuSpriteState) * std::size(m_GpuSpriteStates));

    return Result<>::Ok;
}

Result<>
Renderer::RenderCellMap(const CellMap& cellMap, const wgpu::RenderPassEncoder& renderPass)
{
    GG_CHECK(EnsureTileMapShaderBuffers(), "Failed to ensure cell map params buffer");
    GG_CHECK(EnsureCellMapBindGroups(), "Failed to ensure cell map bind groups");

    m_CellMapParams.proj = GetProjectionMatrix();
    m_CellMapParams.cellMapCellsPerSide = cellMap.GetCellsPerSide();

    m_WebGpu->GetQueue().WriteBuffer(m_CellMapParamsBuffer,
        0,
        &m_CellMapParams,
        sizeof(m_CellMapParams));

    renderPass.SetBindGroup(0, m_MapBindGroup0);
    renderPass.SetBindGroup(1, cellMap.GetTileSetBindGroup());
    renderPass.SetPipeline(m_MapPipeline);

    const uint32_t instanceCount = cellMap.GetCellsPerLayer();
    for(uint32_t layer = 0; layer < cellMap.GetLayerCount(); ++layer)
    {
        const uint32_t firstInstance = layer * instanceCount;
        renderPass.Draw(kVerticesPerQuad, instanceCount, 0, firstInstance);
    }

    return Result<>::Ok;
}

Result<>
Renderer::RenderShadows(const wgpu::RenderPassEncoder& renderPass)
{
    if(m_SpriteShadowQueue.empty())
    {
        return Result<>::Ok;
    }

    GG_CHECK(EnsureSpriteBindGroups(), "Failed to ensure sprite bind groups");

    renderPass.SetBindGroup(0, m_SpriteBindGroup0);
    renderPass.SetPipeline(m_SpriteShadowPipeline);

    // Start instance index after the last sprite in the draw queue.
    uint32_t instanceIndex = static_cast<uint32_t>(m_SpriteDrawQueue.size());

    for(const SpriteDrawRecord& rec : m_SpriteShadowQueue)
    {
        const SpriteFrame& spriteFrame = rec.SpriteFrame;
        renderPass.SetBindGroup(1, spriteFrame.GetTextureBindGroup());
        renderPass.Draw(kVerticesPerQuad, 1, 0, instanceIndex);
        ++instanceIndex;
    }

    return Result<>::Ok;
}

Result<>
Renderer::RenderSprites(const wgpu::RenderPassEncoder& renderPass)
{
    if(m_SpriteDrawQueue.empty())
    {
        return Result<>::Ok;
    }

    GG_CHECK(EnsureSpriteBindGroups(), "Failed to ensure sprite bind groups");

    renderPass.SetBindGroup(0, m_SpriteBindGroup0);
    renderPass.SetPipeline(m_SpritePipeline);

    uint32_t instanceIndex = 0;

    for(const SpriteDrawRecord& rec : m_SpriteDrawQueue)
    {
        const SpriteFrame& spriteFrame = rec.SpriteFrame;
        renderPass.SetBindGroup(1, spriteFrame.GetTextureBindGroup());
        renderPass.Draw(kVerticesPerQuad, 1, 0, instanceIndex);
        ++instanceIndex;
    }

    return Result<>::Ok;
}

Result<>
Renderer::RenderRectangles(const wgpu::RenderPassEncoder& renderPass)
{
    if(m_RectangleDrawQueue.empty())
    {
        return Result<>::Ok;
    }

    // Copy rectangle data to GPU
    for(const RectangleDrawRecord& rec : m_RectangleDrawQueue)
    {
        const Rectf& rect = rec.Rectangle;
        GpuRectangleState& rectState = m_RectangleStates.emplace_back();

        rectState.xywh = glm::vec4(rect.x, rect.y, rect.w, rect.h);
        rectState.color = rec.color;
        rectState.cellXY = rec.Transform.Pos;
    }

    GG_CHECK(EnsureRectangleStateBuffer(sizeof(GpuRectangleState) * m_RectangleStates.size()),
        "Failed to ensure rectangle state buffer");
    GG_CHECK(EnsureRectangleBindGroups(), "Failed to ensure rectangle bind groups");

    // Update the rectangle state buffer with the current rectangle states
    m_WebGpu->GetQueue().WriteBuffer(m_RectangleStateBuffer,
        0,
        m_RectangleStates.data(),
        sizeof(GpuRectangleState) * std::size(m_RectangleStates));

    renderPass.SetBindGroup(0, m_RectangleBindGroup0);
    renderPass.SetPipeline(m_RectanglePipeline);

    const uint32_t rectangleCount = static_cast<uint32_t>(m_RectangleDrawQueue.size());
    renderPass.Draw(kVerticesPerQuad, rectangleCount, 0, 0);

    return Result<>::Ok;
}

Result<>
Renderer::SetViewport(const wgpu::Texture& renderTarget,
    const wgpu::RenderPassEncoder& renderPass) const
{
    const float ldw = static_cast<float>(m_Params.LogicalDisplayWidth);
    const float ldh = static_cast<float>(m_Params.LogicalDisplayHeight);

    const float rtW = static_cast<float>(renderTarget.GetWidth());
    const float rtH = static_cast<float>(renderTarget.GetHeight());
    const float scale = std::min(rtW / ldw, rtH / ldh);
    const float vpW = ldw * scale;
    const float vpH = ldh * scale;
    const float vpX = (rtW - vpW) / 2;
    const float vpY = (rtH - vpH) / 2;

    renderPass.SetViewport(vpX, vpY, vpW, vpH, 0.0f, 1.0f);

    const float fleft = std::floor(vpX);
    const float ftop = std::floor(vpY);
    const float fright = std::ceil(vpX + vpW);
    const float fbottom = std::ceil(vpY + vpH);

    const uint32_t left = static_cast<uint32_t>(std::max(fleft, 0.0f));
    const uint32_t top = static_cast<uint32_t>(std::max(ftop, 0.0f));
    const uint32_t right = static_cast<uint32_t>(std::min(fright, rtW));
    const uint32_t bottom = static_cast<uint32_t>(std::min(fbottom, rtH));

    renderPass.SetScissorRect(left, top, right - left, bottom - top);

    return Result<>::Ok;
}

Result<>
Renderer::EnsurePipelines()
{
    const wgpu::TextureFormat targetFormat = m_WebGpu->GetSwapchainTextureViewFormat();

    // Safari barfs if we condfigure pipeline overrides that aren't used in a shader stage.
    // E.g. if we pass "foo" as an override but the fragment shader doesn't use it, Safari will
    // complain. Each stage (vertex/fragment) needs its own set of overrides.

    if(!m_SpriteShaderPipelineLayout)
    {
        auto spriteShaderLayoutResult =
            CreateSpriteShaderRenderPipelineLayout(m_WebGpu->GetDevice());
        GG_CHECK(spriteShaderLayoutResult, "Failed to create sprite shader render pipeline layout");
        m_SpriteShaderPipelineLayout = std::move(*spriteShaderLayoutResult);
    }

    if(!m_SpritePipeline || m_RenderTargetFormat != targetFormat)
    {
        auto pipelineResult = CreateSpritePipeline(m_WebGpu->GetDevice(),
            m_SpriteShaderPipelineLayout,
            targetFormat,
            m_Params);
        GG_CHECK(pipelineResult);
        m_SpritePipeline = std::move(*pipelineResult);
    }

    if(!m_SpriteShadowPipeline || m_RenderTargetFormat != targetFormat)
    {
        auto pipelineResult = CreateSpriteShadowPipeline(m_WebGpu->GetDevice(),
            m_SpriteShaderPipelineLayout,
            targetFormat,
            m_Params);
        GG_CHECK(pipelineResult);
        m_SpriteShadowPipeline = std::move(*pipelineResult);
    }

    if(!m_MapPipeline || m_RenderTargetFormat != targetFormat)
    {
        auto pipelineResult = CreateTileMapPipeline(m_WebGpu->GetDevice(), targetFormat, m_Params);
        GG_CHECK(pipelineResult);
        m_MapPipeline = std::move(*pipelineResult);
    }

    if(!m_RectanglePipeline || m_RenderTargetFormat != targetFormat)
    {
        auto pipelineResult =
            CreateRectanglePipeline(m_WebGpu->GetDevice(), targetFormat, m_Params);
        GG_CHECK(pipelineResult);
        m_RectanglePipeline = std::move(*pipelineResult);
    }

    m_RenderTargetFormat = targetFormat;

    return Result<>::Ok;
}

Result<>
Renderer::EnsureSpriteStateBuffer(const size_t size)
{
    if(!m_SpriteStateBuffer || m_SpriteStateBuffer.GetSize() < size)
    {
        m_SpriteStateBuffer =
            m_WebGpu->CreateStorageBuffer(static_cast<uint32_t>(size), "SpriteStateBuffer");
        GG_CHECK(m_SpriteStateBuffer, "Failed to create sprite state buffer");

        // Need to recreate the bind group.
        m_SpriteBindGroup0 = {};
    }

    return Result<>::Ok;
}

Result<>
Renderer::EnsureTileMapShaderBuffers()
{
    if(!m_CellMapParamsBuffer)
    {
        m_CellMapParamsBuffer =
            m_WebGpu->CreateUniformBuffer(sizeof(GpuCellMapParams), "CellMapParams");
        GG_CHECK(m_CellMapParamsBuffer, "Failed to create cell map params buffer");
    }

    return Result<>::Ok;
}

Result<>
Renderer::EnsureRectangleStateBuffer(const size_t size)
{
    if(!m_RectangleStateBuffer || m_RectangleStateBuffer.GetSize() < size)
    {
        m_RectangleStateBuffer =
            m_WebGpu->CreateStorageBuffer(static_cast<uint32_t>(size), "RectangleStateBuffer");
        GG_CHECK(m_RectangleStateBuffer, "Failed to create rectangle state buffer");

        // Need to recreate the bind group.
        m_RectangleBindGroup0 = {};
    }

    return Result<>::Ok;
}

Result<>
Renderer::EnsureSpriteBindGroups()
{
    if(!m_SpriteBindGroup0)
    {
        m_SpriteBindGroup0 = CreateSpriteShaderBindGroup0(m_WebGpu->GetDevice(),
            m_SpritePipeline.GetBindGroupLayout(0),
            m_SpriteStateBuffer,
            m_CellMapParamsBuffer);

        GG_CHECK(m_SpriteBindGroup0, "Failed to create sprite bind group 0");
    }

    return Result<>::Ok;
}

Result<>
Renderer::EnsureCellMapBindGroups()
{
    if(!m_MapBindGroup0)
    {
        m_MapBindGroup0 = CreateMapShaderBindGroup0(m_WebGpu->GetDevice(),
            m_MapPipeline.GetBindGroupLayout(0),
            m_CellMapParamsBuffer);

        GG_CHECK(m_MapBindGroup0, "Failed to create map bind group 0");
    }

    return Result<>::Ok;
}

Result<>
Renderer::EnsureRectangleBindGroups()
{
    if(!m_RectangleBindGroup0)
    {
        m_RectangleBindGroup0 = CreateRectangleShaderBindGroup0(m_WebGpu->GetDevice(),
            m_RectanglePipeline.GetBindGroupLayout(0),
            m_RectangleStateBuffer,
            m_CellMapParamsBuffer);

        GG_CHECK(m_RectangleBindGroup0, "Failed to create rectangle bind group 0");
    }

    return Result<>::Ok;
}