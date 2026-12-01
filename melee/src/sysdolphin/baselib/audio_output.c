#include "audio_output.h"
#include "audio_frame.h"
#include "audio_capture.h"
#include "synth.h"
#include "debug.h"

#include <SDL3/SDL.h>
#include <dolphin/ar.h>

static SDL_AudioStream* output_stream;
// Input frames kept queued ahead of the device. At least 4 (20 ms), and more
// when the device pulls bigger blocks (PipeWire often takes ~21 ms at once).
static int queue_frames = 4;
static bool polling;
static bool muted;
static float master_gain = 1.0f;

void HSD_AudioOutputSetMuted(bool value)
{
    muted = value;
    if (output_stream) {
        bool applied = SDL_SetAudioStreamGain(output_stream, muted ? 0.0f : master_gain);
        HSD_ASSERTREPORT(0, applied, "Audio gain failed: %s", SDL_GetError());
    }
}

void HSD_AudioOutputSetMasterVolume(unsigned percent)
{
    master_gain = (percent > 100 ? 100 : percent) * .01f;
    HSD_AudioOutputSetMuted(muted);
}

bool HSD_AudioOutputInit(void)
{
    if (output_stream) {
        return true;
    }
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        OSReport("Audio initialization failed: %s\n", SDL_GetError());
        return false;
    }
    const SDL_AudioSpec spec = { SDL_AUDIO_S16, 2, 32000 };
    output_stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,
                                               &spec, NULL, NULL);
    if (!output_stream) {
        OSReport("Audio device open failed: %s\n", SDL_GetError());
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        return false;
    }
    SDL_AudioSpec device;
    int device_frames = 0;
    queue_frames = 4;
    if (SDL_GetAudioDeviceFormat(SDL_GetAudioStreamDevice(output_stream),
                                 &device, &device_frames) &&
        device.freq > 0 && device_frames > 0)
    {
        // One device pull, in 32 kHz input samples, plus two frames of margin
        // so a pull never finds the queue short between polls.
        int pull = (int) (((long long) device_frames * spec.freq + device.freq - 1) /
                          device.freq);
        int needed = (pull + HSD_AUDIO_FRAME_SAMPLES - 1) / HSD_AUDIO_FRAME_SAMPLES + 2;
        if (needed > queue_frames) {
            queue_frames = needed;
        }
        OSReport("Audio device: %d Hz, %d-sample pulls; keeping %d ms queued\n",
                 device.freq, device_frames,
                 queue_frames * HSD_AUDIO_FRAME_SAMPLES * 1000 / spec.freq);
    }
    HSD_AudioFrameReset();
    HSD_AudioOutputSetMuted(muted);
    if (!SDL_ResumeAudioStreamDevice(output_stream)) {
        OSReport("Audio device resume failed: %s\n", SDL_GetError());
        HSD_AudioOutputShutdown();
        return false;
    }
    return true;
}

void HSD_AudioOutputPoll(void)
{
    if (!output_stream || polling) {
        return;
    }
    polling = true;
    // Keep queue_frames of input PCM ahead (20 ms unless the device pulls
    // larger blocks). Limit work per poll even if the device drains
    // concurrently or the host has just resumed.
    enum { FRAME_BYTES = HSD_AUDIO_FRAME_SAMPLES * 2 * sizeof(s16) };
    for (int frame = 0; frame < queue_frames; ++frame) {
        int queued = SDL_GetAudioStreamQueued(output_stream);
        HSD_ASSERTREPORT(0, queued >= 0, "Audio queue error: %s", SDL_GetError());
        if (queued >= queue_frames * FRAME_BYTES) {
            break;
        }
        s16 samples[HSD_AUDIO_FRAME_SAMPLES * 2];
        HSD_AudioRenderFrame(ARGetStorageAddress(), ARGetSize(), samples);
        HSD_AudioCaptureWrite(samples,HSD_AUDIO_FRAME_SAMPLES);
        HSD_SynthCallback();
        bool submitted = SDL_PutAudioStreamData(output_stream, samples, sizeof(samples));
        HSD_ASSERTREPORT(0, submitted, "Audio submission failed: %s", SDL_GetError());
    }
    polling = false;
}

void HSD_AudioOutputShutdown(void)
{
    HSD_AudioCaptureSetFile(NULL);
    if (output_stream) {
        SDL_DestroyAudioStream(output_stream);
        output_stream = NULL;
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
    }
    polling = false;
}
