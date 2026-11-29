#include "GpuErrorScope.h"

#include "Diag.h"

namespace
{
void
LogError(wgpu::PopErrorScopeStatus status,
    wgpu::ErrorType type,
    wgpu::StringView message,
    const GpuErrorContext* context)
{
    if(status != wgpu::PopErrorScopeStatus::Success)
    {
        GG_ERROR("WebGPU PopErrorScope failed: {} (status {}) (at {}:{} - {})",
            std::string_view(message),
            static_cast<unsigned>(status),
            Diag::GetRelativePath(context->FilePath.c_str()),
            context->LineNumber,
            context->Label);
        return;
    }

    if(type != wgpu::ErrorType::NoError)
    {
        GG_ERROR("WebGPU validation: {} (at {}:{} - {})",
            std::string_view(message),
            Diag::GetRelativePath(context->FilePath.c_str()),
            context->LineNumber,
            context->Label);
    }
}
} // namespace

GpuErrorScope::~GpuErrorScope()
{
    m_Device.PopErrorScope(wgpu::CallbackMode::AllowSpontaneous, LogError, m_Context);
}