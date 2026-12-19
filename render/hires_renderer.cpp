/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Redbreva
 *
 * Part of Stunt Car Racer Remake, licensed under the GNU Lesser General
 * Public License v3 or later. See LICENSE and THIRD-PARTY.md.
 */

// A stand-in for the hi-res renderer: flat-coloured track, boxes for the cars, bars for the
// dashboard. Its point is to prove that a renderer can draw the whole game from core/GameState.h
// alone (with GameSteps, to draw between the game's steps), so it must not use anything else from
// the game: no extern, no game headers, no dx_linux calls. OpenGL 2.1 with its own matrices; the real one (Phase 6) will use SDL3's GPU API.

#include <math.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include "render/IRenderer.h"
#include "render/camera.h"

namespace {

// The classic projection as dx_linux builds it: D3DXMatrixPerspectiveFovLH becomes a GL frustum
// upside down, and then X and Y are turned round (its mInv)
glm::mat4 Projection( float fov, float aspect, float zn, float zf )
{
	float fh = tanf( fov / 2 ) * zn, fw = fh * aspect;
	return glm::scale( glm::mat4( 1.0f ), glm::vec3( -1, -1, 1 ) ) * glm::frustum( -fw, +fw, +fh, -fh, zn, zf );
}

void Colour( unsigned rgb )
{
	glColor3ub( (rgb >> 16) & 0xff, (rgb >> 8) & 0xff, rgb & 0xff );
}

void Vertex( const COORD_3D &c, float px, float py, float pz )
{
	glVertex3f( px + c.x, py + c.y / 4.0f, pz + c.z );	// heights are stored four times larger
}

void Rectangle( float x, float y, float w, float h, unsigned rgb )
{
	Colour( rgb );
	glBegin( GL_QUADS );
	glVertex2f( x, y ); glVertex2f( x + w, y ); glVertex2f( x + w, y + h ); glVertex2f( x, y + h );
	glEnd();
}

struct HiResRenderer : public IRenderer
{
	int width, height;

	HiResRenderer() : width( 800 ), height( 480 ) {}

	bool Create( void )
	{
		GLint viewport[4];
		glGetIntegerv( GL_VIEWPORT, viewport );
		if (viewport[2] > 0 && viewport[3] > 0)
			width = viewport[2], height = viewport[3];
		return true;
	}

	void Destroy( void ) {}

	void Resize( int w, int h )
	{
		if (w > 0 && h > 0)
			width = w, height = h;
	}

	// Draw every picture of a race between the game steps
	bool WantsSmoothPasses( void ) { return true; }

	void DrawFrame( const GameState &state, double fraction )
	{
		glViewport( 0, 0, width, height );
		glClearColor( 0.45f, 0.65f, 0.95f, 1.0f );
		glClear( GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT );
		glDisable( GL_TEXTURE_2D );
		glDisable( GL_BLEND );
		glDisable( GL_ALPHA_TEST );
		glDisable( GL_CULL_FACE );
		glDisable( GL_LIGHTING );
		glEnable( GL_DEPTH_TEST );
		glDepthFunc( GL_LEQUAL );

		ScenePoses poses = PosesFor( state, fraction );
		bool racing = poses.racing;
		const glm::mat4 &view = poses.view;
		const ViewOf &shown = state.views[0];		// one view (MaxViews)

		glMatrixMode( GL_PROJECTION );
		glLoadMatrixf( glm::value_ptr( Projection( kPi / 4, static_cast<float>(width) / height, NEAR_Z, FAR_Z ) ) );
		glMatrixMode( GL_MODELVIEW );
		glLoadMatrixf( glm::value_ptr( view ) );

		DrawGround();
		DrawTrack( state );

		// The other cars (TRACK_PREVIEW shows the opponent), and the view's own car from outside
		for (int c = 0; c < poses.car_count; c++)
		{
			bool opponent = state.cars[c].role == CAR_OPPONENT;
			if (c == shown.car ? racing && shown.camera.outside : racing || state.race.mode == 1)
				DrawCar( view, poses.cars[c], opponent ? CAR_HEIGHT / 4 : CAR_HEIGHT / 3, opponent ? 0x2050e0 : 0xe02020 );
		}

		if (racing)
			DrawDashboard( state, state.drivers[shown.driver] );
	}

	// Nothing is below the ground, so it leaves the depth buffer alone: with the classic
	// near and far planes, the depth buffer can't tell it from the bottom of the track
	// far away, and the edge between them flickered
	void DrawGround( void )
	{
		glDepthMask( GL_FALSE );
		Colour( 0x3c8c3c );
		glBegin( GL_QUADS );
		glVertex3f( -WORLD_SIZE, 1.0f, -WORLD_SIZE );
		glVertex3f( WORLD_SIZE, 1.0f, -WORLD_SIZE );
		glVertex3f( WORLD_SIZE, 1.0f, WORLD_SIZE );
		glVertex3f( -WORLD_SIZE, 1.0f, WORLD_SIZE );
		glEnd();
		glDepthMask( GL_TRUE );
	}

	// Each piece has four corners per cross-section: 0 road left, 1 road right, 2 bottom left, 3 bottom right
	void DrawTrack( const GameState &state )
	{
		long count = 0;
		const TRACK_PIECE *pieces = TrackPieces( &count );
		if (state.race.track < 0 || !pieces)
			return;

		glBegin( GL_QUADS );
		for (long p = 0; p < count; p++)
		{
			const TRACK_PIECE &piece = pieces[p];
			if (!piece.coords)
				continue;
			float px = static_cast<float>(piece.x << PIECE_SHIFT);
			float py = static_cast<float>(piece.y << PIECE_SHIFT);
			float pz = static_cast<float>(piece.z << PIECE_SHIFT);
			for (long s = 0; s < piece.numSegments; s++)
			{
				const COORD_3D *c = piece.coords + s * 4;
				bool startLine = (p == state.race.start_piece) && (s == piece.numSegments - 1);
				Colour( startLine ? 0xffffff : (((piece.firstSegment + s) & 1) ? 0x707070 : 0x8a8a8a) );
				Vertex( c[0], px, py, pz ); Vertex( c[4], px, py, pz ); Vertex( c[5], px, py, pz ); Vertex( c[1], px, py, pz );
				Colour( 0x6b4a2b );
				Vertex( c[0], px, py, pz ); Vertex( c[2], px, py, pz ); Vertex( c[6], px, py, pz ); Vertex( c[4], px, py, pz );
				Vertex( c[5], px, py, pz ); Vertex( c[7], px, py, pz ); Vertex( c[3], px, py, pz ); Vertex( c[1], px, py, pz );
			}
		}
		glEnd();
	}

	void DrawCar( const glm::mat4 &view, const Pose &car, float lift, unsigned rgb )
	{
		glLoadMatrixf( glm::value_ptr( CarMatrix( view, car, lift ) ) );

		const float w = CAR_WIDTH / 2, h = CAR_HEIGHT / 2, l = CAR_LENGTH / 2;
		const float v[8][3] = { {-w,-h,-l}, {w,-h,-l}, {w,h,-l}, {-w,h,-l}, {-w,-h,l}, {w,-h,l}, {w,h,l}, {-w,h,l} };
		const int faces[6][4] = { {0,1,2,3}, {4,5,6,7}, {0,1,5,4}, {3,2,6,7}, {0,3,7,4}, {1,2,6,5} };
		const float shade[6] = { 0.8f, 1.0f, 0.6f, 0.9f, 0.7f, 0.7f };
		glBegin( GL_QUADS );
		for (int f = 0; f < 6; f++)
		{
			glColor3f( shade[f] * ((rgb >> 16) & 0xff) / 255, shade[f] * ((rgb >> 8) & 0xff) / 255, shade[f] * (rgb & 0xff) / 255 );
			for (int k = 0; k < 4; k++)
				glVertex3fv( v[faces[f][k]] );
		}
		glEnd();
		glLoadMatrixf( glm::value_ptr( view ) );
	}

	void DrawDashboard( const GameState &state, const DriverView &driver )
	{
		glDisable( GL_DEPTH_TEST );
		glMatrixMode( GL_PROJECTION );
		glLoadIdentity();
		glOrtho( 0, width, height, 0, -1, 1 );
		glMatrixMode( GL_MODELVIEW );
		glLoadIdentity();

		const float u = height / 48.0f;				// one dashboard unit
		const float top = height - 6 * u;
		Rectangle( 0, top, static_cast<float>(width), 6 * u, 0x202020 );

		// speed (the classic bar is full at 240) and damage
		float barWidth = width - 4 * u;
		Rectangle( 2 * u, top + u, barWidth * fminf( driver.speed / 240.0f, 1.0f ), u, 0x40e0ff );
		Rectangle( 2 * u, top + 2.5f * u, barWidth * fminf( driver.damage / 256.0f, 1.0f ), u * 0.6f, 0xff4040 );
		for (long i = 0; i < driver.holes; i++)
			Rectangle( 2 * u + i * 1.5f * u, top + 3.5f * u, u, u, 0xff4040 );

		// lap and boost left, as squares; boost flashes when in use
		for (long i = 0; i < state.cars[driver.car].lap; i++)
			Rectangle( width - 2 * u - (i + 1) * 1.5f * u, top + 3.5f * u, u, u, 0xffffff );
		for (long i = 0; i < driver.boost_left; i++)
			Rectangle( width / 2.0f + i * 0.5f * u, top + 4.8f * u, 0.35f * u, 0.8f * u, driver.boost_on ? 0xffa000 : 0xffff60 );

		// the rival: right of centre when ahead, left when behind
		float d = fmaxf( -1.0f, fminf( driver.rival_distance / 2000.0f, 1.0f ) ) * width / 4;
		Rectangle( width / 2.0f + fminf( d, 0.0f ), top + 3.5f * u, fabsf( d ) + 2, u, driver.rival_behind ? 0x60ff60 : 0xffa0a0 );

		if (state.race.finished)
			Rectangle( 0, height * 0.35f, static_cast<float>(width), height * 0.1f, state.race.mode == 3 ? 0x808080 : (state.race.won ? 0x30c030 : 0xc03030) );

		glEnable( GL_DEPTH_TEST );
	}
};

}

IRenderer *CreateHiResRenderer( void )
{
	return new HiResRenderer();
}
