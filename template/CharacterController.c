#include "CharacterController.h"

#include <box3d/box3d.h>

#include "Camera.h"
#include "Object.h"
#include "SysCvar.h"
#include "G_local.h"


static CharacterData* curr_char_data;

static bool MoverFilterCallback( b3ShapeId shapeId, void* context )
{
	Object* self = (Object*)context;
	CharacterData* data = curr_char_data;
	for ( int i = 0; i < data->ignoreCount; ++i )
	{
		if ( B3_ID_EQUALS( shapeId, data->ignoreShapeIds[i] ) )
		{
			return false;
		}
	}

	return true;
}

static bool PlaneResultFcn( b3ShapeId shapeId, const b3PlaneResult* planeResults, int planeCount, void* context )
{
	if ( MoverFilterCallback( shapeId, context ) == false )
	{
		// ignore these planes but continue looking for more
		return true;
	}

	Object* self = (Object*)context;
	CharacterData* data = curr_char_data;

	float maxPush = FLT_MAX;
	bool clipVelocity = true;
	MoverShapeUserData* userData = (MoverShapeUserData*)b3Shape_GetUserData( shapeId );
	if ( userData != 0 )
	{
		maxPush = userData->maxPush;
		clipVelocity = userData->clipVelocity;
	}

	for ( int i = 0; i < planeCount && data->planeCount < PLANE_CAPACITY; ++i )
	{
		//assert( b3IsValidPlane( planeResults[i].plane ) );
		data->planes[data->planeCount] = (b3CollisionPlane){
			planeResults[i].plane,
			maxPush,
			0.0f,
			clipVelocity
		};
		data->planeExtras[data->planeCount] = (struct PlaneExtra){
			b3OffsetPos( data->trans.p, planeResults[i].point ),
			shapeId,
		};
		data->planeCount += 1;
	}

	return true;
}

void character_solveMove2(Object* obj, CharacterData* data, float timeStep, b3Vec3 forward, b3Vec3 right, b3Vec2 throttle, bool clipVelocity)
{
	Object* self = obj;

	curr_char_data = data;

	if (cv_noclip.valueb) {
		data->trans.p = b3MulAdd(data->trans.p, throttle.x, forward);
		data->trans.p = b3MulAdd(data->trans.p, throttle.y, right);
		data->trans.p = b3Add(data->trans.p, (b3Vec3){0.0f, data->velocity.y * timeStep * data->maxSpeed, 0.0f});
		data->velocity.x = 0.0f;
		data->velocity.y = 0.0f;
		data->velocity.z = 0.0f;
		data->onGround = true;
		return;
	}

	float speed = b3Length(data->velocity);
	if (speed < data->minSpeed){
		data->velocity.x = 0.0f;
		data->velocity.z = 0.0f;
	} else if (data->onGround) {
		float control = speed < data->stopSpeed ? data->stopSpeed : speed;

		float drop = control * data->friction * timeStep;
		float newSpeed = b3MaxFloat(0.0f, speed - drop);
		float ratio = newSpeed / speed;
		data->velocity.x *= ratio;
		data->velocity.z *= ratio;
	}
	float maxSpeed = data->sprint ? 2.0f * data->maxSpeed: data->maxSpeed;
	float temp_mstx = maxSpeed*throttle.x;
	b3Vec3 desiredVelocity = b3MulAdd((b3Vec3){temp_mstx * forward.x, temp_mstx * forward.y, temp_mstx * forward.z}, 
												maxSpeed*throttle.y, right);

	float desiredSpeed;
	b3Vec3 desiredDirection = b3GetLengthAndNormalize(&desiredSpeed, desiredVelocity);

	if (desiredSpeed > maxSpeed) {
		desiredVelocity.x *= maxSpeed / desiredSpeed;
		desiredVelocity.y *= maxSpeed / desiredSpeed;
		desiredVelocity.z *= maxSpeed / desiredSpeed;
	}

	

	//Accelerate

	if (data->onGround) {
		data->velocity.y = 0.0f;
	}
	

	float currentSpeed = b3Dot(data->velocity, desiredDirection);
	float addSpeed = maxSpeed - currentSpeed;
	if (addSpeed > 0.0f) {
		float accelSpeed = data->accelerate * maxSpeed * timeStep;
		if (accelSpeed > addSpeed) {
			accelSpeed = addSpeed;
		}
		data->velocity = b3MulAdd(data->velocity, accelSpeed, desiredDirection);
	}
	
	data->velocity.y -= data->gravity * timeStep;

	b3WorldId worldId = g_worldid;
	
	float pogoRestLength = 1.5f + data->capsule.radius;
	float rayLength = pogoRestLength + data->capsule.radius;
	//data->trans.p = b3ToVec3(self->posCurr);
	b3Pos rayOrigin = b3TransformWorldPoint(data->trans, data->capsule.center1);
	b3Vec3 rayTranslation = (b3Vec3){0.0f, -rayLength, 0.0f};
	b3QueryFilter skipTeamFilter = { 1, ~2u };
	b3RayResult rayResult = b3World_CastRayClosest( worldId, rayOrigin, rayTranslation, skipTeamFilter );

	

	// After gravity was applied, disable pogo when still moving up.
	// Avoids getting pulled back to the ground when jumping.
	bool suppressPogo = data->velocity.y > 0.0f;

	if (rayResult.hit == false || suppressPogo) {
		data->onGround = false;
		data->pogoVelocity = 0.0f;
	} else {
		data->onGround = true;
		float pogoCurrentLength = rayResult.fraction * rayLength;

		float zeta = 0.7f;
		float hertz = 4.0f;
		float omega = 2.0f * B3_PI * hertz;
		float omegaH = omega * (1.0f / 60.0f); // there was omega * timestep but i couldnt figure out how to fix deffirent height at different
		float prevPogoVelocity = data->pogoVelocity;
		data->pogoVelocity = ( data->pogoVelocity - omega * omegaH * ( pogoCurrentLength - pogoRestLength ) ) /
						 ( 1.0f + 2.0f * zeta * omegaH + omegaH * omegaH );
		if (b3Shape_IsValid(rayResult.shapeId)) {
			b3BodyId bodyId = b3Shape_GetBody(rayResult.shapeId);
			
			b3BodyType bodyType = b3Body_GetType(bodyId);

			if (bodyType == b3_dynamicBody) {
				b3Body_ApplyForce(bodyId,  b3MulSV( -data->mass*data->gravity,  rayResult.normal), rayResult.point, true);
				b3Body_ApplyLinearImpulse(bodyId,  b3MulSV( -data->mass*(data->pogoVelocity-prevPogoVelocity),  rayResult.normal), rayResult.point, true);
			}
		}
			
	}

	b3Pos startPosition = data->trans.p;
	b3Pos target = b3Add(b3MulAdd(data->trans.p, timeStep, data->velocity), (b3Vec3){0.0f, timeStep*data->pogoVelocity, 0.0f});

	// Want the mover to collide with allies
	b3QueryFilter moverFilter = { .categoryBits = 1, .maskBits = ~0u, .id = 1, .name = "mover_collide" };

	// The cast should ignore allies
	b3QueryFilter castFilter = { .categoryBits = 1, .maskBits = ~2u, .id = 1, .name = "mover_cast" };

	data->totalIterations = 0;
	float tolerance = 0.01f;

	for (int iteration = 0; iteration < 5; iteration++) 
	{
		data->planeCount = 0;
		b3Capsule mover;
		mover.center1 = data->capsule.center1;
		mover.center2 = data->capsule.center2;
		mover.radius = data->capsule.radius;

		b3World_CollideMover(worldId, data->trans.p, &mover, moverFilter, PlaneResultFcn, self);

		b3Vec3 targetDelta = b3Sub(target, data->trans.p);
		b3PlaneSolverResult result = b3SolvePlanes(targetDelta, data->planes, data->planeCount);

		data->totalIterations += result.iterationCount;

		b3Vec3 delta = result.delta;

		float fraction = b3World_CastMover(worldId, data->trans.p, &mover, delta, castFilter,  MoverFilterCallback, self);

		delta.x *= fraction;
		delta.y *= fraction;
		delta.z *= fraction;
		data->trans.p = b3Add(data->trans.p, delta);

		if (b3LengthSquared(delta) < tolerance * tolerance) {
			break;
		}

	}


	float invMassA = 1.0f/data->mass;
	for (int i = 0; i < data->planeCount; i++){
		b3BodyId bodyId = b3Shape_GetBody(data->planeExtras[i].shapeId);
		b3BodyType bodyType = b3Body_GetType(bodyId);

		if (bodyType != b3_dynamicBody) {
			continue;
		}

		b3Pos point = data->planeExtras[i].point;
		b3Vec3 normal = b3Neg(data->planes[i].plane.normal);

		
		float invMassB = b3Body_GetInverseMass(bodyId);
		b3Matrix3 invIB = b3Body_GetWorldInverseRotationalInertia( bodyId );

		b3Pos pB = b3Body_GetWorldCenter( bodyId );
		b3Vec3 rB = b3SubPos( point, pB );

		b3Vec3 rnB = b3Cross( rB, normal );
		float kNormal = invMassA + invMassB + b3Dot( rnB, b3MulMV( invIB, rnB ) );
		float normalMass = kNormal > 0.0f ? 1.0f / kNormal : 0.0f;

		b3Vec3 vB = b3Body_GetLinearVelocity( bodyId );
		b3Vec3 omegaB = b3Body_GetAngularVelocity( bodyId );
		b3Vec3 vrB = b3Add( vB, b3Cross( omegaB, rB ) );
		float vn = b3Dot( b3Sub( vrB, data->velocity ), normal );
		float impulse = b3MaxFloat( -normalMass * vn, 0.0f );

		b3Vec3 P = b3MulSV( impulse, normal );
		data->velocity = b3MulSub( data->velocity, invMassA, P );

		b3Body_ApplyLinearImpulse( bodyId, P, point, true );
		//b3Body_ApplyForce(bodyId,  b3MulSV( data->mass*data->gravity, normal ), point, true);
	}

	if (clipVelocity) {
		// Using the velocity clipper can avoid picking up velocity from depenetration.
		// This allows the mover to avoid velocity from soft collision depenetration.
		data->velocity = b3ClipVector(data->velocity, data->planes, data->planeCount);
	} else if (timeStep > 0.0f) {
		// Using the position delta is more holistic and intuitive in some cases.
		data->velocity = b3Sub(data->trans.p, startPosition);
		float temp_factor = 1.0f / timeStep;
		data->velocity.x *= temp_factor;
		data->velocity.y *= temp_factor;
		data->velocity.z *= temp_factor;
	}
}

void character_update2(Object* obj, CharacterData* data, EventPtr* eventptr, Position* pos, Rotater* rot)
{
	Object* self = obj;
	pos->prev = pos->curr;
	pos->curr = b3ToPos(data->trans.p);
	if (!data->camera) return;
	CameraData* camdata = (CameraData*)data->camera->data;
	b3Vec2 throttle = { 0.0f, 0.0f };
	b3Vec3 forward = camdata->getForward(data->camera);
	b3Vec3 right = camdata->getRight(data->camera);
	right = b3Normalize(right);
	if (!cv_noclip.valueb) {
		forward.y = 0.0f;
	}
	
	forward = b3Normalize(forward);
	
	EventHandler* ev = eventptr->ptr;

	if (ev->keys & EH_K_W) {
		throttle.x += 1.0f;
	}
	if (ev->keys & EH_K_S) {
		throttle.x -= 1.0f;
	}
	if (ev->keys & EH_K_A) {
		throttle.y += 1.0f;
	}
	if (ev->keys & EH_K_D) {
		throttle.y -= 1.0f;
	}

	if ((ev->keys & EH_K_SPACE) && data->onGround == true) {
		data->velocity.y = data->jumpSpeed;
		data->onGround = false;
	}
	if (data->onGround && (ev->keys & EH_K_SHIFT)) {
		data->sprint = true;
	} else {
		data->sprint = false;
	}

	float hertz = host_netTPS;
	float timeStep = hertz > 0.0f ? 1.0f / hertz : 0.0f;

	character_solveMove2(self, data, timeStep, forward, right, throttle, true);
}

void char_draw(struct Object* self)
{	
	CharacterData* data = (CharacterData*)self->data;
	if (!data->camera) return;
	CameraData* camdata = (CameraData*)data->camera->data;
	if (camdata->type == CAM_FIRST_PERSON) return;
	Model md = getModelResource(&(self->modelres));
	md.transform = self->transform;
	md.materials[0].maps[MATERIAL_MAP_ALBEDO].texture = getTextureResource(&(self->texres));
	DrawModel(md, (Vector3){0.0f, 0.0f, 0.0f}, 1.0f, WHITE);
}


void character_create2(Object* object, CharacterData* data, Position* pos, Object* camera)
{
	Object* self = object;
	
	data->capsule = (b3Capsule){ { 0.0f, -0.25f, 0.0f }, { 0.0f, 0.25f, 0.0f }, 0.2f };
	data->trans = b3Transform_identity;
	data->trans.p = (b3Vec3){pos->curr.x, pos->curr.y, pos->curr.z};
	data->velocity = b3Vec3_zero;
	data->camera = camera;
	data->jumpSpeed = 10.0f;
	data->maxSpeed = 8.0f;
	data->minSpeed = 0.01f;
	data->stopSpeed = 1.0f;
	data->accelerate = 10.0f;
	data->friction = 7.0f;
	data->gravity = 20.0f;
	data->mass = 100.0f;
	data->onGround = false;
	data->sprint = false;

	data->planeCount = 0;
	data->totalIterations = 0;
	data->ignoreCount = 0;
	data->ignoreShapeIds = 0;

	data->pogoVelocity = 0.0f;

}
