#pragma once

#if FEATURE_XAUDIO

#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <stdio.h>
#include <mferror.h>
#include <Xaudio2.h>
#include <string>

class AudioDecoder final
{
public:
    AudioDecoder(std::wstring const& filename_ref, XAUDIO2_BUFFER& buffer_ref, WAVEFORMATEXTENSIBLE* p_wfx);
    ~AudioDecoder();

    HRESULT Open(std::wstring const& w_filename_ref, XAUDIO2_BUFFER& buffer_ref, WAVEFORMATEXTENSIBLE* p_wfx);
    // Pointer to the source reader.
    // Receives the audio format

    HRESULT ConfigureAudioStream(IMFSourceReader* p_reader, IMFMediaType** pp_pcm_audio);

    HRESULT WriteWaveData(
        XAUDIO2_BUFFER& buffer_ref, // Output
        IMFSourceReader* p_reader, // Source reader.
        DWORD cb_max_audio_data, // Maximum amount of audio data (bytes).
        DWORD* pcb_data_written // Receives the amount of data written.
    );

    HRESULT GetDuration(IMFSourceReader* p_reader, LONGLONG* phns_duration) const;

private:
    AudioDecoder(AudioDecoder const& t);
    AudioDecoder& operator=(AudioDecoder const& t);
};

#endif