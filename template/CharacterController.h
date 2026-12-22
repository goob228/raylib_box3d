#ifndef CHARACTERCONTROLLER_H
#define CHARACTERCONTROLLER_H

#include "Object.h"

#include <box3d/box3d.h>



#define PLANE_CAPACITY 8

typedef struct
{
	float maxPush;
	bool clipVelocity;
} MoverShapeUserData;

struct PlaneExtra
{
	b3Pos point;
	b3ShapeId shapeId;
};

typedef struct {

	b3CollisionPlane planes[PLANE_CAPACITY];
	struct PlaneExtra planeExtras[PLANE_CAPACITY];
	b3Capsule capsule;
	b3Transform trans;

	b3Vec3 velocity;

	Object* camera;

	float jumpSpeed;
	float maxSpeed;
	float minSpeed;
	float stopSpeed;
	float accelerate;
	float friction;
	float gravity;
	float mass;

	float pogoVelocity;

	int planeCount;
	int totalIterations;
	int ignoreCount;
	b3ShapeId* ignoreShapeIds;

	bool onGround;
	bool sprint;

} CharacterData;



void character_update2(Object* obj, CharacterData* data, EventPtr* eventptr, Position* pos, Rotater* rot);

void character_create2(Object* object, CharacterData* data, Position* pos, Object* camera);

void map_draw2(Drawable* drawable);









#endif // CHARACTERCONTROLLER_H