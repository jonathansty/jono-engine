#pragma once

#if FEATURE_XAUDIO

#include <Xaudio2.h>

//-----------------------------------------------------------------
// VoiceCallback Class: used by XSound to receive notifications from playing sounds
//-----------------------------------------------------------------
class Sound;
class VoiceCallback final : public IXAudio2VoiceCallback
{
public:
    HANDLE m_buffer_end_event;
    VoiceCallback()
      : m_buffer_end_event(CreateEvent(NULL, FALSE, FALSE, NULL)) {}
    ~VoiceCallback() override { CloseHandle(m_buffer_end_event); }

    // Called when the voice has just finished playing a contiguous audio stream.
    void __stdcall OnStreamEnd() override;

    // Unused methods are stubs
    void __stdcall OnVoiceProcessingPassEnd() override {}
    void __stdcall OnVoiceProcessingPassStart(UINT32 samples_required) override { UNREFERENCED_PARAMETER(samples_required); }
    void __stdcall OnBufferEnd(void* buffer_context) override { UNREFERENCED_PARAMETER(buffer_context); }
    void __stdcall OnBufferStart(void* buffer_context) override { UNREFERENCED_PARAMETER(buffer_context); }
    void __stdcall OnLoopEnd(void* buffer_context) override { UNREFERENCED_PARAMETER(buffer_context); }
    void __stdcall OnVoiceError(void* buffer_context, HRESULT error) override
    {
        UNREFERENCED_PARAMETER(buffer_context);
        UNREFERENCED_PARAMETER(error);
    }

    void set_voice(Sound* sound);

private:
    Sound* m_sound = nullptr;
};

//-----------------------------------------------------------------
// XSound Class: represents a playable sound (including mp3, no mid)
//-----------------------------------------------------------------
class Sound final
{
public:
    //! creates a playable sound.
    //! @param filenameRef is the file to be loaded
    Sound(std::string const& filename);
    //! creates a playable sound.
    //! @param resourceID is the resource to be loaded
    Sound(int resource_id);

    ~Sound();

    // C++11 make the class non-copyable
    Sound(Sound const&) = delete;
    Sound& operator=(Sound const&) = delete;

    //! Playstate enumeration
    enum class PlayState
    {
        Playing,
        Paused,
        Stopped
    };

    enum class PlayMode
    {
        Immediate,
        Queued,
    };

    //! Playback control. Returns false if the Sound could not be played
    bool play(PlayMode mode = PlayMode::Queued);

    //! Playback control. Returns false if the Sound could not be Stopped
    bool stop();
    //! Playback control. Returns false if the Sound could not be Paused
    bool pause();

    // Sound Settings
    //! A volume level of 1.0 means there is no attenuation or gain and 0 means silence.
    bool set_volume(double volume);

    //! Returns the volume, value is between 0 and 1 or more if gain is enabled
    double get_volume() const;

    //! Set the repeat flag
    void set_repeat(bool repeat);

    //! Is the repeat flag set?
    bool get_repeat() const;

    //! Pitches are expressed as input rate / output rate ratios between 1 / 1, 024 and 1, 024 / 1,
    //! inclusive.A ratio of 1 / 1, 024 lowers pitch by 10 octaves, while a ratio of 1, 024 / 1 raises it by 10 octaves.
    //! You can only use the IXAudio2SourceVoice::SetFrequencyRatio method to apply pitch adjustments to source voices,
    //! and only if they were not created with the XAUDIO2_VOICE_NOPITCH flag.
    //! The default frequency ratio is 1 / 1: that is, no pitch change.
    void set_pitch(double ratio);
    //! returns the pitch
    double get_pitch() const;

    //! returns the total duration of the sound in seconds
    double get_duration() const;

    //! returns the filePath
    std::string const& get_path() const;

    // Internal use only
    friend void __stdcall VoiceCallback::OnStreamEnd();

    PlayState get_play_state() const;

private:
    std::string m_file_path;
    void set_play_state(PlayState play_state);
    void create(std::string const& filename);
    void extract(int resource_id, std::string const& type, std::string& resulting_filename);
    VoiceCallback m_voice_callback;
    XAUDIO2_BUFFER m_buffer{};
    WAVEFORMATEXTENSIBLE m_wfx{};
    IXAudio2SourceVoice* m_source_voice = nullptr;
    PlayState m_play_state = PlayState::Stopped;

    std::vector<IXAudio2SourceVoice*> m_overlapping_voices;
};

#else
class Sound final
{
public:
    Sound(const string&) {};
    Sound(int) {};

    virtual ~Sound() {};

    // C++11 make the class non-copyable
    Sound(const Sound&) = delete;
    Sound& operator=(const Sound&) = delete;

    //! Playstate enumeration
    enum class PlayState
    {
        Playing,
        Paused,
        Stopped
    };

    enum class PlayMode
    {
        Immediate,
        Queued,
    };

    bool play(PlayMode mode = PlayMode::Queued)
    {
        UNREFERENCED_PARAMETER(mode);
        return false;
    };
    bool stop()
    {
        return false;
    };
    bool pause()
    {
        return false;
    };
    bool set_volume(double)
    {
        return false;
    };
    double get_volume() const { return 0.0; };
    void set_repeat(bool) {};
    bool get_repeat() const
    {
        return false;
    };
    void set_pitch(double) {};
    double get_pitch() const { return 0.0; };
    double get_duration() const { return 0.0; };

    //! returns the filePath
    string get_path() { return string(""); };
    PlayState get_play_state() { return PlayState::Stopped; };
};
#endif
