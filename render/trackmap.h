#ifndef _TRACKMAP
#define _TRACKMAP

// A small map of the track at the top left of the picture, seen from above, with the start line and
// the cars on it. Its shapes are worked out here, once for every renderer, and each renderer draws
// them in its own way. It only reads what it is given.

#include "dxstdafx.h"
#include "Track.h"

// A car on the map. The position is in drawing units
struct MapCar
{
	float x, z;
	unsigned colour;		// 0xRRGGBB
};

#define MAP_PLAYER_COLOUR	(0xf2261e)
#define MAP_OPPONENT_COLOUR	(0x4073ff)

// Four corners in order round the shape, in pixels from the top left of the picture, and one colour
struct MapShape
{
	float x[4], y[4];
	unsigned colour;		// 0xRRGGBB
};

#define MAX_MAP_CARS	(8)
#define MAP_POINTS_PER_CURVE	(4)
#define MAX_MAP_POINTS	(MAX_PIECES_PER_TRACK * MAP_POINTS_PER_CURVE)
#define MAX_MAP_SHAPES	(MAX_MAP_POINTS*2 + 1 + MAX_MAP_CARS*2)

// Fills shapes, which has room for MAX_MAP_SHAPES, and returns how many there are. They are in drawing
// order: each goes over the ones before it. The later cars go over the earlier ones too. startPiece is
// the piece that ends at the start line, and width and height are the size of the picture, in pixels
extern long GetTrackMap( const TRACK_PIECE *pieces, long numPieces, long startPiece, const MapCar *cars, long numCars,
						 long width, long height, MapShape *shapes );

// The classic picture's map: the same shapes, as plain triangles
extern HRESULT CreateTrackMapVertexBuffer( IDirect3DDevice9 *pd3dDevice );
extern void FreeTrackMapVertexBuffer( void );
extern void DrawTrackMap( IDirect3DDevice9 *pd3dDevice, const MapCar *cars, long numCars );

#endif	/* _TRACKMAP */
