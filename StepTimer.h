#pragma once

#include <cmath>
#include <cstdint>
#include <stdexcept>

#include <Windows.h>

class StepTimer
{
public:
    StepTimer() :
        m_elapsedTicks(0), m_totalTicks(0), m_leftOverTicks(0), m_frameCount(0),
        m_frameTicks(0), m_isFixedTimeStep(false), m_targetElapsedTicks(c_ticksPerSecond / 60)
    {
        // Note: According to MSDN, QPF / QPC will never return an error on modern Windows.
        // So, we don't need to check it.
        QueryPerformanceFrequency(&m_qpcFrequency);
        QueryPerformanceCounter(&m_qpcLastTime);

        // Initialize max delta to 1/10 of a second
        m_qpcMaxDelta = m_qpcFrequency.QuadPart / 10;
    }

    // Get elapsed time since the previous Update call
    int64_t GetUpdateDeltaTicks() const { return m_elapsedTicks; }
    double GetUpdateDeltaSeconds() const { return TicksToSeconds(m_elapsedTicks); }

    // Get total time since the start of the program
    int64_t GetTotalTicks() const { return m_totalTicks; }
    double GetTotalSeconds() const { return TicksToSeconds(m_totalTicks); }

    // These values are tied to the frame rate, not the update frequency -- could be different
    int64_t GetFrameCount() const { return m_frameCount; }
    int64_t GetFrameDeltaTicks() const { return m_frameTicks; }
    double GetFrameDeltaSeconds() const { return TicksToSeconds(m_frameTicks); }

    // Set whether to use fixed or variable timestep mode
    void SetFixedTimeStep(bool isFixedTimestep) { m_isFixedTimeStep = isFixedTimestep; }

    // Set how often to call Update when in fixed timestep mode
    void SetTargetUpdateDeltaTicks(int64_t target) { m_targetElapsedTicks = target; }
    void SetTargetUpdateDeltaSeconds(double target) { m_targetElapsedTicks = SecondsToTicks(target); }

    // Integer format represents time using 10000000 ticks per second
    static constexpr int64_t c_ticksPerSecond = 10000000;

    static constexpr double TicksToSeconds(int64_t ticks)
    {
        return 1.0 * ticks / c_ticksPerSecond;
    }
    static constexpr int64_t SecondsToTicks(double seconds)
    {
        return static_cast<int64_t>(seconds * c_ticksPerSecond);
    }

    // After an intentional timing discontinuity (for instance a blocking IO operation)
    // call this to avoid having the fixed timestep logic attempt a set of catch-up Update calls.
    void ResetElapsedTime()
    {
        QueryPerformanceCounter(&m_qpcLastTime);
        m_leftOverTicks = 0;
    }

    // Update timer state, calling the specified Update function the appropriate number of times
    template<typename T>
    void Tick(const T& update)
    {
        // Query the current time.
        LARGE_INTEGER currentTime;
        QueryPerformanceCounter(&currentTime);

        int64_t timeDelta = currentTime.QuadPart - m_qpcLastTime.QuadPart;
        m_qpcLastTime = currentTime;

        // Clamp excessively large time deltas
        if (timeDelta > m_qpcMaxDelta)
        {
            timeDelta = m_qpcMaxDelta;
        }

        // Convert QPC units into a canonical tick format.
        // This cannot overflow due to the previous clamp.
        timeDelta *= c_ticksPerSecond;
        timeDelta /= m_qpcFrequency.QuadPart;
        m_frameTicks = timeDelta;

        if (m_isFixedTimeStep)
        {
            // Fixed timestep update logic, clamp to avoid dropping frames too much
            if (std::abs(timeDelta - m_targetElapsedTicks) < c_ticksPerSecond / 4000)
            {
                timeDelta = m_targetElapsedTicks;
            }
            m_leftOverTicks += timeDelta;
            while (m_leftOverTicks >= m_targetElapsedTicks)
            {
                m_elapsedTicks = m_targetElapsedTicks;
                m_totalTicks += m_targetElapsedTicks;
                m_leftOverTicks -= m_targetElapsedTicks;
                update();
            }
        }
        else
        {
            // Variable timestep update logic
            m_elapsedTicks = timeDelta;
            m_totalTicks += timeDelta;
            m_leftOverTicks = 0;
            update();
        }

        // Frame count is zeros-based so, during the first frame's update(), it should remain zero
        m_frameCount++;
    }

private:
    // Source timing data uses QPC units
    LARGE_INTEGER m_qpcFrequency;
    LARGE_INTEGER m_qpcLastTime;
    int64_t m_qpcMaxDelta;

    // Derived timing data uses a canonical tick format
    int64_t m_elapsedTicks;
    int64_t m_totalTicks;
    int64_t m_leftOverTicks;
    int64_t m_frameCount;
    int64_t m_frameTicks;

    // Members for configuring fixed timestep mode
    bool m_isFixedTimeStep;
    int64_t m_targetElapsedTicks;
};
