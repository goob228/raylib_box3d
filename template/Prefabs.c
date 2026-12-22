#include "Prefabs.h"

#include <math.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>

#include "Object.h"
#include "Camera.h"

#include <box3d/box3d.h>
#include <rlgl.h>
#include <external/glad.h>

#include "Resource.h"
#include "EventHandler.h"
#include "Animation.h"
#include "G_local.h"
#include "Zone.h"
#include "model_shared.h"
#include "SysCvar.h"

extern EventHandler eventhandlers[5];


extern Object camera;

/*


Object* wheel_create(Object* object)
{
	Object* wheel = object;

	wheel->update = (&wheel_update);

	WheelData* wheeldata = (WheelData*)wheel->data;

	wheeldata->defaultPos = (b3Vec3){ wheel->pos.x, wheel->pos.y, wheel->pos.z };
	wheeldata->springLen = 0.0f;
	wheeldata->prevHeight = 0.0f;
	wheeldata->angle = 0.0f;
	wheeldata->weight = 60.0f;

	wheeldata->speed = 0.0f;
	wheeldata->radius = 0.45f;
	wheeldata->YZangle = 0.0f;


	return wheel;
}

void wheel_update(Object* obj, Playground* playground)
{
	Object* self = obj;
	WheelData* wheeldata = (WheelData*)self->data;
	if (wheeldata->car) {
		self->pos = (Vector3){ wheeldata->defaultPos.x, 
				wheeldata->defaultPos.y - wheeldata->prevHeight + wheeldata->radius, wheeldata->defaultPos.z};
		wheeldata->YZangle += wheeldata->speed / wheeldata->radius * host_netinterval;
		wheeldata->YZangle = fmodf(wheeldata->YZangle, 2 * PI);
		self->rot = QuaternionFromEuler(wheeldata->YZangle, wheeldata->angle, 0.0f);
	}
	self->updateMatrix((Object*)self);
}


void vecToWheel(b3Vec3* vec, float angel)
{
	vec->x = vec->x * cosf(angel) - vec->z * sinf(angel);

	vec->z = vec->z * cosf(angel) + vec->x * sinf(angel);
}

float zVecFromWheel(b3Vec3* vec, float angel)
{
	return vec->z * cosf(angel) + vec->x * sinf(angel);
}


Object* car_create(Object* object, Playground* playground)
{
	Object* car = object;

	

	CarData* cardata = (CarData*)car->data;

	cardata->steer = (&car_steer);
	cardata->og_update = object->update;
	car->update = (&car_update);


	cardata->springLen = 1.1f;
	cardata->springStiffness = 800.0f;
	cardata->springDamping = 0.9f;
	cardata->tireFriction = 0.8f;
	cardata->accelerating = false;
	cardata->braking = false;
	cardata->torqueCurve = curve_create();
	cardata->torque = 40.0f;
	cardata->maxSpeed = 70.0f;
	cardata->wheelCount = 0;

	
	
	
	cardata->springStiffness = 10.0f * b3Body_GetMass(playground->bodies[car->physId]) * 20.0f * 0.25f;


	b3Vec3 masscen = b3Body_GetLocalCenter(playground->bodies[car->physId]);
 
	cardata->springDamping = 5.0f;


	cardata->torqueCurve.len = 11;
	float mv[] = { 0.5f, 0.6f, 0.8f, 0.95f, 1.0f ,1.0f ,1.0f, 0.9f, 0.5f, 0.2f, 0.0f };
	for (int i = 0; i < cardata->torqueCurve.len; i++) {
		cardata->torqueCurve.val[i] = mv[i];
	}


	return car;
}


void car_steer(Object* self, float angleDeg)
{
	CarData* cardata = (CarData*)self->data;
	if (cardata->wheelCount >= 2) {
		((WheelData*)cardata->wheels[0]->data)->angle = angleDeg * DEG2RAD;
		((WheelData*)cardata->wheels[1]->data)->angle = angleDeg * DEG2RAD;
	}
}



void car_update(Object* obj, Playground* playground)
{	
	Object* self = (Object*)obj;
	CarData* cardata = (CarData*)self->data;
	cardata->og_update(obj, playground);

	b3BodyId bid = playground->bodies[self->physId];

	float bodyMass = b3Body_GetMass(bid);

	b3WorldTransform transform = b3Body_GetTransform(bid);

	b3Pos pos = b3Body_GetPosition(bid);

	b3Vec3 linVel = b3Body_GetLinearVelocity(bid);

	b3Vec3 anVel =  b3Body_GetAngularVelocity(bid);

	b3Vec3 wheelVel = { 0 };


	for (int i = 0; i < cardata->wheelCount; i++) {
		if (!cardata->wheels[i]) continue;
		wheelVel = b3Body_GetLocalPointVelocity(bid, ((WheelData*)cardata->wheels[i]->data)->defaultPos);
		wheelVel = b3Body_GetLocalVector(bid, wheelVel);
		vecToWheel(&wheelVel, ((WheelData*)cardata->wheels[i]->data)->angle);
		b3Pos rayorigin = b3Body_GetWorldPoint(bid, ((WheelData*)cardata->wheels[i]->data)->defaultPos);
		b3Vec3 raytranslation = (b3Vec3){0.0f, -((WheelData*)cardata->wheels[i]->data)->springLen, 0.0f };

		raytranslation = b3Body_GetWorldVector(bid, raytranslation);
		

		b3QueryFilter skipTeamFilter = { 1, ~2u };
		b3RayResult result = b3World_CastRayClosest(playground->worldId, rayorigin, raytranslation, skipTeamFilter);

		b3Vec3 force = (b3Vec3){ 0 };
		b3Vec3 springVel = (b3Vec3){ 0 };

		b3Vec3 springforce = (b3Vec3){ 0 };

		b3Vec3 frictionforce = (b3Vec3){ 0 };

		b3Vec3 torqueforce = (b3Vec3){ 0 };



		if (cardata->accelerating) {

			((WheelData*)cardata->wheels[i]->data)->speed += cardata->torqueCurve.evaluate(&cardata->torqueCurve, ((WheelData*)cardata->wheels[i]->data)->speed / cardata->maxSpeed) * cardata->torque * host_netinterval;

			//torqueforce = _torqueCurve.evaluate(wheelVel.z / _maxSpeed) * _torque * b3Vec3_axisZ;
			//vecToWheel(&torqueforce, -_wheels[i]->_angle);
			//torqueforce = b3Body_GetWorldVector(bid, torqueforce);
		}
		else {
			float basicFriction = 10.0f * host_netinterval;
			if (((WheelData*)cardata->wheels[i]->data)->speed > 0.0f) 
				((WheelData*)cardata->wheels[i]->data)->speed -= Clamp(basicFriction, 0.0f, ((WheelData*)cardata->wheels[i]->data)->speed);
			else 
				((WheelData*)cardata->wheels[i]->data)->speed += Clamp(basicFriction, 0.0f, -((WheelData*)cardata->wheels[i]->data)->speed);
		}
		

		float maxVelFric = 30.0f * host_netinterval;
		
		

		if (cardata->braking && i >= 2) {
			((WheelData*)cardata->wheels[i]->data)->speed = 0.0f;
			//if (_wheels[i]->_speed > 0.0f) _wheels[i]->_speed -= Clamp(maxVelFric, 0.0f, _wheels[i]->_speed);
			//else _wheels[i]->_speed += Clamp(maxVelFric, 0.0f, -_wheels[i]->_speed);
		}


		if (result.hit == false) {
			playground->lines[i * 2 + 0].x = rayorigin.x;
			playground->lines[i * 2 + 0].y = rayorigin.y;
			playground->lines[i * 2 + 0].z = rayorigin.z;

			playground->lines[i * 2 + 1].x = rayorigin.x + raytranslation.x;
			playground->lines[i * 2 + 1].y = rayorigin.y + raytranslation.y;
			playground->lines[i * 2 + 1].z = rayorigin.z + raytranslation.z;

			((WheelData*)cardata->wheels[i]->data)->prevHeight = ((WheelData*)cardata->wheels[i]->data)->springLen;

		}
		else {
			playground->lines[i * 2 + 0].x = rayorigin.x;
			playground->lines[i * 2 + 0].y = rayorigin.y;
			playground->lines[i * 2 + 0].z = rayorigin.z;

			playground->lines[i * 2 + 1].x = result.point.x;
			playground->lines[i * 2 + 1].y = result.point.y;
			playground->lines[i * 2 + 1].z = result.point.z;

			springVel = (b3Vec3){ 0.0f, wheelVel.y, 0.0f };
			springVel = b3Body_GetWorldVector(bid, springVel);
			float spring_factor_pid = ((result.fraction - 1.0f) * cardata->springStiffness);
			springforce = b3MulSub(b3Mul(raytranslation, (b3Vec3){ spring_factor_pid , spring_factor_pid,
											spring_factor_pid}), cardata->springDamping, springVel);
			float scalarSpringForce = b3Dot(springforce, result.normal);
			springforce = b3Mul(result.normal, (b3Vec3) { scalarSpringForce, scalarSpringForce
			, scalarSpringForce
			}); // scalarSpringForce * result.normal;

			float diff = ((WheelData*)cardata->wheels[i]->data)->speed - wheelVel.z;

			float pifagor_2 = wheelVel.x * wheelVel.x + diff * diff;
			float pifagor = sqrtf(pifagor_2);
			if (pifagor_2 >= maxVelFric * maxVelFric) {
				((WheelData*)cardata->wheels[i]->data)->sliding = true;
				float factor = maxVelFric / pifagor;
				wheelVel.x *= factor;
				diff *= factor;
			}
			else {
				((WheelData*)cardata->wheels[i]->data)->sliding = false;
			}

			//if (_accelerating);
			((WheelData*)cardata->wheels[i]->data)->speed -= diff;

			frictionforce = (b3Vec3){ -wheelVel.x * (float)host_netTPS * bodyMass * 0.25f, 0.0f, 0.0f }; //-wheelVel.x * (float)playground->_targetFPS * b3Vec3_axisX * bodyMass * 0.25f;
			vecToWheel(&frictionforce, -((WheelData*)cardata->wheels[i]->data)->angle);
			frictionforce = b3Body_GetWorldVector(bid, frictionforce);
			
			float friction_force_factor = b3Dot(frictionforce, result.normal);

			frictionforce = b3MulSub(frictionforce, friction_force_factor, result.normal);

			torqueforce = (b3Vec3){ 0.0f, 0.0f, diff * (float)host_netTPS * bodyMass * 0.25f };
				//diff * (float)playground->_targetFPS * b3Vec3_axisZ * bodyMass * 0.25f;
			vecToWheel(&torqueforce, -((WheelData*)cardata->wheels[i]->data)->angle);
			torqueforce = b3Body_GetWorldVector(bid, torqueforce);
			
			float torque_force_factor = b3Dot(torqueforce, result.normal);

			torqueforce = b3MulSub(torqueforce, torque_force_factor, result.normal);

			force = (b3Vec3){	springforce.x + frictionforce.x + torqueforce.x,
								springforce.y + frictionforce.y + torqueforce.y,
								springforce.z + frictionforce.z + torqueforce.z };

			b3Body_ApplyForce(bid, force, result.point, true);


			((WheelData*)cardata->wheels[i]->data)->prevHeight = ((WheelData*)cardata->wheels[i]->data)->springLen * result.fraction;
		}
		float factor1 = 10.0f;


		playground->lines[8 + i * 2 + 0].x = rayorigin.x;
		playground->lines[8 + i * 2 + 0].y = rayorigin.y;
		playground->lines[8 + i * 2 + 0].z = rayorigin.z;
		
		playground->lines[8 + i * 2 + 1].x = rayorigin.x + springforce.x * factor1 / cardata->springStiffness;
		playground->lines[8 + i * 2 + 1].y = rayorigin.y + springforce.y * factor1 / cardata->springStiffness;
		playground->lines[8 + i * 2 + 1].z = rayorigin.z + springforce.z * factor1 / cardata->springStiffness;

		float factor2 = 0.1f;
		
		playground->lines[16 + i * 2 + 0].x = rayorigin.x;
		playground->lines[16 + i * 2 + 0].y = rayorigin.y;
		playground->lines[16 + i * 2 + 0].z = rayorigin.z;

		playground->lines[16 + i * 2 + 1].x = rayorigin.x + frictionforce.x * factor2 / ((WheelData*)cardata->wheels[i]->data)->weight;
		playground->lines[16 + i * 2 + 1].y = rayorigin.y + frictionforce.y * factor2 / ((WheelData*)cardata->wheels[i]->data)->weight;// -weight * 0.25;
		playground->lines[16 + i * 2 + 1].z = rayorigin.z + frictionforce.z * factor2 / ((WheelData*)cardata->wheels[i]->data)->weight;
		
	}
	
	cardata->accelerating = false;
	cardata->braking = false;
}
*/


