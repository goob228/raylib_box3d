#include "AudioHandler.h"

#include <malloc.h>

#include "raylib.h"
#include "SDL3/SDL.h"
#include "phonon.h"

#include "flecs.h"

#include "Camera.h"
#include "model_shared.h"
#include "Zone.h"

extern Object camera;

static SDL_AudioStream *stream = NULL;
static Uint8 *wav_data = NULL;
static Uint32 wav_data_len = 0;
static float* wav_f32 = NULL;
static int wav_f32_len = 0;
static float* outputaudio = NULL;
static float* inData[] = {NULL};

IPLSource source = NULL;
IPLContext context = NULL;
IPLHRTF hrtf = NULL;
IPLBinauralEffect effect = NULL;
IPLAudioBuffer inBuffer = {0};
IPLAudioBuffer outBuffer = {0};
IPLAudioSettings audioSettings = {0};



float* outputaudioframe;
int numframes;
static int play_cursor_samples = 0;


IPLSimulator simulator = NULL;
IPLSource audioSource = NULL;
IPLDirectEffect directEffect = NULL;

void init_phonon()
{
    IPLContextSettings contextSettings = {0};
    contextSettings.version = STEAMAUDIO_VERSION;

    iplContextCreate(&contextSettings, &context);

    IPLHRTFSettings hrtfSettings = {0};
    hrtfSettings.type = IPL_HRTFTYPE_DEFAULT;
    hrtfSettings.volume = 1.0f;
    
    audioSettings.samplingRate = 44100;
    audioSettings.frameSize = 1024;

    
    iplHRTFCreate(context, &audioSettings, &hrtfSettings, &hrtf);

    IPLBinauralEffectSettings effectSettings = {0};
    effectSettings.hrtf = hrtf;

    effect = NULL;
    iplBinauralEffectCreate(context, &audioSettings, &effectSettings, &effect);

    inBuffer.numChannels = 1;
    inBuffer.numSamples = audioSettings.frameSize;
    inBuffer.data = inData;

    
    iplAudioBufferAllocate(context, 2, audioSettings.frameSize, &outBuffer);

    outputaudioframe = (float*)malloc((2 * audioSettings.frameSize) * sizeof(float));

    numframes = wav_f32_len / audioSettings.frameSize;

    IPLSimulationSettings simulationSettings = { 0 };

    simulationSettings.flags =
        IPL_SIMULATIONFLAGS_DIRECT |
        IPL_SIMULATIONFLAGS_REFLECTIONS;

    simulationSettings.sceneType = IPL_SCENETYPE_DEFAULT;
    simulationSettings.reflectionType = IPL_REFLECTIONEFFECTTYPE_PARAMETRIC;

    simulationSettings.maxNumRays = 2048;
    simulationSettings.numDiffuseSamples = 512;
    simulationSettings.maxDuration = 1.5f;
    simulationSettings.maxOrder = 1;
    simulationSettings.maxNumSources = 1;
    simulationSettings.numThreads = 2;

    simulationSettings.samplingRate = audioSettings.samplingRate;
    simulationSettings.frameSize = audioSettings.frameSize;

    iplSimulatorCreate(context, &simulationSettings, &simulator);
    iplSimulatorCommit(simulator);


    IPLSourceSettings sourceSettings = { 0 };

    sourceSettings.flags =
        IPL_SIMULATIONFLAGS_DIRECT |
        IPL_SIMULATIONFLAGS_REFLECTIONS;

    iplSourceCreate(simulator, &sourceSettings, &source);
    iplSourceAdd(source, simulator);
    iplSimulatorCommit(simulator);

    

    IPLDirectEffectSettings dir_effect_settings = {0};
    dir_effect_settings.numChannels = 2; 
    iplDirectEffectCreate(context, &audioSettings, &dir_effect_settings, &directEffect);


}

void ah_init()
{
    SDL_AudioSpec spec;

    SDL_InitSubSystem(SDL_INIT_AUDIO);


    
    if (!SDL_LoadWAV("sounds/wind.wav", &spec, &wav_data, &wav_data_len)) {
        TraceLog(LOG_WARNING, "Couldn't load .wav file: %s", SDL_GetError());
        return;
    }

    wav_f32 = (float*)wav_data;

    wav_f32_len = wav_data_len / sizeof(float);

    inData[0] = wav_f32;

    if (spec.format == SDL_AUDIO_F32) {
        TraceLog(LOG_INFO, "f32 format");
    } else {
        TraceLog(LOG_INFO, "Not f32 format");
    }

    spec.format = SDL_AUDIO_F32;
    spec.channels = 2;
    spec.freq = 44100;  

    stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, NULL, NULL);

    if (!stream) {
        TraceLog(LOG_WARNING, "Couldn't create audio stream: %s", SDL_GetError());
        return;
    }

    SDL_ResumeAudioStreamDevice(stream);


    init_phonon();

}





void ah_update(void)
{
    if (!stream || !source || !simulator || !directEffect || !effect)
        return;

    CameraData* camdata = camera.data;
    Camera3D cam = camdata->cam;

    Vector3 ob_pos = { 0.0f, 0.0f, 0.0f };
    Matrix cam_mat = GetCameraMatrix(cam);
    Vector3 ob_dir = Vector3Transform(ob_pos, cam_mat);

    Vector3 forward = Vector3Normalize(
        Vector3Subtract(cam.target, cam.position)
    );

    Vector3 right = Vector3Normalize(
        Vector3CrossProduct(forward, (Vector3) { 0.0f, 1.0f, 0.0f })
    );

    Vector3 up = Vector3CrossProduct(right, forward);

    IPLCoordinateSpace3 listener_coords = { 0 };
    listener_coords.ahead = (IPLVector3){ forward.x, forward.y, forward.z };
    listener_coords.right = (IPLVector3){ right.x, right.y, right.z };
    listener_coords.up = (IPLVector3){ up.x, up.y, up.z };
    listener_coords.origin = (IPLVector3){
        cam.position.x, cam.position.y, cam.position.z
    };

    Vector3 sound_world_pos = { 0.0f, 0.0f, 0.0f };

    IPLCoordinateSpace3 source_coords = { 0 };
    source_coords.origin = (IPLVector3){
        sound_world_pos.x,
        sound_world_pos.y,
        sound_world_pos.z
    };

    // Direct simulation: сохраняем исходную рабочую окклюзию.
    IPLSimulationInputs inputs = { 0 };
    inputs.flags = IPL_SIMULATIONFLAGS_DIRECT;
    inputs.directFlags =
        IPL_DIRECTSIMULATIONFLAGS_TRANSMISSION |
        IPL_DIRECTSIMULATIONFLAGS_DISTANCEATTENUATION;

    inputs.distanceAttenuationModel.type =
        IPL_DISTANCEATTENUATIONTYPE_DEFAULT;
    inputs.source = source_coords;

    iplSourceSetInputs(source, IPL_SIMULATIONFLAGS_DIRECT, &inputs);

    IPLSimulationSharedInputs sharedInputs = { 0 };
    sharedInputs.listener = listener_coords;

    iplSimulatorSetSharedInputs(
        simulator,
        IPL_SIMULATIONFLAGS_DIRECT,
        &sharedInputs
    );

    iplSimulatorRunDirect(simulator);

    IPLSimulationOutputs outputs = { 0 };
    iplSourceGetOutputs(source, IPL_SIMULATIONFLAGS_DIRECT, &outputs);

    const int frameSize = audioSettings.frameSize;
    const int bytesPerFrame = frameSize * 2 * (int)sizeof(float);
    const int targetQueue = bytesPerFrame * 2;

    while (SDL_GetAudioStreamQueued(stream) < targetQueue) {
        if (play_cursor_samples + frameSize > wav_f32_len)
            play_cursor_samples = 0;

        inData[0] = &wav_f32[play_cursor_samples];
        inBuffer.data = inData;

        IPLBinauralEffectParams effectParams = { 0 };
        effectParams.direction = (IPLVector3){
            ob_dir.x, ob_dir.y, ob_dir.z
        };
        effectParams.interpolation = IPL_HRTFINTERPOLATION_NEAREST;
        effectParams.spatialBlend = 1.0f;
        effectParams.hrtf = hrtf;
        effectParams.peakDelays = NULL;

        iplBinauralEffectApply(
            effect, &effectParams, &inBuffer, &outBuffer
        );

        // Используем результаты симуляции, не заменяем коэффициенты.
        IPLDirectEffectParams directParams = outputs.direct;
        directParams.flags =
            IPL_DIRECTEFFECTFLAGS_APPLYDISTANCEATTENUATION;

        iplDirectEffectApply(
            directEffect,
            &directParams,
            &outBuffer,
            &outBuffer
        );

        iplAudioBufferInterleave(
            context, &outBuffer, outputaudioframe
        );

        if (!SDL_PutAudioStreamData(
            stream, outputaudioframe, bytesPerFrame)) {
            TraceLog(LOG_WARNING, "Audio stream error: %s",
                SDL_GetError());
            break;
        }

        play_cursor_samples += frameSize;
    }
}
