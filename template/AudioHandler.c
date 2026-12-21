#include "AudioHandler.h"

#include <malloc.h>

#include "raylib.h"
#include "SDL3/SDL.h"
#include "phonon.h"


#include "Camera.h"
#include "model_shared.h"
#include "Zone.h"
#include "MainModule.h"
#include "G_local.h"

ECS_COMPONENT_DECLARE(Audible);

extern Object camera;

static SDL_AudioStream *stream = NULL;
static float* outputaudio = NULL;
static float* inData[] = {NULL};


IPLContext context = NULL;
IPLHRTF hrtf = NULL;

IPLAudioBuffer inBuffer = {0};
IPLAudioBuffer outBuffer = {0};
IPLAudioSettings audioSettings = {0};



float* outputaudioframe;
static int play_cursor_samples = 0; // TODO HACK


IPLSimulator simulator = NULL;

#define MAX_SOURCES 64 //TODO HACK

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

    

    inBuffer.numChannels = 1;
    inBuffer.numSamples = audioSettings.frameSize;
    inBuffer.data = inData;

    
    iplAudioBufferAllocate(context, 2, audioSettings.frameSize, &outBuffer);

    outputaudioframe = (float*)malloc((2 * audioSettings.frameSize) * sizeof(float));


    IPLSimulationSettings simulationSettings = { 0 };

    simulationSettings.flags = IPL_SIMULATIONFLAGS_DIRECT;

    simulationSettings.sceneType = IPL_SCENETYPE_DEFAULT;
    simulationSettings.reflectionType = IPL_REFLECTIONEFFECTTYPE_PARAMETRIC;

    simulationSettings.maxNumRays = 2048;
    simulationSettings.numDiffuseSamples = 512;
    simulationSettings.maxDuration = 1.5f;
    simulationSettings.maxOrder = 1;
    simulationSettings.maxNumSources = MAX_SOURCES;
    simulationSettings.numThreads = 2;

    simulationSettings.samplingRate = audioSettings.samplingRate;
    simulationSettings.frameSize = audioSettings.frameSize;

    iplSimulatorCreate(context, &simulationSettings, &simulator);
    iplSimulatorCommit(simulator);
}

void ah_init()
{
    ECS_COMPONENT_DEFINE(g_world, Audible);

    SDL_InitSubSystem(SDL_INIT_AUDIO);

    init_phonon();

    
    SpawnAudio("sounds/wind.wav"); // TODO FIXME


    SDL_AudioSpec out_spec = {
        .format = SDL_AUDIO_F32,
        .channels = 2,
        .freq = 44100
    };

    stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &out_spec, NULL, NULL);

    if (!stream) {
        TraceLog(LOG_WARNING, "Couldn't create audio stream: %s", SDL_GetError());
        return;
    }

    SDL_ResumeAudioStreamDevice(stream);


    

}

void SpawnAudio(const char* name)
{
    Resource_key key = loadSoundResource(name);

    IPLSourceSettings sourceSettings = { 0 };

    sourceSettings.flags = IPL_SIMULATIONFLAGS_DIRECT;

    IPLBinauralEffect effect = NULL;
    IPLDirectEffect directEffect = NULL;
    IPLSource source = NULL;
    iplSourceCreate(simulator, &sourceSettings, &source);
    iplSourceAdd(source, simulator);
    iplSimulatorCommit(simulator);
    

    IPLDirectEffectSettings dir_effect_settings = {0};
    dir_effect_settings.numChannels = 2; 
    iplDirectEffectCreate(context, &audioSettings, &dir_effect_settings, &directEffect);

    IPLBinauralEffectSettings effectSettings = {0};
    effectSettings.hrtf = hrtf;

    iplBinauralEffectCreate(context, &audioSettings, &effectSettings, &effect);

    ecs_entity_t e =  ecs_new(g_world);

    ecs_set(g_world, e, Audible, {
        .soundres = key,
        .cursor = 0,
        .volume = 1.0f,
        .loop = true,
        .playing = true,
        .iplSource = source,
        .direct = directEffect,
        .binaural = effect,
		
	});

    ecs_set(g_world, e, Position, {
		.prev = (b3Pos){0.0, 0.0, 0.0},
		.curr = (b3Pos){0.0, 0.0, 0.0}
	});
}


/*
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

    Vector3 sound_world_pos = { 0.0f, 0.0f, 0.0f }; // TODO HACK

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
*/

SoundData ah_loadWavFile(const char* name)
{
    SDL_AudioSpec spec;
    Uint32 wav_data_len = 0;

        
    Uint8 *wav_data = NULL;
    float* wav_f32 = NULL;
    int wav_f32_len = 0;
    
    if (!SDL_LoadWAV(name, &spec, &wav_data, &wav_data_len)) {
        TraceLog(LOG_WARNING, "Couldn't load .wav file: %s", SDL_GetError());
        return;
    }

    wav_f32 = (float*)wav_data;

    wav_f32_len = wav_data_len / sizeof(float);

    

    if (spec.format != SDL_AUDIO_F32 || spec.channels != 1 || spec.freq != 44100) {
        TraceLog(LOG_INFO, "Not f32 format or wrong format");
        exit(1); //TODO FIXME
    }

    return (SoundData){wav_f32, wav_f32_len};
}

void StreamAudio(ecs_iter_t *it)
{
    if (!stream || !simulator || !hrtf || !context)
        return;


    if (it->count == 0)
        return;

    if (it->count >= MAX_SOURCES) {
        TraceLog(LOG_ERROR, "AudioHandler.c: max audio sources reached out %d", MAX_SOURCES);
    }

    Audible *audible = ecs_field(it, Audible, 0);
    Position *poses = ecs_field(it, Position, 1);

    if (!audible || !poses || !camera.data)
        return;

    CameraData* camdata = (CameraData*)camera.data;
    Camera3D cam = camdata->cam;
    Matrix cam_mat = GetCameraMatrix(cam);

    Vector3 forward = Vector3Normalize(Vector3Subtract(cam.target, cam.position));
    Vector3 right = Vector3Normalize(Vector3CrossProduct(forward, (Vector3){ 0.0f, 1.0f, 0.0f }));
    Vector3 up = Vector3CrossProduct(right, forward);

    IPLCoordinateSpace3 listener_coords = { 0 };
    listener_coords.ahead  = (IPLVector3){ forward.x, forward.y, forward.z };
    listener_coords.right  = (IPLVector3){ right.x, right.y, right.z };
    listener_coords.up     = (IPLVector3){ up.x, up.y, up.z };
    listener_coords.origin = (IPLVector3){ cam.position.x, cam.position.y, cam.position.z };

    IPLSimulationSharedInputs sharedInputs = { 0 };
    sharedInputs.listener = listener_coords;
    iplSimulatorSetSharedInputs(simulator, IPL_SIMULATIONFLAGS_DIRECT, &sharedInputs);

    for (int i = 0; i < it->count; i++) {
        if (!audible[i].iplSource) continue;

        b3Pos lerped = b3LerpPosition(poses[i].prev, poses[i].curr, (float)alphaBlend);
        Vector3 sound_world_pos = (Vector3){ lerped.x, lerped.y, lerped.z};

        IPLCoordinateSpace3 source_coords = { 0 };
        source_coords.origin = (IPLVector3){
            sound_world_pos.x,
            sound_world_pos.y,
            sound_world_pos.z
        };

        IPLSimulationInputs inputs = { 0 };
        inputs.flags = IPL_SIMULATIONFLAGS_DIRECT;
        inputs.directFlags =
            IPL_DIRECTSIMULATIONFLAGS_TRANSMISSION |
            IPL_DIRECTSIMULATIONFLAGS_DISTANCEATTENUATION;
        inputs.distanceAttenuationModel.type = IPL_DISTANCEATTENUATIONTYPE_DEFAULT;
        inputs.source = source_coords;

        iplSourceSetInputs(audible[i].iplSource, IPL_SIMULATIONFLAGS_DIRECT, &inputs);
    }

    // 2. Запускаем симуляцию один раз на все источники
    iplSimulatorRunDirect(simulator);

    const int frameSize = audioSettings.frameSize;
    const int bytesPerFrame = frameSize * 2 * (int)sizeof(float);
    const int targetQueue = bytesPerFrame * 2;

    // 3. Заполняем очередь SDL, микшируя все активные источники в outputaudioframe
    while (SDL_GetAudioStreamQueued(stream) < targetQueue) {
        memset(outputaudioframe, 0, bytesPerFrame);

        for (int i = 0; i < it->count; i++) {
            if (!audible[i].iplSource || !audible[i].binaural || !audible[i].direct)
                continue;

            SoundData sound = getSoundResource(&audible[i].soundres);
            if (!sound.samples || sound.sampleCount < frameSize)
                continue;

            if (audible[i].cursor + frameSize > sound.sampleCount)
                audible[i].cursor = 0;

            inData[0] = &(sound.samples[audible[i].cursor]);
            inBuffer.data = inData;

            b3Pos lerped = b3LerpPosition(poses[i].prev, poses[i].curr, (float)alphaBlend);
            Vector3 sound_world_pos = (Vector3){ lerped.x, lerped.y, lerped.z};
            Vector3 ob_dir = Vector3Transform(sound_world_pos, cam_mat);

            IPLSimulationOutputs outputs = { 0 };
            iplSourceGetOutputs(audible[i].iplSource, IPL_SIMULATIONFLAGS_DIRECT, &outputs);

            IPLBinauralEffectParams effectParams = { 0 };
            effectParams.direction = (IPLVector3){ ob_dir.x, ob_dir.y, ob_dir.z };
            effectParams.interpolation = IPL_HRTFINTERPOLATION_NEAREST;
            effectParams.spatialBlend = 1.0f;
            effectParams.hrtf = hrtf;
            effectParams.peakDelays = NULL;

            iplBinauralEffectApply(audible[i].binaural, &effectParams, &inBuffer, &outBuffer);

            IPLDirectEffectParams directParams = outputs.direct;
            directParams.flags = IPL_DIRECTEFFECTFLAGS_APPLYDISTANCEATTENUATION;

            iplDirectEffectApply(audible[i].direct, &directParams, &outBuffer, &outBuffer);

            for (int s = 0; s < frameSize; s++) {
                outputaudioframe[s * 2 + 0] += outBuffer.data[0][s];
                outputaudioframe[s * 2 + 1] += outBuffer.data[1][s];
            }

            audible[i].cursor += frameSize;
        }

        if (!SDL_PutAudioStreamData(stream, outputaudioframe, bytesPerFrame)) {
            TraceLog(LOG_WARNING, "Audio stream error: %s", SDL_GetError());
            break;
        }
    }
}
