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
    AudioDecoder(std::wstring const& filename, XAUDIO2_BUFFER& buffer, WAVEFORMATEXTENSIBLE* wfx);
    ~AudioDecoder();

    HRESULT open(std::wstring const& filename, XAUDIO2_BUFFER& buffer, WAVEFORMATEXTENSIBLE* wfx);
    // Pointer to the source reader.
    // Receives the audio format

    HRESULT configure_audio_stream(IMFSourceReader* reader, IMFMediaType** pcm_audio_out);

    HRESULT write_wave_data(
        XAUDIO2_BUFFER& buffer, // Output
        IMFSourceReader* reader, // Source reader.
        DWORD max_audio_bytes, // Maximum amount of audio data (bytes).
        DWORD* bytes_written_out // Receives the amount of data written.
    );

    HRESULT get_duration(IMFSourceReader* reader, LONGLONG* duration_hns_out) const;

private:
    AudioDecoder(AudioDecoder const& t);
    AudioDecoder& operator=(AudioDecoder const& t);
};

#endif