#include "Timer.h"

#include <algorithm>

/// CountdownTimer

void
CountdownTimer::Start(const float duration)
{
    m_Duration = duration;
    m_Elapsed = 0;
}

float
CountdownTimer::GetDuration() const
{
    return m_Duration;
}

bool
CountdownTimer::IsExpired() const
{
    return m_Elapsed >= m_Duration;
}

float
CountdownTimer::GetRemaining() const
{
    return m_Duration - m_Elapsed;
}

void
CountdownTimer::Tick(float deltaTime)
{
    if(IsExpired())
    {
        return;
    }

    if(deltaTime >= GetRemaining())
    {
        m_Elapsed = m_Duration;
        return;
    }

    m_Elapsed += deltaTime;

    m_Elapsed = std::min(m_Elapsed, m_Duration);
}