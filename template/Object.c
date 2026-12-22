#include "Object.h"

#include <box3d/math_functions.h>


#include "Resource.h"
#include "G_local.h"



void ob_updateMatrix(Drawable* drawable, Position* pos, Rotater* rot)
{
	
	b3Pos lerped = b3LerpPosition(pos->prev, pos->curr, (float)alphaBlend);
	Quaternion lerpedRot = QuaternionNlerp(
		(Quaternion){rot->prev.v.x,rot->prev.v.y,rot->prev.v.z,rot->prev.s },
		(Quaternion){rot->curr.v.x,rot->curr.v.y,rot->curr.v.z,rot->curr.s },
		(float)alphaBlend	);
	drawable->pos.x = lerped.x;
	drawable->pos.y = lerped.y;
	drawable->pos.z = lerped.z;

	drawable->rot = lerpedRot;

	drawable->transform = MatrixMultiply(MatrixMultiply(MatrixScale(drawable->scale.x, drawable->scale.y, drawable->scale.z), QuaternionToMatrix(drawable->rot)), MatrixTranslate(drawable->pos.x, drawable->pos.y, drawable->pos.z));

}



void ob_draw(struct Object* self)
{	
	Model md = getModelResource(&(self->modelres));
	md.transform = self->transform;
	if (self->texres.id)
		md.materials[0].maps[MATERIAL_MAP_ALBEDO].texture = getTextureResource(&(self->texres));

	
	DrawModel(md, (Vector3){0.0f, 0.0f, 0.0f}, 1.0f, WHITE);
}



void ob_setParent(struct Object* self, struct Object* obj)
{
	self->parent = obj;
}