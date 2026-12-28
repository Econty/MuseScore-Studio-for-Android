// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <AL/al.h>
#include <AL/alc.h>
#include <array>
#include <random>
#include "splash_strings.h"

namespace muse::android::splash {
class Audio {
public:
    ~Audio(){close();}
    bool muted() const {return m_muted;}
    void toggle(){m_muted=!m_muted;if(m_muted)stop();}
    void pluck(bool flight,int rank,float pan);
    unsigned played() const { return m_played; }
    void stop();
    void close();
private:
    bool open();
    ALCdevice* m_device=nullptr;
    ALCcontext* m_context=nullptr;
    std::array<ALuint,30> m_buffers{};
    std::array<bool,30> m_loaded{};
    std::array<ALuint,32> m_sources{};
    std::mt19937 m_rng{std::random_device{}()};
    unsigned m_next=0,m_played=0;
    int m_last=-1;
    bool m_muted=false,m_failed=false;
};
}
