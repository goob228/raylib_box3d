#ifndef CAMERA_H
#define CAMERA_H

#include <raylib.h>
#include <rcamera.h>

#include <stdbool.h>
#include "Object.h"


typedef enum {
	CAM_THIRD_PERSON,
	CAM_FIRST_PERSON,
	CAM_TYPE_COUNT
} Cam_type;


extern Object camera;

typedef struct
{
	void (*init)           (Object* self);
	void (*startFrame)     (Object* self);
	void (*endFrame)       (Object* self);
	b3Vec3 (*getForward)   (Object* self);
	b3Vec3 (*getRight)     (Object* self);

	Vector3 (*rotatedPos)  (Object* self, Vector3 pos);

	Camera cam;
	int camMode;

	Vector3 target;
	Vector3 up;


	double pitch;
	double yaw;
	double wanna_pitch;
	double wanna_yaw;
	float sensitivity;

	float dist;

	Cam_type type;

} CameraData;

void gc_init(Object* self);

void gc_update(struct Object* obj);

#endif