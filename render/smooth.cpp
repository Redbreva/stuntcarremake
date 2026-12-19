// Draws the cars and camera part way between physics steps. See smooth.h

#include "smooth.h"
#include "3D_Engine.h"	// PI

#include <math.h>

// Larger changes than these in one step are not driving, e.g. being put back on the track.
// Speed alone can't tell: a Super League car with boost goes over 800 drawing units a step, and an
// opponent can drop back onto the track at 4000, while the car can be put back as little as 1020
// away. But speed changes a little at a time, so a step is only cut if it is longer than
// CUT_DISTANCE and also differs from the step before it by as much (a fast fall, bFastFalls,
// reaches 760 a step, but builds up to it, so it isn't cut either)
#define CUT_DISTANCE	(732.0)				// drawing units
#define CUT_ANGLE		(D3DX_PI / 3.0)

static SmoothScene earlier, previous, latest;
static long stepsStored = 0;		// 0 to 3
static bool cutCar = false, cutOpponent = false, cutCamera = false;


// Difference between two angles, the short way round
static double AngleChange( double from, double to )
{
	return remainder( to - from, 2.0 * D3DX_PI );
}


// before: where the object was a step before from, or NULL if that isn't known
static bool IsCut( const SmoothObject *before, const SmoothObject &from, const SmoothObject &to )
{
	double dx = to.x - from.x, dy = to.y - from.y, dz = to.z - from.z;

	// The change from the step before (from standing still, if it isn't known)
	double cx = dx, cy = dy, cz = dz;
	if (before)
	{
		cx -= from.x - before->x;
		cy -= from.y - before->y;
		cz -= from.z - before->z;
	}

	return ((dx*dx + dy*dy + dz*dz > CUT_DISTANCE*CUT_DISTANCE) &&
			(cx*cx + cy*cy + cz*cz > CUT_DISTANCE*CUT_DISTANCE)) ||
		   (fabs( AngleChange( from.x_angle, to.x_angle ) ) > CUT_ANGLE) ||
		   (fabs( AngleChange( from.y_angle, to.y_angle ) ) > CUT_ANGLE) ||
		   (fabs( AngleChange( from.z_angle, to.z_angle ) ) > CUT_ANGLE);
}


// amount is 0 at the previous step and 1 at the latest one
static SmoothObject Between( const SmoothObject &from, const SmoothObject &to, double amount )
{
	SmoothObject result;

	// Worked out from the latest step, so that an amount of 1 gives exactly that
	double back = 1.0 - amount;
	result.x = to.x - (to.x - from.x) * back;
	result.y = to.y - (to.y - from.y) * back;
	result.z = to.z - (to.z - from.z) * back;
	result.x_angle = to.x_angle - AngleChange( from.x_angle, to.x_angle ) * back;
	result.y_angle = to.y_angle - AngleChange( from.y_angle, to.y_angle ) * back;
	result.z_angle = to.z_angle - AngleChange( from.z_angle, to.z_angle ) * back;
	return result;
}


void SmoothReset( void )
{
	stepsStored = 0;
}


void SmoothStep( const SmoothScene *scene, bool cut )
{
	earlier = previous;
	previous = latest;
	latest = *scene;
	if (stepsStored < 3)
		++stepsStored;

	bool before = (stepsStored == 3);
	cutCar = cut || IsCut( before ? &earlier.player : NULL, previous.player, latest.player );
	cutOpponent = IsCut( before ? &earlier.opponent : NULL, previous.opponent, latest.opponent );
	cutCamera = latest.lookAt ? cutOpponent : cutCar;	// the preview's camera follows the opponent
}


bool SmoothGetScene( SmoothScene *scene, double amount )
{
	if (stepsStored < 2)
		return false;

	if (amount > 1.0)
		amount = 1.0;	// no new step yet, so stay where we are

	double carAmount = cutCar ? 1.0 : amount;
	double opponentAmount = cutOpponent ? 1.0 : amount;
	double cameraAmount = cutCamera ? 1.0 : amount;

	scene->camera = Between( previous.camera, latest.camera, cameraAmount );
	scene->lookAt = latest.lookAt;
	scene->target_x = latest.target_x - (latest.target_x - previous.target_x) * (1.0 - cameraAmount);
	scene->target_y = latest.target_y - (latest.target_y - previous.target_y) * (1.0 - cameraAmount);
	scene->target_z = latest.target_z - (latest.target_z - previous.target_z) * (1.0 - cameraAmount);
	scene->player = Between( previous.player, latest.player, carAmount );
	scene->opponent = Between( previous.opponent, latest.opponent, opponentAmount );

	// The shadow isn't drawn over gaps in the road, so it may be missing from either step
	scene->numShadowVertices = latest.numShadowVertices;
	if (!cutOpponent && (previous.numShadowVertices != latest.numShadowVertices))
		scene->numShadowVertices = 0;

	float back = static_cast<float>(1.0 - opponentAmount);
	for (long i = 0; i < scene->numShadowVertices; i++)
	{
		const D3DXVECTOR3 &from = previous.shadow[i], &to = latest.shadow[i];
		scene->shadow[i] = D3DXVECTOR3( to.x - (to.x - from.x) * back,
										to.y - (to.y - from.y) * back,
										to.z - (to.z - from.z) * back );
	}
	return true;
}


// Same steps as the view matrix in OnFrameMove
void SmoothViewMatrix( D3DXMATRIX *pOut, const SmoothScene *scene )
{
	D3DXMATRIX matRot, matTemp, matTrans;
	const SmoothObject *camera = &scene->camera;

	if (scene->lookAt)
	{
		D3DXVECTOR3 eye( static_cast<float>(camera->x), static_cast<float>(camera->y), static_cast<float>(camera->z) );
		D3DXVECTOR3 target( static_cast<float>(scene->target_x), static_cast<float>(scene->target_y), static_cast<float>(scene->target_z) );
		D3DXVECTOR3 up( 0.0f, 1.0f, 0.0f );
		D3DXMatrixLookAtLH( pOut, &eye, &target, &up );
		return;
	}

	float xa = static_cast<float>(-camera->x_angle);
	float ya = static_cast<float>(-camera->y_angle);
	float za = static_cast<float>(-camera->z_angle);

	D3DXMatrixTranslation( &matTrans, static_cast<float>(-camera->x), static_cast<float>(-camera->y), static_cast<float>(-camera->z) );
	D3DXMatrixIdentity( &matRot );
#ifdef linux
	D3DXMatrixRotationY( &matTemp, ya + D3DX_PI );
	D3DXMatrixMultiply( &matRot, &matRot, &matTemp );
	D3DXMatrixRotationX( &matTemp, -xa );
	D3DXMatrixMultiply( &matRot, &matRot, &matTemp );
	D3DXMatrixRotationZ( &matTemp, -za );
	D3DXMatrixMultiply( &matRot, &matRot, &matTemp );
#else
	D3DXMatrixRotationY( &matTemp, ya );
	D3DXMatrixMultiply( &matRot, &matRot, &matTemp );
	D3DXMatrixRotationX( &matTemp, xa );
	D3DXMatrixMultiply( &matRot, &matRot, &matTemp );
	D3DXMatrixRotationZ( &matTemp, za );
	D3DXMatrixMultiply( &matRot, &matRot, &matTemp );
#endif
	D3DXMatrixMultiply( pOut, &matTrans, &matRot );
#ifdef linux
	D3DXMatrixScaling( &matTrans, +1, -1, +1 );
	D3DXMatrixMultiply( pOut, pOut, &matTrans );
#endif
}


// Same steps as SetCarWorldTransform and SetOpponentsCarWorldTransform
void SmoothCarMatrix( D3DXMATRIX *pOut, const SmoothObject *car )
{
	D3DXMATRIX matRot, matTemp, matTrans;

	D3DXMatrixIdentity( &matRot );
	D3DXMatrixRotationZ( &matTemp, static_cast<float>(car->z_angle) );
	D3DXMatrixMultiply( &matRot, &matRot, &matTemp );
	D3DXMatrixRotationX( &matTemp, static_cast<float>(car->x_angle) );
	D3DXMatrixMultiply( &matRot, &matRot, &matTemp );
	D3DXMatrixRotationY( &matTemp, static_cast<float>(car->y_angle) );
	D3DXMatrixMultiply( &matRot, &matRot, &matTemp );
	D3DXMatrixTranslation( &matTrans, static_cast<float>(car->x), static_cast<float>(car->y), static_cast<float>(car->z) );
	D3DXMatrixMultiply( pOut, &matRot, &matTrans );
}
