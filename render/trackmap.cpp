// A small map of the track. See trackmap.h

#include "dxstdafx.h"

#include "trackmap.h"
#include "StuntCarRacer.h"
#include "3D_Engine.h"

#include <math.h>

// These are for a picture of BASE_HEIGHT
#define MAP_SIZE	(100.0f)	// or less, to fit
#define MAP_SMALLEST	(60.0f)
#define MAP_TOP		(54.0f)
#define MAP_MARGIN	(12.0f)
#define CAGE_LEFT	(290.0f)	// the roll cage's outer edge in both pictures, measured from the middle
#define MAP_INSIDE_LEFT	(200.0f)	// the map's left edge when it has to go inside the cage
#define ROAD_HALF_WIDTH	(2.2f)
#define EDGE_WIDTH	(1.2f)

#define MAP_ROAD_COLOUR		(0x000000)
#define MAP_EDGE_COLOUR		(0xffffff)
#define MAP_START_COLOUR	(0xffdd00)

extern int wideScreen;
extern TRACK_PIECE Track[];
extern long NumTrackPieces, StartLinePiece;

// A place in the middle of the road
struct MapPoint
{
	float x, z;
	float side_x, side_z;	// across the road, 1 long where it's straight and more on a bend, so that its edges meet
};


// The middle of the road all the way round, in drawing units. start is the point on the start line.
// Returns how many points there are
static long GetMapPoints( const TRACK_PIECE *pieces, long numPieces, long startPiece, MapPoint *points, long *start )
{
	long count = 0, i;

	*start = 0;
	for (long piece = 0; piece < numPieces; piece++)
	{
		const TRACK_PIECE &p = pieces[piece];
		const long wanted = (p.type & 0x80) ? MAP_POINTS_PER_CURVE : 1;		// where a straight piece begins is enough

		for (i = 0; p.coords && (i < wanted) && (count < MAX_MAP_POINTS); i++)
		{
			const COORD_3D *c = p.coords + 4*((i * p.numSegments) / wanted);	// the left and right edges, then the bottom ones
			points[count].x = (p.x << (LOG_CUBE_SIZE-LOG_PRECISION)) + (c[0].x + c[1].x) / 2.0f;
			points[count].z = (p.z << (LOG_CUBE_SIZE-LOG_PRECISION)) + (c[0].z + c[1].z) / 2.0f;
			count++;
		}
		if (piece == startPiece)
			*start = count;		// the line is at the end of its piece
	}
	if (*start >= count)
		*start = 0;

	for (i = 0; i < count; i++)
	{
		const MapPoint &before = points[(i + count - 1) % count], &after = points[(i + 1) % count];
		float x1 = points[i].x - before.x, z1 = points[i].z - before.z, x2 = after.x - points[i].x, z2 = after.z - points[i].z;
		const float length1 = sqrtf( x1*x1 + z1*z1 ), length2 = sqrtf( x2*x2 + z2*z2 );
		points[i].side_x = points[i].side_z = 0.0f;
		if ((length1 < 1.0f) || (length2 < 1.0f))
			continue;
		x1 /= length1; z1 /= length1; x2 /= length2; z2 /= length2;

		const float bend = 1.0f + x1*x2 + z1*z2;
		if (bend < 0.5f)
			continue;
		points[i].side_x = -(z1 + z2) / bend;
		points[i].side_z = (x1 + x2) / bend;
	}
	return count;
}


static void AddMapShape( MapShape *shapes, long *count, float x1, float y1, float x2, float y2, float x3, float y3, float x4, float y4, unsigned colour )
{
	const MapShape shape = { { x1, x2, x3, x4 }, { y1, y2, y3, y4 }, colour };
	shapes[(*count)++] = shape;
}


static void AddMapSquare( MapShape *shapes, long *count, float x, float y, float half, unsigned colour )
{
	AddMapShape( shapes, count, x - half, y - half, x + half, y - half, x + half, y + half, x - half, y + half, colour );
}


long GetTrackMap( const TRACK_PIECE *pieces, long numPieces, long startPiece, const MapCar *cars, long numCars,
				  long width, long height, MapShape *shapes )
{
	static MapPoint points[MAX_MAP_POINTS];
	long start, i, count = 0;

	const long numPoints = GetMapPoints( pieces, numPieces, startPiece, points, &start );
	if (numPoints < 3)
		return 0;

	// Fit the track into the map's square, in the middle of it
	float left = points[0].x, right = left, back = points[0].z, front = back;
	for (i = 1; i < numPoints; i++)
	{
		if (points[i].x < left) left = points[i].x;
		if (points[i].x > right) right = points[i].x;
		if (points[i].z < back) back = points[i].z;
		if (points[i].z > front) front = points[i].z;
	}
	const float scaleX = static_cast<float>(width) / (wideScreen ? BASE_WIDTH_WIDESCREEN : BASE_WIDTH_STANDARD);
	const float scaleY = static_cast<float>(height) / BASE_HEIGHT;
	// It goes in the corner, between the roll cage and the edge of the picture. A standard picture has no
	// room there, so the map goes inside the cage. The classic cage widens with the picture, and the
	// hi-res one only grows with its height
	const float cage = CAGE_LEFT * ((scaleX > scaleY) ? scaleX : scaleY);
	const float room = width/2.0f - cage - 2*MAP_MARGIN*scaleY;
	const bool corner = (room >= MAP_SMALLEST*scaleY);
	const float size = (corner && (room < MAP_SIZE*scaleY)) ? room : MAP_SIZE*scaleY;
	const float middle = corner ? (width/2.0f - cage) / 2 : width/2.0f - MAP_INSIDE_LEFT*scaleX + size/2;
	const float scale = size / (((right - left) > (front - back)) ? (right - left) : (front - back));
	const float x0 = middle - (left + right)/2*scale;
	const float y0 = MAP_TOP*scaleY + size/2 + (back + front)/2*scale;		// z goes up the picture

	// The road is black, on a wider white one
	const float half = ROAD_HALF_WIDTH * scaleY, edge = EDGE_WIDTH * scaleY;
	for (long pass = 0; pass < 2; pass++)
	{
		const float w = (pass == 0) ? half + edge : half;
		for (i = 0; i < numPoints; i++)
		{
			const MapPoint &a = points[i], &b = points[(i + 1) % numPoints];
			const float ax = x0 + a.x*scale, ay = y0 - a.z*scale, bx = x0 + b.x*scale, by = y0 - b.z*scale;
			AddMapShape( shapes, &count, ax - a.side_x*w, ay + a.side_z*w, bx - b.side_x*w, by + b.side_z*w,
						 bx + b.side_x*w, by - b.side_z*w, ax + a.side_x*w, ay - a.side_z*w,
						 (pass == 0) ? MAP_EDGE_COLOUR : MAP_ROAD_COLOUR );
		}
	}

	// The start line, across the road
	const float lx = x0 + points[start].x*scale, ly = y0 - points[start].z*scale;
	const float across_x = points[start].side_x*half*2.5f, across_y = -points[start].side_z*half*2.5f;
	const float along_x = -points[start].side_z*half*0.7f, along_y = -points[start].side_x*half*0.7f;
	AddMapShape( shapes, &count, lx - across_x - along_x, ly - across_y - along_y, lx + across_x - along_x, ly + across_y - along_y,
				 lx + across_x + along_x, ly + across_y + along_y, lx - across_x + along_x, ly - across_y + along_y, MAP_START_COLOUR );

	for (i = 0; (i < numCars) && (i < MAX_MAP_CARS); i++)
	{
		AddMapSquare( shapes, &count, x0 + cars[i].x*scale, y0 - cars[i].z*scale, half * 2.2f, MAP_EDGE_COLOUR );
		AddMapSquare( shapes, &count, x0 + cars[i].x*scale, y0 - cars[i].z*scale, half * 1.5f, cars[i].colour );
	}
	return count;
}


/*	======================================================================================= */
/*	The classic picture's map																*/
/*	======================================================================================= */

struct MAPVERTEX
{
	FLOAT x, y, z, rhw;
	DWORD color;
};
#define D3DFVF_MAPVERTEX (D3DFVF_XYZRHW|D3DFVF_DIFFUSE)

static IDirect3DVertexBuffer9 *pMapVB = NULL;


HRESULT CreateTrackMapVertexBuffer( IDirect3DDevice9 *pd3dDevice )
{
	if (pMapVB == NULL)
	{
		if( FAILED( pd3dDevice->CreateVertexBuffer( MAX_MAP_SHAPES*6*sizeof(MAPVERTEX),
				D3DUSAGE_WRITEONLY, D3DFVF_MAPVERTEX, D3DPOOL_DEFAULT, &pMapVB, NULL ) ) )
		{
			OutputDebugStringW(L"ERROR: Failed to create track map vertex buffer\n");
			return E_FAIL;
		}
	}
	return S_OK;
}


void FreeTrackMapVertexBuffer( void )
{
	if (pMapVB) pMapVB->Release(), pMapVB = NULL;
}


void DrawTrackMap( IDirect3DDevice9 *pd3dDevice, const MapCar *cars, long numCars )
{
	static MapShape shapes[MAX_MAP_SHAPES];
	static const int order[6] = { 0, 1, 2, 0, 2, 3 };		// two triangles
	MAPVERTEX *pVertices;
	long width, height;

	GetScreenDimensions( &width, &height );
	const long count = GetTrackMap( Track, NumTrackPieces, StartLinePiece, cars, numCars, width, height, shapes );
	if ((count == 0) || (pMapVB == NULL) || FAILED( pMapVB->Lock( 0, 0, (void**)&pVertices, 0 ) ))
		return;
	for (long i = 0; i < count; i++)
	{
		const unsigned rgb = shapes[i].colour;
		const DWORD colour = D3DCOLOR_XRGB( (rgb >> 16) & 0xff, (rgb >> 8) & 0xff, rgb & 0xff );
		for (long k = 0; k < 6; k++)
		{
			const MAPVERTEX vertex = { shapes[i].x[order[k]], shapes[i].y[order[k]], 0.5f, 1.0f, colour };
			*pVertices++ = vertex;
		}
	}
	pMapVB->Unlock();

	pd3dDevice->SetRenderState( D3DRS_ZENABLE, FALSE );
	pd3dDevice->SetRenderState( D3DRS_CULLMODE, D3DCULL_NONE );
	pd3dDevice->SetTextureStageState( 0, D3DTSS_COLOROP, D3DTOP_DISABLE );
	pd3dDevice->SetStreamSource( 0, pMapVB, 0, sizeof(MAPVERTEX) );
	pd3dDevice->SetFVF( D3DFVF_MAPVERTEX );
	pd3dDevice->DrawPrimitive( D3DPT_TRIANGLELIST, 0, count*2 );
	pd3dDevice->SetRenderState( D3DRS_CULLMODE, D3DCULL_CCW );
	pd3dDevice->SetRenderState( D3DRS_ZENABLE, TRUE );
}
