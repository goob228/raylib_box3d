#ifndef AUDIOHANDLER_H
#define AUDIOHANDLER_H

#include "phonon.h"
#include "flecs.h"
#include "Resource.h"



typedef struct Audible Audible;

typedef struct Audible {
    Resource_key soundres;
    int cursor;            
    float volume;
    bool loop;
    bool playing;


    IPLSource iplSource;
    IPLBinauralEffect binaural;
    IPLDirectEffect direct;
} Audible;


extern ECS_COMPONENT_DECLARE(Audible);

void ah_init();

void ah_update();

SoundData ah_loadWavFile(); 

void StreamAudio(ecs_iter_t *it);

void SpawnAudio(const char* name);

#endif //AUDIOHANDLER_H