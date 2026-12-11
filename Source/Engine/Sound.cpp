#include "engine.pch.h" // for compiler

#include "GameEngine.h"

#include "Sound.h"
#include "AudioDecoder.h"
#include "AudioSystem.h"

// not for Win7
#if FEATURE_XAUDIO

// Both Sound::create and Sound::play need the IXAudio2 engine to create source voices,
// but GameEngine only exposes the audio system through the IAudioSystem interface.
static IXAudio2* get_xaudio_engine()
{
    auto ge = GameEngine::instance();
    if (!ge)
    {
        return nullptr;
    }

    auto const& audio_system = ge->get_audio_system();
    if (!audio_system)
    {
        return nullptr;
    }

    // Under FEATURE_XAUDIO, GameEngine only ever creates an XAudioSystem (see GameEngine.cpp).
    return static_cast<XAudioSystem*>(audio_system.get())->get_xaudio();
}

//-----------------------------------------------------------------
// Sound methods
//-----------------------------------------------------------------
Sound::Sound(std::string const& filename)
{
    create(filename);
    m_file_path = filename;
}

Sound::Sound(int resource_id)
{
    std::string s_type("MP3");
    std::string file_name = std::to_string(resource_id) + "." + s_type;
    std::string resulting_filename;
    extract(resource_id, s_type, resulting_filename);
    create(resulting_filename);
}

Sound::~Sound()
{
    m_source_voice->Stop(0);
    m_source_voice->DestroyVoice();
    delete m_buffer.pAudioData;

    for (auto it = m_overlapping_voices.begin(); it != m_overlapping_voices.end(); ++it)
    {
        (*it)->Stop(0);
        (*it)->DestroyVoice();
    }
}

void Sound::extract(int resource_id, std::string const& type, std::string& resulting_filename)
{
    HRSRC hrsrc = FindResourceA(NULL, MAKEINTRESOURCEA(resource_id), type.c_str());
    HGLOBAL h_loaded = LoadResource(NULL, hrsrc);
    LPVOID lp_lock = LockResource(h_loaded);
    DWORD dw_size = SizeofResource(NULL, hrsrc);

    std::string path("temp/");
    CreateDirectoryA(path.c_str(), NULL);

    resulting_filename = path + std::to_string(resource_id) + "." + type;
    HANDLE h_file = CreateFileA(resulting_filename.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    DWORD dw_byte_written = 0;
    WriteFile(h_file, lp_lock, dw_size, &dw_byte_written, NULL);
    CloseHandle(h_file);
    FreeResource(h_loaded);
}

void Sound::create(std::string const& filename)
{
    // catch endplay event
    m_voice_callback.set_voice(this);

    HRESULT hr = S_FALSE;

    // from String to tstring
    std::string t_filename(filename.c_str());

    // load mp3 using media foundation architecture: sourcereader
    std::wstring wide_filename = std::wstring(t_filename.begin(), t_filename.end());
    AudioDecoder decoder = AudioDecoder(wide_filename, m_buffer, &m_wfx);

    // 3. Create a source voice by calling the IXAudio2::CreateSourceVoice method on an instance of the XAudio2 engine.
    auto xaudio = get_xaudio_engine();
    if (!xaudio || FAILED(hr = xaudio->CreateSourceVoice(&m_source_voice, (WAVEFORMATEX*)&m_wfx, 0, XAUDIO2_DEFAULT_FREQ_RATIO, &m_voice_callback, NULL, NULL)))
    {
        MessageBoxA(NULL, "Error Creating the Sound", "GameEngine says NO", MB_OK);
        exit(-1);
    }
}

bool Sound::play(PlayMode mode)
{
    HRESULT hr = S_FALSE;
    if (mode == PlayMode::Queued)
    {
        if (m_play_state != PlayState::Playing)
        {
            // if stopped, queue a buffer
            if (m_play_state == PlayState::Stopped)
            {
                // 4. Submit an XAUDIO2_BUFFER to the source voice using the function SubmitSourceBuffer.
                if (FAILED(hr = m_source_voice->SubmitSourceBuffer(&m_buffer)))
                {
                    MessageBoxA(NULL, "Error SubmitSourceBuffer", "GameEngine says NO", MB_OK);
                    exit(-1);
                }
            }
            // if paused, then just continue playing the buffer
            hr = m_source_voice->Start(0);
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
            auto xaudio = get_xaudio_engine();
            if (!xaudio || FAILED(hr = xaudio->CreateSourceVoice(&p_source_voice, (WAVEFORMATEX*)&m_wfx, 0, XAUDIO2_DEFAULT_FREQ_RATIO, &m_voice_callback, NULL, NULL)))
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

bool Sound::stop()
{
    m_play_state = PlayState::Stopped;
    HRESULT hr = m_source_voice->Stop(0);
    if (SUCCEEDED(hr))
    {
        hr = m_source_voice->FlushSourceBuffers();
        if (SUCCEEDED(hr))
            return true;
    }
    return false;
}

bool Sound::pause()
{
    m_play_state = PlayState::Paused;
    HRESULT hr = m_source_voice->Stop(0);
    if (SUCCEEDED(hr))
        return true;
    return false;
}

bool Sound::set_volume(double volume)
{
    HRESULT hr = m_source_voice->SetVolume((float)volume);
    if (SUCCEEDED(hr))
        return true;
    return false;
}

double Sound::get_volume() const
{
    float volume = 0;
    m_source_voice->GetVolume(&volume);
    return volume;
}

void Sound::set_play_state(PlayState play_state)
{
    m_play_state = play_state;
}

Sound::PlayState Sound::get_play_state() const
{
    return m_play_state;
}

void Sound::set_repeat(bool repeat)
{
    if (repeat)
        m_buffer.LoopCount = XAUDIO2_LOOP_INFINITE;
    else
        m_buffer.LoopCount = 0;
}

bool Sound::get_repeat() const
{
    if (m_buffer.LoopCount != 0)
        return true;
    return false;
}

void Sound::set_pitch(double ratio)
{
    m_source_voice->SetFrequencyRatio((float)ratio);
}

double Sound::get_pitch() const
{
    float ratio = 0;
    m_source_voice->GetFrequencyRatio(&ratio);
    return ratio;
}

double Sound::get_duration() const
{
    double duration = (double)m_buffer.AudioBytes / (m_wfx.Format.nSamplesPerSec * m_wfx.Format.wBitsPerSample / 8 * m_wfx.Format.nChannels);
    return duration;
}
std::string const& Sound::get_path() const
{
    return m_file_path;
}

//-----------------------------------------------------------------
// VoiceCallback methods
//-----------------------------------------------------------------
void __stdcall VoiceCallback::OnStreamEnd()
{
    m_sound->set_play_state(Sound::PlayState::Stopped);
}

void VoiceCallback::set_voice(Sound* sound)
{
    m_sound = sound;
}

#endif