#pragma once

#include "InlineString.h"

#include <string_view>
#include <webgpu/webgpu_cpp.h>

/// Context information for GPU error scopes, including label, file path, and line number.
/// Label typically corresponds to the wgpu label assigned to a GPU resource.
struct GpuErrorContext
{
    constexpr static size_t MaxFilePathLength = 256;

    GpuErrorContext(const std::string_view label, const std::string_view filePath, int lineNumber)
        : Label(label),
          FilePath(filePath),
          LineNumber(lineNumber)
    {
    }
    InlineString<MaxFilePathLength> Label;
    InlineString<MaxFilePathLength> FilePath;
    int LineNumber{ 0 };
};

/// An RAII wrapper for GPU error scopes. Pushes an error scope on construction and pops it on destruction.
/// Don't use this class directly; use the GG_GPU_ERROR_SCOPE macro instead.
class GpuErrorScope
{
public:
    /// Constructs a GPU error scope and pushes it onto the device's error scope stack.
    /// the context object must remain valid until the callback is called, which
    /// usually happens sometime after the GpuErrorScope object is destroyed.
    /// Use the GG_GPU_ERROR_SCOPE macro to create error scopes instead of using this class directly.
    explicit GpuErrorScope(wgpu::Device device, GpuErrorContext& context)
        : m_Device(std::move(device))
        , m_Context(&context)
    {
        m_Device.PushErrorScope(wgpu::ErrorFilter::Validation);
    }

    ~GpuErrorScope();

    GpuErrorScope(const GpuErrorScope&) = delete;
    GpuErrorScope& operator=(const GpuErrorScope&) = delete;
    GpuErrorScope(GpuErrorScope&&) = delete;
    GpuErrorScope& operator=(GpuErrorScope&&) = delete;

private:
    wgpu::Device m_Device;
    GpuErrorContext* m_Context;
};

#define GG_GES_CAT_1(a, b) a##b
#define GG_GES_CAT(a, b) GG_GES_CAT_1(a, b)

#define GG_GPU_ERROR_SCOPE(device, label) \
    static GpuErrorContext GG_GES_CAT(gpu_error_context, __LINE__)(label, __FILE__, __LINE__); \
    const GpuErrorScope GG_GES_CAT(gpuErrorScope, __LINE__)(device, GG_GES_CAT(gpu_error_context, __LINE__))