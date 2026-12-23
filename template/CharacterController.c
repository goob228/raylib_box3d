#include "CharacterController.h"

#include <box3d/box3d.h>

#include "Camera.h"
#include "Object.h"
#include "SysCvar.h"
#include "G_local.h"




typedef struct CastContext
{
	DynamicMoverCastResult result;
	b3BodyId moverId;
} CastContext;


static float CastCallback( b3ShapeId shapeId, b3Pos point, b3Vec3 normal, float fraction,
						   uint64_t userMaterialId, int triangleIndex, int childIndex,
						   void* context )
{
	(void)triangleIndex;
	(void)childIndex;

	CastContext* castContext = (CastContext*)context;
	b3BodyId bodyId = b3Shape_GetBody( shapeId );

	// The probes start inside or on the capsule. Sensors can't hold up the mover.
	if ( B3_ID_EQUALS( bodyId, castContext->moverId ) || b3Shape_IsSensor( shapeId ) )
	{
		return -1.0f;
	}

	DynamicMoverCastResult* result = &castContext->result;
	result->point = point;
	result->normal = normal;
	result->bodyId = bodyId;
	result->userMaterialId = userMaterialId;
	result->fraction = fraction;
	result->hit = true;
	return fraction;
}

static b3Pos b3PosAdd(b3Pos a, b3Pos b)
{
    return (b3Pos){a.x + b.x, a.y + b.y, a.z + b.z};
}

static b3Vec3 b3MulFV(float a, b3Vec3 b)
{
    return (b3Vec3){b.x * a, b.y * a, b.z * a};
}

static void char_launch(CharacterData* data)
{
	// This removes the pogo step down on the next update.
	data->m_onGround = false;
	data->m_walkable = false;
	data->m_jumping = true;
	data->m_jumpTicks = 0;
}

static bool char_jump(CharacterData* data)
{
	if ( data->m_onGround == false || data->m_walkable == false )
	{
		return false;
	}

	float surfaceVelocity = 0.0f;
	if ( b3Body_IsValid( data->m_castResult.bodyId ) )
	{
		b3Vec3 v = b3Body_GetWorldPointVelocity( data->m_castResult.bodyId, data->m_castResult.point );
		surfaceVelocity = v.y;
	}

	float mass = b3Body_GetMass( data->m_moverId );
	float vy = b3Body_GetLinearVelocity( data->m_moverId ).y;

	// Remove the pogo constraint velocity but add the surface velocity.
	float dv = b3MaxFloat( 0.0f, data->m_jumpSpeed - vy ) + surfaceVelocity;
	b3Body_ApplyLinearImpulseToCenter( data->m_moverId, (b3Vec3){ 0.0f, mass * dv, 0.0f }, true );

	char_launch(data);
	return true;
}


static void CreateMoverJoint(CharacterData* data, b3BodyId baseId )
{
	b3MoverJointDef moverDef = b3DefaultMoverJointDef();
	moverDef.linearVelocity = data->m_velocity;
	moverDef.maxForce = data->m_maxGroundForce;
	moverDef.base.bodyIdA = baseId;
	moverDef.base.bodyIdB = data->m_moverId;
	moverDef.base.collideConnected = true;

	data->m_moverJointId = b3CreateMoverJoint( data->m_worldId, &moverDef );
}

void character_update(Object* obj, CharacterData* data, EventPtr* eventptr, Position* pos, Rotater* rot)
{

	CameraData* camdata = (CameraData*)camera.data;
	b3Vec2 throttle = { 0.0f, 0.0f };
	b3Vec3 forward = camdata->getForward(&camera);
	b3Vec3 right = camdata->getRight(&camera);
	right = b3Normalize(right);

    if (!cv_noclip.valueb) {
        forward.y = 0.0f;
    }
	
	forward = b3Normalize(forward);

    EventHandler* ev = eventptr->ptr;
    
    float speedScale = 1.0f;
    if (data->m_onGround && (ev->keys & EH_K_SHIFT)) {
		speedScale = 2.0f;
    }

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

    if (ev->keys & EH_K_SPACE) {
        char_jump(data);
    }

    float hertz = host_netTPS;
	float timeStep = hertz > 0.0f ? 1.0f / hertz : 0.0f;

    float maxSpeed = speedScale * data->m_maxSpeed;

	// Reach further while grounded so the spring can find the ground over a step
	float stepDownLength = data->m_pogoRestLength;
	float rayLength = data->m_onGround ?  data->m_pogoRestLength + stepDownLength :  data->m_pogoRestLength;
	b3Vec3 translation = { 0.0f, -rayLength, 0.0f };

	b3Pos position = b3Body_GetPosition(  data->m_moverId );
	b3Pos origin = b3PosAdd(position, data->m_capsule.center1);

    pos->prev = pos->curr;
    

    b3Vec3 desiredVelocity =  b3Add(b3MulFV(maxSpeed * throttle.x, forward), b3MulFV(maxSpeed * throttle.y, right));
    

    if (cv_noclip.valueb) {
        if (data->afternoclip == false) {
            bool moverJointValid = b3Joint_IsValid( data->m_moverJointId );
            if (moverJointValid) b3DestroyJoint( data->m_moverJointId, false );
            bool pogoJointValid = b3Joint_IsValid( data->m_pogoJointId );
            if (pogoJointValid) b3DestroyJoint( data->m_pogoJointId, false );
            b3Body_Disable(data->m_moverId);
            
        }
        data->afternoclip = true;
        
        pos->curr = b3PosAdd(pos->curr, (b3Pos){desiredVelocity.x * timeStep, desiredVelocity.y * timeStep, desiredVelocity.z * timeStep});

            
		return;
	}

    if (data->afternoclip) {
        data->afternoclip = false;
        b3Body_Enable(data->m_moverId);
        b3Quat curent_rot = b3Body_GetRotation(data->m_moverId);
        b3Body_SetTransform(data->m_moverId, pos->curr, curent_rot);
        return;
    }

    pos->curr = b3PosAdd(position, data->m_capsule.center2);
    


	b3QueryFilter queryFilter = {
		.categoryBits = data->m_filter.categoryBits,
		.maskBits = data->m_filter.maskBits,
		.id = 0,
		.name = "dynamic_mover_pogo",
	};

	CastContext castContext = { (DynamicMoverCastResult){0}, data->m_moverId };
	b3World_CastRay( data->m_worldId, origin, translation, queryFilter, CastCallback, &castContext );
	data->m_castResult = castContext.result;

	data->m_probes[0] = (DynamicMoverProbe){ origin, translation, data->m_castResult.hit ? data->m_castResult.fraction : 1.0f,
					data->m_castResult.hit };
	data->m_probeCount = 1;
	data->m_selectedProbe = 0;

	b3Vec3 pogoOffset = b3Vec3_zero;

	bool centerWalkable = data->m_castResult.hit && data->m_castResult.normal.y >= data->m_minGroundNormalY;
	if ( centerWalkable == false && data->m_enableSkirtPogo )
	{
		// The skirt turns with the direction of travel so ties go to the leading probe
		b3Vec3 moverVelocity = b3Body_GetLinearVelocity( data->m_moverId );
		b3Vec3 heading = { moverVelocity.x, 0.0f, moverVelocity.z };
		if ( b3LengthSquared( heading ) < FLT_EPSILON )
		{
			heading = b3Vec3_axisX;
		}

		heading = b3Normalize( heading );
		b3Vec3 side = { -heading.z, 0.0f, heading.x };

		float bestDisplacement = FLT_MAX;
		for ( int i = 0; i < m_skirtCount; ++i )
		{
			b3CosSin cs = b3ComputeCosSin( 2.0f * B3_PI * i / m_skirtCount );
			b3Vec3 offset = b3MulFV(data->m_capsule.radius, b3MulAdd(b3MulFV(cs.cosine, heading), cs.sine, side));
            
			b3Pos skirtOrigin = (b3Pos){origin.x + offset.x, origin.y + offset.y, origin.z + offset.z};
			CastContext skirtContext = { (DynamicMoverCastResult){0}, data->m_moverId };
			b3World_CastRay( data->m_worldId, skirtOrigin, translation, queryFilter, CastCallback,
							 &skirtContext );

			data->m_probes[data->m_probeCount] = (DynamicMoverProbe){ skirtOrigin, translation,
									   skirtContext.result.hit ? skirtContext.result.fraction : 1.0f, skirtContext.result.hit };

			// Use the walkable result that causes the least movement. With none the mover keeps
			// the central hit and slides off the steep surface.
			if ( skirtContext.result.hit && skirtContext.result.normal.y >= data->m_minGroundNormalY )
			{
				float displacement = b3AbsFloat( skirtContext.result.fraction * rayLength - data->m_pogoRestLength );
				if ( displacement < bestDisplacement )
				{
					bestDisplacement = displacement;
					data->m_castResult = skirtContext.result;
					data->m_selectedProbe = data->m_probeCount;
					pogoOffset = offset;
				}
			}

			data->m_probeCount += 1;
		}
	}

	// Should jumping end?
	if ( data->m_jumping )
	{
		data->m_jumpTicks += 1;

		// Jump ticks allow time for the jump to leave the ground. Otherwise jumping ends
		// when the character approaches the current ground.
		if ( data->m_jumpTicks > 2 && data->m_castResult.hit &&
			 b3Dot( data->m_velocity, data->m_castResult.normal ) <= 0.0f )
		{
			data->m_jumping = false;
		}
	}

	if ( data->m_castResult.hit )
	{
		// Is the ground too steep to walk?
		data->m_walkable = data->m_castResult.normal.y >= data->m_minGroundNormalY;

		// The cast can still hit while jumping.
		data->m_onGround = data->m_jumping == false;

		if ( data->m_onGround )
		{
			if ( data->m_walkable )
			{
				data->m_timeSliding = b3MaxFloat( data->m_timeSliding - timeStep, 0.0f );
			}
			else
			{
				data->m_timeSliding = b3MinFloat( data->m_timeSliding + timeStep, data->m_slideDuration );
			}
		}
	}
	else
	{
		data->m_onGround = false;
		data->m_walkable = false;
		data->m_timeSliding = b3MaxFloat( data->m_timeSliding - timeStep, 0.0f );
	}

	// Connect the mover joint to platform. Acts like friction.
	b3BodyId baseId = data->m_groundId;
	if ( data->m_castResult.hit && data->m_platformMaterialId != 0 &&
		 data->m_castResult.userMaterialId == data->m_platformMaterialId &&
		 b3Body_GetType( data->m_castResult.bodyId ) == b3_kinematicBody )
	{
		baseId = data->m_castResult.bodyId;
	}

	// The mover joint can be destroyed if attached to a platform that gets destroyed.
	bool moverJointValid = b3Joint_IsValid( data->m_moverJointId );

	if ( moverJointValid == false ||
		 B3_ID_EQUALS( b3Joint_GetBodyA( data->m_moverJointId ), baseId ) == false )
	{
		if ( moverJointValid )
		{
			b3DestroyJoint( data->m_moverJointId, false );
		}

		CreateMoverJoint(data,  baseId );
	}

	data->m_velocity = b3Sub(b3Body_GetLinearVelocity( data->m_moverId ), b3Body_GetLinearVelocity( baseId ));

	// Friction acts in the horizontal plane. The pogo owns the vertical motion.
	if ( data->m_onGround )
	{
		float speed = sqrtf( data->m_velocity.x * data->m_velocity.x + data->m_velocity.z * data->m_velocity.z );
		if ( speed < data->m_minSpeed )
		{
			data->m_velocity.x = 0.0f;
			data->m_velocity.z = 0.0f;
		}
		else
		{
			// Linear damping above stopSpeed and fixed reduction below stopSpeed
			float control = speed < data->m_stopSpeed ? data->m_stopSpeed : speed;

			// friction has units of 1/time
			float drop = control * data->m_friction * timeStep;
			float newSpeed = b3MaxFloat( 0.0f, speed - drop );
			float ratio = newSpeed / speed;
			data->m_velocity.x *= ratio;
			data->m_velocity.z *= ratio;
		}
	}

	// Mover force
	float maxForce;
	if ( data->m_onGround )
	{
		if ( data->m_slideDuration > 0.0f )
		{
			float scale = b3ClampFloat( 1.0f - data->m_timeSliding / data->m_slideDuration, 0.0f, 1.0f );
			maxForce = scale * data->m_maxGroundForce;
		}
		else
		{
			maxForce = data->m_walkable ? data->m_maxGroundForce : 0.0f;
		}
	}
	else
	{
		maxForce = data->m_maxAirForce;
	}

	b3MoverJoint_SetMaxVelocityForce( data->m_moverJointId, maxForce );

    

	
	

	float desiredSpeed;
	b3Vec3 desiredDirection = b3GetLengthAndNormalize( &desiredSpeed, desiredVelocity );

	if ( desiredSpeed > maxSpeed )
	{
		desiredSpeed = maxSpeed;
	}

	// Accelerate
	float currentSpeed = b3Dot( data->m_velocity, desiredDirection );
	float addSpeed = maxSpeed - currentSpeed;
	if ( addSpeed > 0.0f )
	{
		float steer = data->m_walkable ? 1.0f : data->m_airSteer;
		float accelSpeed = steer * data->m_accelerate * maxSpeed * timeStep;
		if ( accelSpeed > addSpeed )
		{
			accelSpeed = addSpeed;
		}

		//data->m_velocity.x += accelSpeed * desiredDirection.x;
		//data->m_velocity.z += accelSpeed * desiredDirection.z;
        data->m_velocity = b3MulAdd(data->m_velocity, accelSpeed, desiredDirection);
    }

	if ( data->m_castResult.hit == true && b3IsNormalized( data->m_castResult.normal ) )
	{
		data->m_pogoLength = data->m_castResult.fraction * rayLength;

		float moverMass = b3Body_GetMass( data->m_moverId );
		float gravity = b3Length( b3World_GetGravity( data->m_worldId ) );
		float moverWeight = data->m_gravityScale * gravity * moverMass;

		bool pogoJointValid = b3Joint_IsValid( data->m_pogoJointId );

		// Create or recreate the pogo joint as needed.
		if ( B3_ID_EQUALS( data->m_castResult.bodyId, data->m_surfaceBodyId ) == false ||
			 pogoJointValid == false )
		{
			if ( pogoJointValid )
			{
				data->m_pogoImpulse = b3PogoJoint_GetImpulse( data->m_pogoJointId );
				data->m_pogoVelocity = b3PogoJoint_GetCurrentSpeed( data->m_pogoJointId );

				b3DestroyJoint( data->m_pogoJointId, false );
				data->m_pogoJointId = b3_nullJointId;
			}

			data->m_surfaceBodyId = data->m_castResult.bodyId;

			b3PogoJointDef pogoDef = b3DefaultPogoJointDef();
			pogoDef.base.localFrameA.p =
				b3Body_GetLocalPoint( data->m_surfaceBodyId, data->m_castResult.point );
			pogoDef.base.localFrameB.p = b3Add(data->m_capsule.center1, pogoOffset);
			pogoDef.normal = data->m_castResult.normal;
			pogoDef.base.bodyIdA = data->m_surfaceBodyId;
			pogoDef.base.bodyIdB = data->m_moverId;
			pogoDef.base.collideConnected = true;
			pogoDef.restLength = data->m_pogoRestLength;
			pogoDef.hertz = data->m_pogoHertz;
			pogoDef.dampingRatio = data->m_pogoDampingRatio;
			pogoDef.maxCompressionForce = data->m_pogoCompressionScale * moverWeight;

			// Warm start from the joint that was just destroyed
			pogoDef.impulse = data->m_pogoImpulse;
			pogoDef.velocity = data->m_pogoVelocity;

			if ( data->m_jumping )
			{
				// Don't allow the pogo to pull down
				pogoDef.maxTensionForce = 0.0f;
			}
			else
			{
				// The pogo can pull down at a multiple of the gravity force.
				pogoDef.maxTensionForce = data->m_pogoTensionScale * moverWeight;
			}

			data->m_pogoJointId = b3CreatePogoJoint( data->m_worldId, &pogoDef );
		}
		else
		{
			// Preserve the joint, improving performance.

			b3Transform localFrameA;
			localFrameA.p = b3Body_GetLocalPoint( data->m_surfaceBodyId, data->m_castResult.point );
			localFrameA.q = b3Quat_identity;
			b3Joint_SetLocalFrameA( data->m_pogoJointId, localFrameA );

			b3Transform localFrameB;
			localFrameB.p = b3Add(data->m_capsule.center1, pogoOffset);
			localFrameB.q = b3Quat_identity;
			b3Joint_SetLocalFrameB( data->m_pogoJointId, localFrameB );

			b3PogoJoint_SetNormal( data->m_pogoJointId, data->m_castResult.normal );

			if ( data->m_jumping )
			{
				// Don't allow the pogo to pull down
				b3PogoJoint_SetMaxTensionForce( data->m_pogoJointId, 0.0f );
			}
			else
			{
				// The pogo can pull down at a multiple of the gravity force.
				b3PogoJoint_SetMaxTensionForce( data->m_pogoJointId, data->m_pogoTensionScale * moverWeight );
			}

			b3PogoJoint_SetMaxCompressionForce( data->m_pogoJointId,
												data->m_pogoCompressionScale * moverWeight );

			b3PogoJoint_SetSpringHertz( data->m_pogoJointId, data->m_pogoHertz );
			b3PogoJoint_SetSpringDampingRatio( data->m_pogoJointId, data->m_pogoDampingRatio );
		}
	}
	else
	{
		if ( b3Joint_IsValid( data->m_pogoJointId ) )
		{
			b3DestroyJoint( data->m_pogoJointId, false );
			data->m_pogoJointId = b3_nullJointId;
		}

		data->m_surfaceBodyId = b3_nullBodyId;
		data->m_pogoImpulse = 0.0f;
		data->m_pogoVelocity = 0.0f;
		data->m_pogoLength = 0.0f;
	}

	b3MoverJoint_SetLinearVelocity( data->m_moverJointId, data->m_velocity );
}

void char_draw(struct Object* self)
{	
	CharacterData* data = (CharacterData*)self->data;
	CameraData* camdata = (CameraData*)camera.data;
	if (camdata->type == CAM_FIRST_PERSON) return;
	Model md = getModelResource(&(self->modelres));
	md.transform = self->transform;
	md.materials[0].maps[MATERIAL_MAP_ALBEDO].texture = getTextureResource(&(self->texres));
	DrawModel(md, (Vector3){0.0f, 0.0f, 0.0f}, 1.0f, WHITE);
}




void character_create(Object* object, CharacterData* data, Position* pos, Object* camera)
{
    const uint64_t MoverBit = 0x2;
    const uint64_t AllBits = ~0ull;
    const uint64_t DebrisBit = 0x40;

    b3Filter filter = (b3Filter){ MoverBit, AllBits & ~DebrisBit, 0 };

	data->m_capsule = (b3Capsule){ { 0.0f, -0.5f, 0.0f }, { 0.0f, 0.5f, 0.0f }, 0.3f };
	data->m_filter = filter;
	data->m_jumpSpeed = 10.0f;
	data->m_maxSpeed = 8.0f;
	data->m_minSpeed = 0.01f;
	data->m_stopSpeed = 1.0f;
	data->m_accelerate = 10.0f;
	data->m_airSteer = 1.0f; // 0.25f; in original, 1.0f - full air steer like quake
	data->m_friction = 7.0f;
	data->m_gravityScale = 2.0f;
	data->m_maxGroundForce = 6000.0f;
	data->m_maxAirForce = 1500.0f;
	data->m_pogoRestLength = 1.5f + data->m_capsule.radius; //0.9f;
	data->m_pogoHertz = 3.0f;
	data->m_pogoDampingRatio = 0.8f;
	data->m_pogoCompressionScale = 100.0f;
	data->m_pogoTensionScale = 100.0f;
	data->m_enableSkirtPogo = true;
	data->m_platformMaterialId = 7;
    data->afternoclip = false;

	data->m_worldId = g_worldid;
	data->m_velocity = b3Vec3_zero;
	data->m_onGround = false;
	data->m_walkable = false;
	data->m_jumping = false;
	data->m_jumpTicks = 0;
	data->m_pogoImpulse = 0.0f;
	data->m_pogoVelocity = 0.0f;
	data->m_pogoLength = 0.0f;
	data->m_pogoJointId = b3_nullJointId;

	b3BodyDef bodyDef = b3DefaultBodyDef();
	data->m_groundId = b3CreateBody( g_worldid, &bodyDef );

	// Position is the center of the capsule.
	bodyDef.type = b3_dynamicBody;
	bodyDef.position = pos->curr;
	bodyDef.gravityScale = data->m_gravityScale;
	bodyDef.fixedRotation = true;
	bodyDef.enableSleep = false;
	bodyDef.name = "mover";

	data->m_moverId = b3CreateBody( g_worldid, &bodyDef );

	b3ShapeDef shapeDef = b3DefaultShapeDef();
	shapeDef.density = 200.0f;

	// The mover joint and the pogo joint handle all the movement, surface friction would fight
	// them.
	shapeDef.baseMaterial.friction = 0.0f;
	shapeDef.baseMaterial.restitution = 0.0f;
	shapeDef.baseMaterial.customColor = b3_colorDodgerBlue;
	shapeDef.filter = filter;
	shapeDef.enablePreSolveEvents = false;
	shapeDef.enableSensorEvents = true;

	b3CreateCapsuleShape( data->m_moverId, &shapeDef, &data->m_capsule );

	CreateMoverJoint(data, data->m_groundId );
}