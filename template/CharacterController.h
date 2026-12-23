#ifndef CHARACTERCONTROLLER_H
#define CHARACTERCONTROLLER_H

#include "Object.h"

#include <stdint.h>

#include <box3d/box3d.h>


typedef struct DynamicMoverCastResult
{
	b3Pos point;
	b3Vec3 normal;
	b3BodyId bodyId;
	uint64_t userMaterialId;
	float fraction;
	bool hit;
} DynamicMoverCastResult;

typedef struct DynamicMoverProbe
{
	b3Pos origin;
	b3Vec3 translation;
	float fraction;
	bool hit;
} DynamicMoverProbe;

enum {
    m_skirtCount = 8,
    m_probeCapacity = m_skirtCount + 1
};

typedef struct {

    float m_jumpSpeed;
    float m_maxSpeed;
    float m_minSpeed;
    float m_stopSpeed;
    float m_accelerate;

    // Fraction of the ground acceleration available in the air.
    float m_airSteer;

    // Ground friction in units of 1/time.
    float m_friction;

    // A character usually wants to fall faster than the rest of the world.
    float m_gravityScale;

    // Force budget the mover joint has for reaching the target velocity. The air value
    // is small so the character keeps its momentum while jumping.
    float m_maxGroundForce;
    float m_maxAirForce;

    float m_pogoRestLength;
    float m_pogoHertz;
    float m_pogoDampingRatio;

    // Pogo force limits as a multiple of the mover weight.
    float m_pogoCompressionScale;
    float m_pogoTensionScale;

    // Casts an octagon skirt of rays around the capsule when the central ray misses or
    // lands on a surface too steep to walk, so the mover can stand on a ledge or a thin
    // rail, or step off the foot of a steep slope.
    bool m_enableSkirtPogo;

    // Used for the pogo to detect moving platforms.
    uint64_t m_platformMaterialId;

    // Surfaces steeper than this are not ground.
    float m_minGroundNormalY;

    b3Capsule m_capsule;
    b3Filter m_filter;

    b3WorldId m_worldId;
    b3BodyId m_groundId;
    b3BodyId m_moverId;
    b3BodyId m_surfaceBodyId;
    b3JointId m_moverJointId;
    b3JointId m_pogoJointId;

    DynamicMoverCastResult m_castResult;

    b3Vec3 m_velocity;
    float m_timeSliding;
    float m_slideDuration;
    bool m_onGround;
    bool m_walkable;
    bool m_jumping;
    int m_jumpTicks;

    // Pogo joint state, carried across the joint being recreated each update.
    float m_pogoImpulse;
    float m_pogoVelocity;
    float m_pogoLength;

    // Pogo ray cast results for drawing.
    DynamicMoverProbe m_probes[m_probeCapacity];
    int m_probeCount;
    int m_selectedProbe;
    bool afternoclip;
    b3Filter saved_filter;

} CharacterData;



void character_update(Object* obj, CharacterData* data, EventPtr* eventptr, Position* pos, Rotater* rot);

void character_create(Object* object, CharacterData* data, Position* pos, Object* camera);







#endif // CHARACTERCONTROLLER_H