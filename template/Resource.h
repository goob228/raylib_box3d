#ifndef RESOURCE_H
#define RESOURCE_H

#include <box3d/math_functions.h>
#include <raylib.h> 

#define RESOURCE_NAME_SIZE 64

#define MAP_USAGE 2

extern b3WorldId g_worldid;

extern Shader skybox_shader;

extern Shader lightmap_shader;

extern Shader discard_shader;

extern const char* global_mapToLoad;

typedef enum {
    RES_NONE,
    RES_MODEL,
    RES_TEXTURE,
    RES_SOUND,
} Res_type;

typedef struct {
    char name[RESOURCE_NAME_SIZE];
    int id;
} Resource_key;

typedef struct OctreeNode OctreeNode;

typedef struct OctreeNode {
    BoundingBox box;
    int* triangleIndexPerMesh;
    int* triangleCountPerMesh;
    OctreeNode* children[8];
    int deepNess;
    int meshCount;
    bool visible;
    bool isLeaf;
} OctreeNode;

typedef struct Tree {
    Mesh* meshes;
    int meshCount;
    OctreeNode* root;
} Tree;

typedef struct {
    float* samples;
    int sampleCount;
} SoundData;

extern Tree mapTree;

void drawOctree(Model mod);

Resource_key loadTextureResource(const char* name);

Resource_key setTextureResource(Texture texture, const char* name);

Texture getTextureResource(Resource_key* key);

Resource_key loadModelResource(const char* name);

Resource_key setModelResource(Model model, const char* name);

Model getModelResource(Resource_key* key);

SoundData getSoundResource(Resource_key* key);

Resource_key loadSoundResource(const char* name);

void setUsageResource(Resource_key* key, int usage);

void initResources();

void clearResources();

#endif //RESOURCE_H