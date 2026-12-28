// SPDX-License-Identifier: GPL-3.0-only
#include "splash_audio.h"

namespace muse::android::splash {
bool Audio::open()
{
    if(m_context)return true;
    if(m_failed)return false;
    m_device=alcOpenDevice(nullptr);
    if(m_device)m_context=alcCreateContext(m_device,nullptr);
    if(!m_context||!alcMakeContextCurrent(m_context)){close();m_failed=true;return false;}
    alGenBuffers(ALsizei(m_buffers.size()),m_buffers.data());
    alGenSources(ALsizei(m_sources.size()),m_sources.data());
    if(alGetError()!=AL_NO_ERROR){close();m_failed=true;return false;}
    return true;
}
void Audio::pluck(bool flight,int rank,float pan)
{
    if(m_muted||!open())return;
    if(!alcMakeContextCurrent(m_context))return;
    int note=0;
    // Accents stay near the root/fifth; intervening plucks are freely
    // randomized within the same just-intoned pentatonic collection.
    if(flight&&rank%12==0){constexpr int accent[]={0,2,3,5,7,8,10,13};note=accent[m_rng()%std::size(accent)];}
    else note=3+int(m_rng()%12);
    if(note==m_last)note=3+(note-3+1+int(m_rng()%11)+12)%12;
    m_last=note;
    const unsigned buffer=unsigned(note)*2+m_rng()%2;
    if(!m_loaded[buffer]){
        const auto pcm=stringPcm(note,unsigned(m_rng()));
        alBufferData(m_buffers[buffer],AL_FORMAT_MONO16,pcm.data(),ALsizei(pcm.size()*sizeof(int16_t)),stringRate);
        if(alGetError()!=AL_NO_ERROR)return;
        m_loaded[buffer]=true;
    }
    ALuint source=0;
    for(unsigned i=0;i<m_sources.size();++i){
        const auto id=m_sources[(m_next+i)%m_sources.size()];ALint state=0;alGetSourcei(id,AL_SOURCE_STATE,&state);
        if(state!=AL_PLAYING){source=id;m_next=(m_next+i+1)%m_sources.size();break;}
    }
    if(!source){source=m_sources[m_next++%m_sources.size()];alSourceStop(source);}
    alSourcei(source,AL_BUFFER,ALint(m_buffers[buffer]));
    alSourcei(source,AL_SOURCE_RELATIVE,AL_TRUE);alSource3f(source,AL_POSITION,std::clamp(pan,-.85f,.85f),0,-1);
    alSourcef(source,AL_ROLLOFF_FACTOR,0);
    const float variation=.8f+.2f*float(m_rng()%100)/99;
    alSourcef(source,AL_GAIN,(flight?(rank%12==0?.082f:.032f):.31f)*variation);
    alSourcePlay(source);
    if(alGetError()==AL_NO_ERROR)++m_played;
}
void Audio::stop()
{
    if(m_context&&alcMakeContextCurrent(m_context))for(auto source:m_sources)if(source)alSourceStop(source);
}
void Audio::close()
{
    if(m_context){
        if(alcMakeContextCurrent(m_context)){
            for(auto source:m_sources)if(source){alSourceStop(source);alDeleteSources(1,&source);}
            for(auto buffer:m_buffers)if(buffer)alDeleteBuffers(1,&buffer);
            alcMakeContextCurrent(nullptr);
        }
        alcDestroyContext(m_context);
    }
    if(m_device)alcCloseDevice(m_device);
    m_context=nullptr;m_device=nullptr;m_sources.fill(0);m_buffers.fill(0);m_loaded.fill(false);
}
}
