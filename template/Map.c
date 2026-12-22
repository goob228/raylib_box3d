#include "Map.h"

#include <rlgl.h>

#include "G_local.h"
#include "Zone.h"
#include "Camera.h"
#include "SysCvar.h"

extern Object camera; // TODO HACK

#define DotProduct(x,y)					((x)[0]*(y)[0]+(x)[1]*(y)[1]+(x)[2]*(y)[2])

//===============
//Mod_PointInLeaf
//===============

static mleaf_t *Mod_PointInLeaf (float p[3])
{
	mnode_t		*node;
	float		d;
	mplane_t	*plane;

	if (!g_mapModel.data_nodes)
		TraceLog(LOG_ERROR, "Prefabs.c: Mod_PointInLeaf: bad model");

	node = g_mapModel.data_nodes;
	while (1)
	{
		if (node->combinedsupercontents < 0)
			return (mleaf_t *)node;
		plane = node->plane;
		d = DotProduct(p,plane->normal) - plane->dist;
		if (d > 0)
			node = node->children[0];
		else
			node = node->children[1];
	}

	return NULL;	// never reached
}


typedef uint8_t byte;


//===================
//Mod_DecompressVis
//===================


static byte* mod_decompressed = NULL;
static int mod_decompressed_capacity = 0;

#define VIS_ALIGN			16						// vis buffer size alignment (in bytes)
#define VIS_ALIGN_MASK		(VIS_ALIGN - 1)			// alignment - 1, to simplify alignment code


static byte *Mod_DecompressVis (byte *in)
{
	int		c;
	byte	*out;
	byte	*outend;
	int		row;

	row = (g_mapModel.num_leafs+7)>>3;
	if (mod_decompressed == NULL || row > mod_decompressed_capacity)
	{
		mod_decompressed_capacity = row;
		mod_decompressed = (byte *)Z_Realloc(mod_decompressed, mod_decompressed_capacity);
		if (!mod_decompressed)
			TraceLog(LOG_ERROR, "Mod_DecompressVis: realloc() failed on %d bytes", mod_decompressed_capacity);
	}
	out = mod_decompressed;
	outend = mod_decompressed + row;

	if (!in)
	{	// no vis info, so make all visible
		while (row)
		{
			*out++ = 0xff;
			row--;
		}
		return mod_decompressed;
	}

	do
	{
		if (*in)
		{
			*out++ = *in++;
			continue;
		}

		c = in[1];
		in += 2;
		while (c)
		{
			if (out == outend)
			{
				if(!g_mapModel.viswarn) {
					g_mapModel.viswarn = true;
					TraceLog(LOG_WARNING, "Mod_DecompressVis: output overrun on model \"%s\"\n", g_mapModel.name);
				}
				return mod_decompressed;
			}
			*out++ = 0;
			c--;
		}
	} while (out - mod_decompressed < row);

	return mod_decompressed;
}


typedef struct {
	int offset;
	int count;
} offset_count;

typedef struct {
	offset_count* ofc;
	int count;
	int size;
} mesh_chain;

mesh_chain* g_chain;

typedef struct {
	unsigned short* indices;
	int trianglecount;
} mutable_indices;

mutable_indices* g_triangle;

static void drawMyMesh(Mesh mesh, Material mat, Matrix transform, int firstTri, int triCount)
{

    if (triCount == 0) return;

    rlEnableShader(mat.shader.id);

    if (mat.shader.locs[SHADER_LOC_COLOR_DIFFUSE] != -1)
    {
        float values[4] = {
            (float)mat.maps[MATERIAL_MAP_DIFFUSE].color.r/255.0f,
            (float)mat.maps[MATERIAL_MAP_DIFFUSE].color.g/255.0f,
            (float)mat.maps[MATERIAL_MAP_DIFFUSE].color.b/255.0f,
            (float)mat.maps[MATERIAL_MAP_DIFFUSE].color.a/255.0f
        };

        rlSetUniform(mat.shader.locs[SHADER_LOC_COLOR_DIFFUSE], values, SHADER_UNIFORM_VEC4, 1);
    }


    // Get a copy of current matrices to work with,
    // in case stereo render is required, and they need to be modified
    // NOTE: At this point the modelview matrix contains the view matrix (camera)
    // That's because BeginMode3D() sets it and there is no model-drawing function
    // that modifies it, all use rlPushMatrix() and rlPopMatrix()
    Matrix matModel = MatrixIdentity();
    Matrix matView = rlGetMatrixModelview();
    Matrix matModelView = MatrixIdentity();
    Matrix matProjection = rlGetMatrixProjection();

    // Upload view and projection matrices (if locations available)
    if (mat.shader.locs[SHADER_LOC_MATRIX_VIEW] != -1) rlSetUniformMatrix(mat.shader.locs[SHADER_LOC_MATRIX_VIEW], matView);
    if (mat.shader.locs[SHADER_LOC_MATRIX_PROJECTION] != -1) rlSetUniformMatrix(mat.shader.locs[SHADER_LOC_MATRIX_PROJECTION], matProjection);

    // Accumulate several model transformations:
    //    transform: model transformation provided (includes DrawModel() params combined with model.transform)
    //    rlGetMatrixTransform(): rlgl internal transform matrix due to push/pop matrix stack
    matModel = MatrixMultiply(transform, rlGetMatrixTransform());

    // Model transformation matrix is sent to shader uniform location: SHADER_LOC_MATRIX_MODEL
    if (mat.shader.locs[SHADER_LOC_MATRIX_MODEL] != -1) rlSetUniformMatrix(mat.shader.locs[SHADER_LOC_MATRIX_MODEL], matModel);

    // Get model-view matrix
    matModelView = MatrixMultiply(matModel, matView);

    // Upload model normal matrix (if locations available)
    if (mat.shader.locs[SHADER_LOC_MATRIX_NORMAL] != -1) rlSetUniformMatrix(mat.shader.locs[SHADER_LOC_MATRIX_NORMAL], MatrixTranspose(MatrixInvert(matModel)));
    //-----------------------------------------------------

    // Bind active texture maps (if available)
    for (int i = 0; i < 12; i++)
    {
        if (mat.maps[i].texture.id > 0)
        {
            // Select current shader texture slot
            rlActiveTextureSlot(i);

            // Enable texture for active slot
            if ((i == MATERIAL_MAP_IRRADIANCE) ||
                (i == MATERIAL_MAP_PREFILTER) ||
                (i == MATERIAL_MAP_CUBEMAP)) rlEnableTextureCubemap(mat.maps[i].texture.id);
            else rlEnableTexture(mat.maps[i].texture.id);

            rlSetUniform(mat.shader.locs[SHADER_LOC_MAP_DIFFUSE + i], &i, SHADER_UNIFORM_INT, 1);
        }
    }

    rlEnableVertexArray(mesh.vaoId);

    int eyeCount = 1;
    if (rlIsStereoRenderEnabled()) eyeCount = 2;

    for (int eye = 0; eye < eyeCount; eye++)
    {
        // Calculate model-view-projection matrix (MVP)
        Matrix matModelViewProjection = MatrixIdentity();
        if (eyeCount == 1) matModelViewProjection = MatrixMultiply(matModelView, matProjection);
        else
        {
            // Setup current eye viewport (half screen width)
            rlViewport(eye*rlGetFramebufferWidth()/2, 0, rlGetFramebufferWidth()/2, rlGetFramebufferHeight());
            matModelViewProjection = MatrixMultiply(MatrixMultiply(matModelView, rlGetMatrixViewOffsetStereo(eye)), rlGetMatrixProjectionStereo(eye));
        }

        // Send combined model-view-projection matrix to shader
        rlSetUniformMatrix(mat.shader.locs[SHADER_LOC_MATRIX_MVP], matModelViewProjection);

        // Draw mesh
        if (mesh.indices != NULL && g_triangle != NULL)  {
			rlUpdateVertexBufferElements(mesh.vboId[RL_DEFAULT_SHADER_ATTRIB_LOCATION_INDICES], g_triangle->indices, g_triangle->trianglecount*3*sizeof(unsigned short), 0);
			rlDrawVertexArrayElements(0, g_triangle->trianglecount*3, 0);
			rlCheckErrors();
		}
        else rlDrawVertexArray(0, mesh.vertexCount);
    }

    // Unbind all bound texture maps
    for (int i = 0; i < 12; i++)
    {
        if (mat.maps[i].texture.id > 0)
        {
            // Select current shader texture slot
            rlActiveTextureSlot(i);

            // Disable texture for active slot
            if ((i == MATERIAL_MAP_IRRADIANCE) ||
                (i == MATERIAL_MAP_PREFILTER) ||
                (i == MATERIAL_MAP_CUBEMAP)) rlDisableTextureCubemap();
            else rlDisableTexture();
        }
    }

    // Disable all possible vertex array objects (or VBOs)
    rlDisableVertexArray();
    rlDisableVertexBuffer();
    rlDisableVertexBufferElement();

    // Disable shader program
    rlDisableShader();

    // Restore rlgl internal modelview and projection matrices
    rlSetMatrixModelview(matView);
    rlSetMatrixProjection(matProjection);
}

static void drawMyMap(Model mod, Matrix transform, mutable_indices* m_triangles)
{
	//MATERIAL_MAP_METALNESS

    rlEnableShader(lightmap_shader.id);


    // Get a copy of current matrices to work with,
    // in case stereo render is required, and they need to be modified
    // NOTE: At this point the modelview matrix contains the view matrix (camera)
    // That's because BeginMode3D() sets it and there is no model-drawing function
    // that modifies it, all use rlPushMatrix() and rlPopMatrix()
    Matrix matModel = MatrixIdentity();
    Matrix matView = rlGetMatrixModelview();
    Matrix matModelView = MatrixIdentity();
    Matrix matProjection = rlGetMatrixProjection();

    // Upload view and projection matrices (if locations available)
    if (lightmap_shader.locs[SHADER_LOC_MATRIX_VIEW] != -1) rlSetUniformMatrix(lightmap_shader.locs[SHADER_LOC_MATRIX_VIEW], matView);
    if (lightmap_shader.locs[SHADER_LOC_MATRIX_PROJECTION] != -1) rlSetUniformMatrix(lightmap_shader.locs[SHADER_LOC_MATRIX_PROJECTION], matProjection);

    // Accumulate several model transformations:
    //    transform: model transformation provided (includes DrawModel() params combined with model.transform)
    //    rlGetMatrixTransform(): rlgl internal transform matrix due to push/pop matrix stack
    matModel = MatrixMultiply(transform, rlGetMatrixTransform());

    // Model transformation matrix is sent to shader uniform location: SHADER_LOC_MATRIX_MODEL
    if (lightmap_shader.locs[SHADER_LOC_MATRIX_MODEL] != -1) rlSetUniformMatrix(lightmap_shader.locs[SHADER_LOC_MATRIX_MODEL], matModel);

    // Get model-view matrix
    matModelView = MatrixMultiply(matModel, matView);

    // Upload model normal matrix (if locations available)
    if (lightmap_shader.locs[SHADER_LOC_MATRIX_NORMAL] != -1) rlSetUniformMatrix(lightmap_shader.locs[SHADER_LOC_MATRIX_NORMAL], MatrixTranspose(MatrixInvert(matModel)));
    //-----------------------------------------------------




	int lightmapbinded = 0;

	Material mat;
	Mesh mesh;
	int meshId;

	for (int meshi = 0; meshi < mod.meshCount; meshi++)
    {
        mat = mod.materials[mod.meshMaterial[meshi]];
        mesh = mod.meshes[meshi];
        meshId = meshi;

		if (mat.shader.id != lightmap_shader.id) continue;

		g_triangle = m_triangles + meshi;

		// Bind active texture maps (if available)
		for (int i = 0; i < 12; i++)
		{

			if (mat.maps[i].texture.id > 0)
			{
				// Select current shader texture slot
				rlActiveTextureSlot(i);

				// Enable texture for active slot
				if ((i == MATERIAL_MAP_IRRADIANCE) ||
					(i == MATERIAL_MAP_PREFILTER) ||
					(i == MATERIAL_MAP_CUBEMAP)) rlEnableTextureCubemap(mat.maps[i].texture.id);
				else rlEnableTexture(mat.maps[i].texture.id);

				rlSetUniform(mat.shader.locs[SHADER_LOC_MAP_DIFFUSE + i], &i, SHADER_UNIFORM_INT, 1);
			}
		}

	
		rlEnableVertexArray(mesh.vaoId);

		int eyeCount = 1;
		if (rlIsStereoRenderEnabled()) eyeCount = 2;

		for (int eye = 0; eye < eyeCount; eye++)
		{
			// Calculate model-view-projection matrix (MVP)
			Matrix matModelViewProjection = MatrixIdentity();
			if (eyeCount == 1) matModelViewProjection = MatrixMultiply(matModelView, matProjection);
			else
			{
				// Setup current eye viewport (half screen width)
				rlViewport(eye*rlGetFramebufferWidth()/2, 0, rlGetFramebufferWidth()/2, rlGetFramebufferHeight());
				matModelViewProjection = MatrixMultiply(MatrixMultiply(matModelView, rlGetMatrixViewOffsetStereo(eye)), rlGetMatrixProjectionStereo(eye));
			}

			// Send combined model-view-projection matrix to shader
			rlSetUniformMatrix(mat.shader.locs[SHADER_LOC_MATRIX_MVP], matModelViewProjection);

			// Draw mesh
			if (mesh.indices != NULL && g_triangle != NULL)  {
				rlUpdateVertexBufferElements(mesh.vboId[RL_DEFAULT_SHADER_ATTRIB_LOCATION_INDICES], g_triangle->indices, g_triangle->trianglecount*3*sizeof(unsigned short), 0);
				rlDrawVertexArrayElements(0, g_triangle->trianglecount*3, 0);
				rlCheckErrors();
			}
			else rlDrawVertexArray(0, mesh.vertexCount);
		}

		// Unbind all bound texture maps
		for (int i = 0; i < 12; i++)
		{
			if (i == MATERIAL_MAP_METALNESS) {
			}
			if (mat.maps[i].texture.id > 0)
			{
				// Select current shader texture slot
				rlActiveTextureSlot(i);

				// Disable texture for active slot
				if ((i == MATERIAL_MAP_IRRADIANCE) ||
					(i == MATERIAL_MAP_PREFILTER) ||
					(i == MATERIAL_MAP_CUBEMAP)) rlDisableTextureCubemap();
				else rlDisableTexture();
			}
		}
		

		

		// Disable all possible vertex array objects (or VBOs)
		rlDisableVertexArray();
		rlDisableVertexBuffer();
		rlDisableVertexBufferElement();

		
	}
	// Disable shader program
    rlDisableShader();

	//rlActiveTextureSlot(MATERIAL_MAP_METALNESS);
	//rlDisableTexture();

    // Restore rlgl internal modelview and projection matrices
    rlSetMatrixModelview(matView);
    rlSetMatrixProjection(matProjection);
    
}

static int compareOffsets(const void* a, const void* b) {
	int offa = ((offset_count*)a)->offset;
	int offb = ((offset_count*)b)->offset;
	return (offa - offb);
}

/* math */
typedef float	vec_t;
typedef vec_t	vec3_t[3];

//
// view origin
//
static vec3_t	vup;
static vec3_t	vpn;
static vec3_t	vright;
static vec3_t	r_origin;

static mplane_t	frustum[4];


//==============================================================================
//
// SETUP FRAME
//
//==============================================================================

static int SignbitsForPlane (mplane_t *out)
{
	int	bits, j;

	// for fast box on planeside test

	bits = 0;
	for (j=0 ; j<3 ; j++)
	{
		if (out->normal[j] < 0)
			bits |= 1<<j;
	}
	return bits;
}

/*
===============
TurnVector -- johnfitz

turn forward towards side on the plane defined by forward and side
if angle = 90, the result will be equal to side
assumes side and forward are perpendicular, and normalized
to turn away from side, use a negative angle
===============
*/
static void TurnVector (vec3_t out, const vec3_t forward, const vec3_t side, float angle)
{
	float scale_forward, scale_side;

	scale_forward = cos( DEG2RAD * angle );
	scale_side = sin( DEG2RAD * angle );

	out[0] = scale_forward*forward[0] + scale_side*side[0];
	out[1] = scale_forward*forward[1] + scale_side*side[1];
	out[2] = scale_forward*forward[2] + scale_side*side[2];
}

/*
===============
R_SetFrustum -- johnfitz -- rewritten
===============
*/
static void R_SetFrustum (float fovx, float fovy)
{
	int		i;



	TurnVector(frustum[0].normal, vpn, vright, fovx/2 - 90); //left plane
	TurnVector(frustum[1].normal, vpn, vright, 90 - fovx/2); //right plane
	TurnVector(frustum[2].normal, vpn, vup, 90 - fovy/2); //bottom plane
	TurnVector(frustum[3].normal, vpn, vup, fovy/2 - 90); //top plane

	for (i=0 ; i<4 ; i++)
	{
		frustum[i].type = PLANE_ANYZ;
		frustum[i].dist = DotProduct (r_origin, frustum[i].normal); //FIXME: shouldn't this always be zero?
		frustum[i].signbits = SignbitsForPlane (&frustum[i]);
	}
}

/*
================
R_BackFaceCull -- johnfitz -- returns true if the surface is facing away from vieworg
================
*/
static bool R_BackFaceCull (msurface_t *surf)
{
	double dot;

	if (surf->planetype < 3)
		dot = r_origin[surf->planetype] - surf->planedist;
	else
		dot = DotProduct (r_origin, surf->planenorm) - surf->planedist;

	if ((dot < 0) ^ !!(surf->flags & SURF_PLANEBACK))
		return true;

	return false;
}

/*
=================
R_CullBox -- johnfitz -- replaced with new function from lordhavoc

Returns true if the box is completely outside the frustum
=================
*/
static bool R_CullBox (float emins[3], float  emaxs[3])
{
	int i;
	mplane_t *p;
	byte signbits;
	float vec[3];

	for (i = 0;i < 4;i++)
	{
		p = frustum + i;
		signbits = p->signbits;
		vec[0] = ((signbits & 1) ? emins : emaxs)[0];
		vec[1] = ((signbits & 2) ? emins : emaxs)[1];
		vec[2] = ((signbits & 4) ? emins : emaxs)[2];
		if (p->normal[0]*vec[0] + p->normal[1]*vec[1] + p->normal[2]*vec[2] < p->dist)
			return true;
	}
	return false;
}

static mleaf_t		*r_viewleaf, *r_oldviewleaf;

static int r_visframecount = 0;


static Vector3 b3Vec3ToVector3(b3Vec3 vec)
{
    return (Vector3){vec.x, vec.y, vec.z};
}

void map_draw2(Drawable* drawable)
{
	//DrawModel(getModelResource(&self->modelres),(Vector3){0.0f, 0.0f, 0.0f}, 1.0f, WHITE);
	if (drawable->modelres.name[0] != '\\') {
		DrawModel(getModelResource(&drawable->modelres),(Vector3){0.0f, 0.0f, 0.0f}, 1.0f, WHITE);
		return;
	}
	
	Model mod = getModelResource(&drawable->modelres);
	//DrawModel(getModelResource(&self->modelres),(Vector3){0.0f, 0.0f, 0.0f}, 1.0f, WHITE);
	
	int beforeMark = Hunk_LowMark();
	vec3_t cameraP = {0};
	CameraData* camdata = (CameraData*)camera.data;
	cameraP[0] = -camdata->cam.position.x * INV_MULTI;
	cameraP[1] = camdata->cam.position.z * INV_MULTI;
	cameraP[2] = camdata->cam.position.y * INV_MULTI;
	r_oldviewleaf = r_viewleaf;
	r_viewleaf = Mod_PointInLeaf(cameraP);
	
	

	float r_fovx = camdata->cam.fovy * (float)cv_width.dvaluei / (float)cv_height.dvaluei;
	float r_fovy = camdata->cam.fovy;

	r_origin[0] = cameraP[0];
	r_origin[1] = cameraP[1];
	r_origin[2] = cameraP[2];

	Vector3 fwd = Vector3Normalize(b3Vec3ToVector3(camdata->getForward(&camera)));
	Vector3 up = Vector3Normalize(camdata->cam.up);
	Vector3 right = Vector3Normalize(b3Vec3ToVector3(camdata->getRight(&camera)));
	vpn[0] = -fwd.x;
	vpn[1] = fwd.z;
	vpn[2] = fwd.y;

	vup[0] = -up.x;
	vup[1] = up.z;
	vup[2] = up.y;

	vright[0] = -right.x;
	vright[1] = right.z;
	vright[2] = right.y;
	
	
	R_SetFrustum (r_fovx, r_fovy); //johnfitz -- use r_fov* vars
	

	byte* frame_pvs = NULL;

	if (r_oldviewleaf == r_viewleaf) {
		frame_pvs = mod_decompressed;
	} else if (r_viewleaf->clusterindex >= 0 && g_mapModel.data_compressedpvs) {
		frame_pvs = Mod_DecompressVis(g_mapModel.data_compressedpvs + r_viewleaf->clusterindex);
	} else {
		frame_pvs = Mod_DecompressVis(NULL);
	}

	
	

	r_visframecount++;

	mutable_indices* m_triangles = (mutable_indices*)Hunk_Alloc(mod.meshCount*sizeof(mutable_indices));

	for (int meshi = 0; meshi < mod.meshCount; meshi++) {
		m_triangles[meshi].trianglecount = 0;
		m_triangles[meshi].indices = (unsigned short*)Hunk_Alloc(mod.meshes[meshi].triangleCount * 3 * sizeof(unsigned short));

	}

	mutable_indices* triangle;
	msurface_t* surface;
	msurface_t** mark;
	mleaf_t* leaf;
	Mesh* curr_mesh;
	int i = 0;
	int* leafsurfid = NULL;
	int lid;
	for (lid = 0, leaf = &(g_mapModel.data_leafs[1]); lid < g_mapModel.num_leafs; lid++, leaf++) {
		if (frame_pvs[lid>>3] & (1<<(lid&7))) {
			if (R_CullBox(leaf->mins, leaf->maxs) || leaf->contents == CONTENTS_SKY)
				continue;
			
			for (i = 0, mark = leaf->firstleafsurface; i < leaf->numleafsurfaces; i++, mark++) {

				surface = *mark;
				if (surface->visframe != r_visframecount && surface->issubmodel_0) {
					surface->visframe = r_visframecount;
					
					if (!R_BackFaceCull (surface)) {
						triangle = m_triangles + surface->tex_idx;
						curr_mesh = mod.meshes + surface->tex_idx;
						memcpy(triangle->indices + (triangle->trianglecount * 3), curr_mesh->indices + (surface->num_firsttriangle * 3), surface->num_triangles * 3 * sizeof(unsigned short));
						
						triangle->trianglecount += surface->num_triangles;
					}
					
				}
			}
		}
		
	}




	
	Material drawingMaterial;
	Mesh* drawingMesh;
	Matrix drawingTransform;
	int meshId;

	for (int meshi = 0; meshi < mod.meshCount; meshi++)
    {
        drawingMaterial = mod.materials[mod.meshMaterial[meshi]];
        drawingMesh = mod.meshes + meshi;
        drawingTransform = mod.transform;
        meshId = meshi;
        //DrawMesh(mesh, mat, transform);

		if (drawingMaterial.shader.id == lightmap_shader.id) continue;

		if (drawingMaterial.shader.id == skybox_shader.id) {
			DrawMesh(*drawingMesh, drawingMaterial, drawingTransform);
			continue;
		}

		g_triangle = m_triangles + meshi;

        if (g_triangle->trianglecount == 0) continue;

		drawMyMesh(*drawingMesh, drawingMaterial, drawingTransform, 1, 1);
        
    }
	
	drawMyMap(mod, mod.transform, m_triangles);


	Hunk_FreeToLowMark(beforeMark);

}
