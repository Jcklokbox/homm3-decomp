#ifndef HOMM3_PLATFORM_SOUNDINTRO_H
#define HOMM3_PLATFORM_SOUNDINTRO_H

#include "Platform/Sound.h"
#include <string>
#include <utility>

namespace platform {

// A game-thread sequence: one dedicated (non-pooled) cue before a named
// track. Actual device output, not an estimated duration nor the gameplay
// clock, decides when the transition is ready. The caller owns music policy
// and services this gate under its usual sound lock.
class SoundIntro {
    Sample m_cue = nullptr;
    std::string m_track;
    i32 m_loops = 0;
    bool m_pending = false;
    bool m_paused = false;
    bool m_started = false;

    void releaseCue()
    {
        if (m_cue)
            releaseSample(m_cue);
        m_cue = nullptr;
        m_started = false;
    }

public:
    SoundIntro() = default;
    ~SoundIntro() { cancel(); }
    SoundIntro(const SoundIntro&) = delete;
    SoundIntro& operator=(const SoundIntro&) = delete;

    void begin(SoundDevice device, const void* wave, i32 volume, bool paused = false)
    {
        cancel();
        m_pending = true;
        m_paused = paused;
        if (!device || !wave || volume <= 0)
            return;
        m_cue = allocateSample(device);
        if (!m_cue)
            return;
        setSampleFile(m_cue, wave);
        setSampleLoops(m_cue, 1);
        setSampleVolume(m_cue, volume);
        if (!m_paused) {
            startSample(m_cue);
            m_started = true;
        }
    }

    void arm(const char* track, i32 loops)
    {
        if (!m_pending)
            return;
        m_track = track ? track : "";
        m_loops = loops;
    }

    bool pending() const { return m_pending; }

    bool takeReady(std::string& track, i32& loops)
    {
        if (!m_pending || m_paused)
            return false;
        if (m_cue && m_started && sampleOutputActive(m_cue))
            return false;
        releaseCue();
        if (m_track.empty())
            return false;
        track = std::move(m_track);
        loops = m_loops;
        m_pending = false;
        return true;
    }

    void pause(bool paused)
    {
        if (!m_pending || m_paused == paused)
            return;
        m_paused = paused;
        if (!m_cue)
            return;
        if (!m_paused && !m_started) {
            startSample(m_cue);
            m_started = true;
        } else if (m_started) {
            pauseSampleOutput(m_cue, paused);
        }
    }

    void setVolume(i32 volume)
    {
        if (!m_cue)
            return;
        if (volume <= 0)
            releaseCue(); // a muted cue must never delay audible music
        else if (m_started)
            setSampleOutputVolume(m_cue, volume);
        else
            setSampleVolume(m_cue, volume);
    }

    void cancel()
    {
        releaseCue();
        m_track.clear();
        m_pending = false;
        m_paused = false;
    }
};

}

#endif
