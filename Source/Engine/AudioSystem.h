//-----------------------------------------------------------------
// Game Engine Object
// C++ Header - version v2_16 jan 2015
// Copyright DAE Programming Team
// http://www.digitalartsandentertainment.be/
//-----------------------------------------------------------------

#pragma once

struct IAudioSystem
{
    virtual ~IAudioSystem() = default;

    HRESULT intialize();

    // Placeholder API
    HRESULT create_source_voice();

    virtual HRESULT init() = 0;
};

std::shared_ptr<IAudioSystem> create_audio_system();

#include <Xaudio2.h>

#if FEATURE_XAUDIO
class XAudioSystem final : public IAudioSystem
{
public:
    XAudioSystem() = default;
    ~XAudioSystem() override = default;

    XAudioSystem(XAudioSystem const& t) = delete;
    XAudioSystem& operator=(XAudioSystem const& t) = delete;

    HRESULT init() override;

    void cleanup();

    IXAudio2* get_xaudio() const { return m_p_xaudio2; }

private:
    IXAudio2* m_p_xaudio2 = nullptr;

    IXAudio2MasteringVoice* m_p_master_voice = nullptr;
};
#endif
