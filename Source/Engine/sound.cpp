#include "engine.pch.h" // for compiler

#include "GameEngine.h"

#include "sound.h"
#include "AudioDecoder.h"
#include "AudioSystem.h"

// not for Win7
#if FEATURE_XAUDIO

//-----------------------------------------------------------------
// Sound methods
//-----------------------------------------------------------------
sound::sound(std::string const& filename_ref)
{
    Create(filename_ref);
    m_file_path = filename_ref;
}

sound::sound(int resource_id)
{
    std::string s_type("MP3");
    std::string file_name = std::to_string(resource_id) + "." + s_type;
    std::string resulting_filename;
    Extract(resource_id, s_type, resulting_filename);
    Create(resulting_filename);
}

sound::~sound()
{
    m_p_source_voice->Stop(0);
    m_p_source_voice->DestroyVoice();
    delete m_buffer.pAudioData;

    for (auto it = m_overlapping_voices.begin(); it != m_overlapping_voices.end(); ++it)
    {
        (*it)->Stop(0);
        (*it)->DestroyVoice();
    }
}

void sound::Extract(int resource_id, std::string const& type_ref, std::string& resulting_filename_ref)
{
    HRSRC hrsrc = FindResourceA(NULL, MAKEINTRESOURCEA(resource_id), type_ref.c_str());
    HGLOBAL h_loaded = LoadResource(NULL, hrsrc);
    LPVOID lp_lock = LockResource(h_loaded);
    DWORD dw_size = SizeofResource(NULL, hrsrc);

    std::string path("temp/");
    CreateDirectoryA(path.c_str(), NULL);

    resulting_filename_ref = path + std::to_string(resource_id) + "." + type_ref;
    HANDLE h_file = CreateFileA(resulting_filename_ref.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    DWORD dw_byte_written = 0;
    WriteFile(h_file, lp_lock, dw_size, &dw_byte_written, NULL);
    CloseHandle(h_file);
    FreeResource(h_loaded);
}

void sound::Create(std::string const& filename_ref)
{
    // catch endplay event
    m_voice_callback.SetVoice(this);

    HRESULT hr = S_FALSE;

    // from String to tstring
    std::string t_filename(filename_ref.c_str());

    // load mp3 using media foundation architecture: sourcereader
    std::wstring filename = std::wstring(t_filename.begin(), t_filename.end());
    AudioDecoder decoder = AudioDecoder(filename, m_buffer, &m_wfx);

    // 3. Create a source voice by calling the IXAudio2::CreateSourceVoice method on an instance of the XAudio2 engine.
    auto ge = GameEngine::instance();
    auto xaudio = ge->get_audio_system()->get_xaudio();
    if (FAILED(hr = xaudio->CreateSourceVoice(&m_p_source_voice, (WAVEFORMATEX*)&m_wfx, 0, XAUDIO2_DEFAULT_FREQ_RATIO, &m_voice_callback, NULL, NULL)))
    {
        MessageBoxA(NULL, "Error Creating the Sound", "GameEngine says NO", MB_OK);
        exit(-1);
    }
}

bool sound::play(play_mode mode)
{
    HRESULT hr = S_FALSE;
    if (mode == play_mode::Queued)
    {
        if (m_play_state != PlayState::Playing)
        {
            // if stopped, queue a buffer
            if (m_play_state == PlayState::Stopped)
            {
                // 4. Submit an XAUDIO2_BUFFER to the source voice using the function SubmitSourceBuffer.
                if (FAILED(hr = m_p_source_voice->SubmitSourceBuffer(&m_buffer)))
                {
                    MessageBoxA(NULL, "Error SubmitSourceBuffer", "GameEngine says NO", MB_OK);
                    exit(-1);
                }
            }
            // if paused, then just continue playing the buffer
            hr = m_p_source_voice->Start(0);
            if (SUCCEEDED(hr))
            {
                m_play_state = PlayState::Playing;
                return true;
            }
        }
    }
    else
    {
        hr = S_FALSE;
        IXAudio2SourceVoice* p_source_voice = nullptr;

        for (auto it = m_overlapping_voices.begin(); it != m_overlapping_voices.end(); ++it)
        {
            IXAudio2SourceVoice* p_existing_voice = *it;
            XAUDIO2_VOICE_STATE state;
            p_existing_voice->GetState(&state);

            if (state.BuffersQueued == 0)
            {
                p_source_voice = p_existing_voice;
            }
        }
        if (p_source_voice == nullptr)
        {
            auto ge = GameEngine::instance();
            auto xaudio = ge->get_audio_system()->get_xaudio();
            if (FAILED(hr = xaudio->CreateSourceVoice(&p_source_voice, (WAVEFORMATEX*)&m_wfx, 0, XAUDIO2_DEFAULT_FREQ_RATIO, &m_voice_callback, NULL, NULL)))
            {
                MessageBoxA(NULL, "Error Creating the Sound", "GameEngine says NO", MB_OK);
                exit(-1);
            }
            else
            {
                m_overlapping_voices.push_back(p_source_voice);
            }
        }

        // 4. Submit an XAUDIO2_BUFFER to the source voice using the function SubmitSourceBuffer.
        if (FAILED(hr = p_source_voice->SubmitSourceBuffer(&m_buffer)))
        {
            MessageBoxA(NULL, "Error SubmitSourceBuffer", "GameEngine says NO", MB_OK);
            exit(-1);
        }

        hr = p_source_voice->Start(0);

        return hr != S_FALSE;
    }
    return false;
}

bool sound::stop()
{
    m_play_state = PlayState::Stopped;
    HRESULT hr = m_p_source_voice->Stop(0);
    if (SUCCEEDED(hr))
    {
        hr = m_p_source_voice->FlushSourceBuffers();
        if (SUCCEEDED(hr))
            return true;
    }
    return false;
}

bool sound::pause()
{
    m_play_state = PlayState::Paused;
    HRESULT hr = m_p_source_voice->Stop(0);
    if (SUCCEEDED(hr))
        return true;
    return false;
}

bool sound::set_volume(double volume)
{
    HRESULT hr = m_p_source_voice->SetVolume((float)volume);
    if (SUCCEEDED(hr))
        return true;
    return false;
}

double sound::get_volume() const
{
    float volume = 0;
    m_p_source_voice->GetVolume(&volume);
    return volume;
}

void sound::SetPlayState(PlayState play_state)
{
    m_play_state = play_state;
}

sound::PlayState sound::GetPlayState() const
{
    return m_play_state;
}

void sound::set_repeat(bool repeat)
{
    if (repeat)
        m_buffer.LoopCount = XAUDIO2_LOOP_INFINITE;
    else
        m_buffer.LoopCount = 0;
}

bool sound::get_repeat() const
{
    if (m_buffer.LoopCount != 0)
        return true;
    return false;
}

void sound::set_pitch(double ratio)
{
    m_p_source_voice->SetFrequencyRatio((float)ratio);
}

double sound::get_pitch() const
{
    float ratio = 0;
    m_p_source_voice->GetFrequencyRatio(&ratio);
    return ratio;
}

double sound::get_duration() const
{
    double duration = (double)m_buffer.AudioBytes / (m_wfx.Format.nSamplesPerSec * m_wfx.Format.wBitsPerSample / 8 * m_wfx.Format.nChannels);
    return duration;
}
std::string const& sound::GetPath() const
{
    return m_file_path;
}

//-----------------------------------------------------------------
// VoiceCallback methods
//-----------------------------------------------------------------
void __stdcall VoiceCallback::OnStreamEnd()
{
    m_p_x_sound->SetPlayState(sound::PlayState::Stopped);
}

void VoiceCallback::SetVoice(sound* p_x_sound)
{
    m_p_x_sound = p_x_sound;
}

#endif