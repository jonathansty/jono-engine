#include "engine.pch.h"

#include "AudioDecoder.h"

#if FEATURE_XAUDIO

#include "Propvarutil.h"
template <class T>
void safe_release(T** object)
{
    if (*object)
    {
        (*object)->Release();
        *object = NULL;
    }
}

//-----------------------------------------------------------------
// AudioDecoder methods
//-----------------------------------------------------------------
AudioDecoder::AudioDecoder(std::wstring const& filename, XAUDIO2_BUFFER& buffer, WAVEFORMATEXTENSIBLE* wfx)
{
    HRESULT hr = open(filename, buffer, wfx);
    if (FAILED(hr))
    {
        assert("Error Loading sound.GameEngine says NO");
        exit(-1);
    }
}

AudioDecoder::~AudioDecoder()
{
}

HRESULT AudioDecoder::open(std::wstring const& filename, XAUDIO2_BUFFER& buffer, WAVEFORMATEXTENSIBLE* wfx)
{
    HRESULT hr = S_OK;

    IMFSourceReader* reader = NULL;
    HANDLE h_file = INVALID_HANDLE_VALUE;

    // Initialize the COM library.
    hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);

    // Initialize the Media Foundation platform.
    if (SUCCEEDED(hr))
    {
        hr = MFStartup(MF_VERSION);
    }

    // Create the source reader to read the input file.
    if (SUCCEEDED(hr))
    {
        hr = MFCreateSourceReaderFromURL(filename.c_str(), NULL, &reader);
        if (FAILED(hr))
        {
            printf("Error opening input file: %S (%d)\n", filename.c_str(), (int)hr);
            return hr;
        }
    }

    DWORD max_audio_bytes = 0;

    IMFMediaType* p_audio_type = nullptr; // Represents the PCM audio format.

    // Configure the source reader to get uncompressed PCM audio from the source file.
    hr = configure_audio_stream(reader, &p_audio_type);
    if (SUCCEEDED(hr))
    {
        // Get wave header WAVEFORMATEX
        hr = S_OK;
        UINT32 cb_format = 0;

        WAVEFORMATEX* p_wav = NULL;

        // Convert the PCM audio format into a WAVEFORMATEX structure.
        hr = MFCreateWaveFormatExFromMFMediaType(p_audio_type, &p_wav, &cb_format);
        if (FAILED(hr))
        {
            printf("Error converting the PCM audio format into a WAVEFORMATEX structure: %S\n", filename.c_str());
            return hr;
        }
        wfx->Format = *p_wav;

        // Get the length of the source in nanoseconds
        LONGLONG duration_in_nano_secs = 0;
        hr = get_duration(reader, &duration_in_nano_secs);
        if (FAILED(hr))
        {
            printf("Error Getting the duration of : %S\n", filename.c_str());
            return hr;
        }
        // The number of samples does not match the duration: can be a little larger
        // Workaround: round time to greater round number
        max_audio_bytes = (DWORD)((duration_in_nano_secs / 10000000 + 1) * p_wav->nSamplesPerSec * p_wav->wBitsPerSample / 8 * p_wav->nChannels);

        // Size of the audio data, in bytes. Must be no larger than XAUDIO2_MAX_BUFFER_BYTES
        // Corresponds with 4 hours
        if (max_audio_bytes > XAUDIO2_MAX_BUFFER_BYTES)
        {
            max_audio_bytes = XAUDIO2_MAX_BUFFER_BYTES;
            OutputDebugStringA("\nWARNING: Audio data exceeds maximum. Audio will be cropped.\n\n");
        }

        // Get wave data
        DWORD cb_data_written = 0;
        hr = write_wave_data(buffer, reader, max_audio_bytes, &cb_data_written);
        if (FAILED(hr))
        {
            printf("Error Converting to PCM of: %S\n", filename.c_str());
            return hr;
        }
    }
    return S_OK;
}

//-------------------------------------------------------------------
// configure_audio_stream
//
// Selects an audio stream from the source file, and configures the
// stream to deliver decoded PCM audio.
//-------------------------------------------------------------------

HRESULT AudioDecoder::configure_audio_stream(
    IMFSourceReader* reader, // Pointer to the source reader.
    IMFMediaType** pcm_audio_out // Receives the audio format.
)
{
    HRESULT hr = S_OK;

    IMFMediaType* p_uncompressed_audio_type = NULL;
    IMFMediaType* p_partial_type = NULL;

    // Create a partial media type that specifies uncompressed PCM audio.

    hr = MFCreateMediaType(&p_partial_type);

    if (SUCCEEDED(hr))
    {
        hr = p_partial_type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
    }

    if (SUCCEEDED(hr))
    {
        hr = p_partial_type->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
    }

    // Set this type on the source reader. The source reader will
    // load the necessary decoder.
    if (SUCCEEDED(hr))
    {
        hr = reader->SetCurrentMediaType(
            (DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM,
            NULL,
            p_partial_type);
    }

    // Get the complete uncompressed format.
    if (SUCCEEDED(hr))
    {
        hr = reader->GetCurrentMediaType(
            (DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM,
            &p_uncompressed_audio_type);
    }

    // Ensure the stream is selected.
    if (SUCCEEDED(hr))
    {
        hr = reader->SetStreamSelection(
            (DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM,
            TRUE);
    }

    // Return the PCM format to the caller.
    if (SUCCEEDED(hr))
    {
        *pcm_audio_out = p_uncompressed_audio_type;
        (*pcm_audio_out)->AddRef();
    }

    safe_release(&p_uncompressed_audio_type);
    safe_release(&p_partial_type);
    return hr;
}

//-------------------------------------------------------------------
// write_wave_data
//
// Decodes PCM audio data from the source file and writes it to
// the WAVE file.
//-------------------------------------------------------------------

HRESULT AudioDecoder::write_wave_data(
    XAUDIO2_BUFFER& buffer, // Output
    IMFSourceReader* reader, // Source reader.
    DWORD max_audio_bytes, // Maximum amount of audio data (bytes).
    DWORD* bytes_written_out // Receives the amount of data written.
)
{
    HRESULT hr = S_OK;
    DWORD cb_audio_data = 0;
    DWORD cb_buffer = 0;
    BYTE* p_audio_data = NULL;

    IMFSample* p_sample = NULL;
    IMFMediaBuffer* p_buffer = NULL;

    // Bart: store samples
    BYTE* p_x_audio_data = new BYTE[max_audio_bytes];

    // Get audio samples from the source reader.
    while (true)
    {
        DWORD dw_flags = 0;

        // Read the next sample.
        hr = reader->ReadSample(
            (DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM,
            0,
            NULL,
            &dw_flags,
            NULL,
            &p_sample);

        if (FAILED(hr))
        {
            break;
        }

        if (dw_flags & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED)
        {
            printf("Type change - not supported by WAVE file format.\n");
            break;
        }
        if (dw_flags & MF_SOURCE_READERF_ENDOFSTREAM)
        {
            // printf("End of input file.\n");
            break;
        }

        if (p_sample == NULL)
        {
            printf("No sample\n");
            continue;
        }

        // Get a pointer to the audio data in the sample.

        hr = p_sample->ConvertToContiguousBuffer(&p_buffer);

        if (FAILED(hr))
        {
            break;
        }

        hr = p_buffer->Lock(&p_audio_data, NULL, &cb_buffer);

        if (FAILED(hr))
        {
            break;
        }

        // Make sure not to exceed the specified maximum size.
        if (max_audio_bytes - cb_audio_data < cb_buffer)
        {
            cb_buffer = max_audio_bytes - cb_audio_data;
        }

        // Append the data to the sample buffer
        for (size_t i = 0; i < cb_buffer; i++)
        {
            p_x_audio_data[i + cb_audio_data] = p_audio_data[i];
        }

        // Unlock the buffer.
        hr = p_buffer->Unlock();
        p_audio_data = NULL;

        if (FAILED(hr))
        {
            break;
        }

        // Update running total of audio data.
        cb_audio_data += cb_buffer;

        if (cb_audio_data >= max_audio_bytes)
        {
            break;
        }

        safe_release(&p_sample);
        safe_release(&p_buffer);
    }

    if (SUCCEEDED(hr))
    {
        // printf("Wrote %d bytes of audio data.\n", cbAudioData);

        *bytes_written_out = cb_audio_data;
    }

    if (p_audio_data)
    {
        p_buffer->Unlock();
    }

    safe_release(&p_buffer);
    safe_release(&p_sample);

    // Populate an XAUDIO2_BUFFER structure.
    buffer.AudioBytes = cb_audio_data; // buffer containing audio data
    buffer.pAudioData = p_x_audio_data; // size of the audio buffer in bytes
    buffer.Flags = XAUDIO2_END_OF_STREAM; // tell the source voice not to expect any data after this buffer

    return hr;
}

HRESULT AudioDecoder::get_duration(IMFSourceReader* reader, LONGLONG* duration_hns_out) const
{
    PROPVARIANT var;
    HRESULT hr = reader->GetPresentationAttribute((DWORD)MF_SOURCE_READER_MEDIASOURCE,
        MF_PD_DURATION, &var);
    if (SUCCEEDED(hr))
    {
        hr = PropVariantToInt64(var, duration_hns_out);
        PropVariantClear(&var);
    }
    return hr;
}

#endif