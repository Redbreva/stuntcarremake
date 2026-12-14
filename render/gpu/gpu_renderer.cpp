/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Redbreva
 *
 * Part of Stunt Car Racer Remake, licensed under the GNU Lesser General
 * Public License v3 or later. See LICENSE and THIRD-PARTY.md.
 */

// The hi-res renderer on SDL 3's GPU API (Metal on the Mac, Vulkan on Linux): plan/phase6-plan.md
// in the workspace. Like the stand-in, it reads the game only through core/GameState.h. It owns
// the window (PlatformGPUWindow) and shows its own pictures; the game's OpenGL context is on a
// hidden window.

#include <string.h>
#include <wchar.h>
#include "render/gpu/gpu_shaders.h"		// SDL 3 first: see the note on "linux" there
#if defined(__APPLE__) && defined(linux)
#undef linux
#include <SDL3_ttf/SDL_ttf.h>
#define linux 1
#else
#include <SDL3_ttf/SDL_ttf.h>
#endif
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include "render/IRenderer.h"
#include "render/camera.h"
#include "platform/window.h"
#include "platform/frame_stats.h"
#include "Atlas.h"
#include "Car.h"				// the cockpit's layout (COCKPIT_*)
#include "StuntCarRacer.h"		// the screen layouts (BASE_WIDTH_*, BASE_HEIGHT)

extern WCHAR *opponentNames[];	// Opponent_Behaviour.cpp

namespace {

// How far above their game positions the cars are drawn, so that their wheels touch the road (the
// shadows show any gap). The classic draws them higher: the opponent at VCAR_HEIGHT/4, though the
// game already lifts it 10 units clear of the road (Opponent_Behaviour.cpp, "Raise the opponent
// slightly"), and the player at VCAR_HEIGHT/3, "so wheels are fully visible". The player's
// height was found by eye, side on, on a flat straight.
const float OPPONENT_LIFT = CAR_HEIGHT / 4 - 10.0f;
const float PLAYER_LIFT = 50.0f;

// Colours, as 0xRRGGBB
// The ground: the classic ground colour (SCR_BASE_COLOUR + 13, 0x777755), made greener: grass in a heatwave
const unsigned GROUND = 0x7a8f4c;

// The track's colours: the game's palette from SCR_BASE_COLOUR on (StuntCarRacer.cpp, SCPalette).
// The track pieces hold indexes into it (TRACK_PIECE roadColour, sidesColour).
const int SCR_BASE = 26;
const unsigned TRACK_PALETTE[22] =
{
	0x000000, 0x999977, 0xbbbb99, 0xffff00, 0x99bb33, 0x557777, 0x55bbff, 0x5599ff,
	0x335577, 0x550000, 0x773333, 0x995555, 0xdd9999, 0x777755, 0xbbbbbb, 0xffffff,
	0x333377, 0x779977, 0x559955, 0x000055, 0x333377, 0x9999dd,
};
unsigned TrackColour( int index )
{
	index -= SCR_BASE;
	return (index >= 0 && index < 22) ? TRACK_PALETTE[index] : 0xff00ff;
}
// The road's edge lines alternate between these, segment by segment (as the classic road textures do)
const unsigned ROAD_LINES[2] = { 0xf2d21a, 0x8a2e2a };
const unsigned START_LINE = 0xf0f0ec;

// How much grain each surface has (shaders/track.frag): asphalt, paint, the track's sides
const float ASPHALT_GRAIN = 1.0f, PAINT_GRAIN = 0.4f, SIDE_GRAIN = 0.3f;

// Asphalt for each classic road colour: as far apart in shade as the classic colours, and the
// super league's greener road is greener asphalt
unsigned Asphalt( int index )
{
	switch (index - SCR_BASE)
	{
		case 0:  return 0x1f1f21;	// black: the steep segments
		case 1:  return 0x434448;	// darker
		case 2:  return 0x6a6a69;	// lighter
		case 17: return 0x687466;	// super league, lighter
		case 18: return 0x44543f;	// super league, darker
		default: return TrackColour( index );
	}
}
const float ROAD_LINE_WIDTH = 0.025f;		// of the road's width, each side

// Lighting (solid.vert): towards the sun (about 35 degrees up), how much light comes from all
// round, and how much from the sun. The sky (sky.frag) puts the sun in the same place.
const glm::vec4 UP = glm::vec4( 0.0f, 1.0f, 0.0f, 0.0f );
const glm::vec4 SUN_DIRECTION = glm::vec4( glm::normalize( glm::vec3( 0.655f, 0.574f, 0.491f ) ), 0.0f );
const glm::vec4 LIGHT = glm::vec4( 0.62f, 0.6f, 0.0f, 0.0f );

// The sky (shaders/include/atmosphere.glsl): the haze at the horizon, the blue overhead, and how
// far away things are before the haze takes them (about two thirds gone at that distance)
const glm::vec3 HAZE = glm::vec3( 0.76f, 0.84f, 0.92f );
const glm::vec3 ZENITH = glm::vec3( 0.19f, 0.40f, 0.76f );
const float HAZE_DISTANCE = 140000.0f;

// The shadow maps (shaders/include/lighting.glsl): the near one is a square this far across each
// way from its centre, round the camera; the far one covers the whole track (16 cubes of 4096,
// from 0). Depth: how far either way along the sun's direction they reach.
const Uint32 SHADOW_NEAR_SIZE = 4096, SHADOW_FAR_SIZE = 2048;
const float SHADOW_NEAR_HALF = 12000.0f, SHADOW_NEAR_DEPTH = 60000.0f;
const float SHADOW_FAR_HALF = 52000.0f, SHADOW_FAR_DEPTH = 90000.0f;
const glm::vec3 TRACK_CENTRE = glm::vec3( 32768.0f, 0.0f, 32768.0f );

// The sun's view of a square of the world centred on centre: half across each way. Its centre
// is moved to a whole texel, so the shadows' edges don't crawl as the camera moves.
glm::mat4 SunMatrix( const glm::vec3 &centre, float half, float depth, Uint32 size )
{
	glm::mat4 sunView = glm::lookAt( glm::vec3( SUN_DIRECTION ), glm::vec3( 0.0f ), glm::vec3( UP ) );
	glm::vec4 c = sunView * glm::vec4( centre, 1.0f );
	float texel = 2.0f * half / size;
	c.x = floorf( c.x / texel ) * texel;
	c.y = floorf( c.y / texel ) * texel;
	return glm::orthoRH_ZO( c.x - half, c.x + half, c.y - half, c.y + half, -c.z - depth, -c.z + depth ) * sunView;
}

struct SolidVertex
{
	float x, y, z;
	float nx, ny, nz;
	float r, g, b, a;
};

// What solid.vert's uniform buffer holds (std140: each part 16-byte aligned, as these are)
// What the fragment shaders' uniform buffer holds (atmosphere.glsl)
struct AtmosphereUniforms
{
	glm::mat4 clipToDirection;
	glm::vec4 camera;
	glm::vec4 up;
	glm::vec4 sun;
	glm::vec4 haze;
	glm::vec4 zenith;
	glm::mat4 shadowNear;
	glm::mat4 shadowFar;
	glm::vec4 light;
};

// What solid.vert's and shadow.vert's uniform buffer holds
struct SolidUniforms
{
	glm::mat4 viewProjection;
	glm::mat4 model;
};

SolidVertex MakeVertex( float x, float y, float z, unsigned rgb )
{
	SolidVertex v = { x, y, z, 0.0f, 1.0f, 0.0f, ((rgb >> 16) & 0xff) / 255.0f, ((rgb >> 8) & 0xff) / 255.0f,
					  (rgb & 0xff) / 255.0f, 1.0f };
	return v;
}

SolidVertex Recolour( SolidVertex v, unsigned rgb, float alpha = 1.0f )
{
	v.a = alpha;
	v.r = ((rgb >> 16) & 0xff) / 255.0f;
	v.g = ((rgb >> 8) & 0xff) / 255.0f;
	v.b = (rgb & 0xff) / 255.0f;
	return v;
}

// Part way from a to b
SolidVertex Mix( const SolidVertex &a, const SolidVertex &b, float amount )
{
	SolidVertex v = a;
	v.x += (b.x - a.x) * amount;
	v.y += (b.y - a.y) * amount;
	v.z += (b.z - a.z) * amount;
	return v;
}

// A triangle, with its normal
void AddTriangle( SolidVertex *&out, SolidVertex a, SolidVertex b, SolidVertex c )
{
	glm::vec3 n = glm::cross( glm::vec3( b.x - a.x, b.y - a.y, b.z - a.z ), glm::vec3( c.x - a.x, c.y - a.y, c.z - a.z ) );
	float length = glm::length( n );
	n = length > 1e-6f ? n / length : glm::vec3( 0.0f, 1.0f, 0.0f );
	SolidVertex *corners[3] = { &a, &b, &c };
	for (int k = 0; k < 3; k++)
	{
		corners[k]->nx = n.x;
		corners[k]->ny = n.y;
		corners[k]->nz = n.z;
	}
	*out++ = a; *out++ = b; *out++ = c;
}

// Two triangles for the quad a b c d, with the quad's normal
void AddQuad( SolidVertex *&out, SolidVertex a, SolidVertex b, SolidVertex c, SolidVertex d )
{
	glm::vec3 diagonal1( c.x - a.x, c.y - a.y, c.z - a.z ), diagonal2( d.x - b.x, d.y - b.y, d.z - b.z );
	glm::vec3 n = glm::cross( diagonal1, diagonal2 );
	float length = glm::length( n );
	n = length > 1e-6f ? n / length : glm::vec3( 0.0f, 1.0f, 0.0f );	// a quad with no area: any normal will do
	SolidVertex *corners[4] = { &a, &b, &c, &d };
	for (int k = 0; k < 4; k++)
	{
		corners[k]->nx = n.x;
		corners[k]->ny = n.y;
		corners[k]->nz = n.z;
	}
	*out++ = a; *out++ = b; *out++ = c;
	*out++ = a; *out++ = c; *out++ = d;
}

// The classic projection (as in render/hires_renderer.cpp: D3DXMatrixPerspectiveFovLH as dx_linux
// builds it), but with depth from 0 to 1, as SDL's GPU API has it, and reversed: 1 at the near
// plane, 0 at the far one. With a floating point depth buffer that keeps far things apart, where
// the classic depth range made the ground and the track flicker.
glm::mat4 Projection( float fov, float aspect, float zn, float zf )
{
	float fh = tanf( fov / 2 ) * zn, fw = fh * aspect;
	glm::mat4 reverse( 1.0f );
	reverse[2][2] = -1.0f;
	reverse[3][2] = 1.0f;		// z' = w - z
	return reverse * glm::scale( glm::mat4( 1.0f ), glm::vec3( -1, -1, 1 ) ) * glm::frustumRH_ZO( -fw, +fw, +fh, -fh, zn, zf );
}

// A mesh that doesn't change: triangles in a GPU buffer
struct Mesh
{
	SDL_GPUBuffer *buffer;
	Uint32 vertices;
};

struct TextVertex
{
	float x, y;		// pixels from the top left
	float u, v;
};

// A matrix that maps pixels (from the top left, y down) to clip space (y up), column-major
void PixelsToClip( float m[16], int width, int height )
{
	memset( m, 0, 16 * sizeof(float) );
	m[0] = 2.0f / width;
	m[5] = -2.0f / height;
	m[10] = 1.0f;
	m[12] = -1.0f;
	m[13] = 1.0f;
	m[15] = 1.0f;
}

// The cockpit and dashboard's vertices: pixels, atlas position (u below 0: a plain colour), colour
struct SpriteVertex
{
	float x, y, u, v;
	float r, g, b, a;
};
const Uint32 MAX_SPRITE_VERTICES = 600;

// Text colours
enum { YELLOW, BLACK, WHITE, NUM_TEXT_COLOURS };
const float TEXT_COLOURS[NUM_TEXT_COLOURS][4] = { { 1, 1, 0, 1 }, { 0, 0, 0, 1 }, { 1, 1, 1, 1 } };

// One font, and the text lines drawn in it this picture
const int MAX_FONT_LINES = 16;
struct FontLines
{
	TTF_Font *font;
	int size;
	TTF_Text *lines[MAX_FONT_LINES];
	int used;
};

// A line of text to draw: top left in pixels
struct TextItem
{
	TTF_Text *text;
	float x, y;
	int colour;
};
const int MAX_TEXT_ITEMS = 40;
const long NO_OPPONENT_ID = -1;		// NO_OPPONENT (Opponent_Behaviour.h)

// A UTF-8 copy of a short wide string (the game's text is plain ASCII)
void Narrow( const wchar_t *from, char *to, size_t size )
{
	size_t i = 0;
	for (; from[i] && i + 1 < size; i++)
		to[i] = (from[i] < 128) ? static_cast<char>(from[i]) : '?';
	to[i] = 0;
}

struct GpuRenderer : public IRenderer
{
	SDL_Window *window;
	SDL_GPUDevice *device;
	SDL_GPUGraphicsPipeline *textPipeline;
	SDL_GPUGraphicsPipeline *skyPipeline;			// no depth test (sky.vert, sky.frag)
	SDL_GPUGraphicsPipeline *groundPipeline;		// depth test, no depth written: nothing is below the ground
	SDL_GPUGraphicsPipeline *solidPipeline;			// depth test and depth written
	SDL_GPUGraphicsPipeline *trackPipeline;			// the same, with asphalt and paint (track.frag)
	SDL_GPUGraphicsPipeline *shadowPipeline;		// depth only, from the sun
	SDL_GPUTextureFormat shadowFormat;
	SDL_GPUTexture *shadowNearMap, *shadowFarMap;
	SDL_GPUSampler *shadowSampler;
	SDL_GPUTextureFormat depthFormat;
	SDL_GPUSampleCount sampleCount;
	SDL_GPUTexture *depthTexture, *msaaTexture;		// for the window's size
	Uint32 targetWidth, targetHeight;
	Mesh sky, ground, track, car;
	bool carBuiltSuperLeague;
	long trackBuiltFor;							// race.track the track mesh is for, -2 if none
	bool trackBuiltSuperLeague;
	SDL_GPUSampler *sampler;
	SDL_GPUBuffer *vertexBuffer, *indexBuffer;
	SDL_GPUTransferBuffer *transfer;
	Uint32 vertexCapacity, indexCapacity;	// in vertices and indices
	TTF_TextEngine *textEngine;
	FontLines statsFont, smallFont, largeFont;	// the frame stats'; the game's two (StuntCarRacer.cpp, CreateFonts)
	TextItem textItems[MAX_TEXT_ITEMS];
	int textItemCount;
	SDL_GPUGraphicsPipeline *spritePipeline;
	SDL_GPUTexture *atlasTexture;			// Bitmap/atlas.png: the cockpit
	SDL_GPUBuffer *spriteBuffer;
	SDL_GPUTransferBuffer *spriteTransfer;
	SpriteVertex sprites[MAX_SPRITE_VERTICES];
	Uint32 spriteCount;
	int width, height;
	int swapInterval;						// the one the swapchain has

	GpuRenderer() : window( NULL ), device( NULL ), textPipeline( NULL ), skyPipeline( NULL ),
		groundPipeline( NULL ), solidPipeline( NULL ), trackPipeline( NULL ), shadowPipeline( NULL ), shadowFormat( SDL_GPU_TEXTUREFORMAT_D16_UNORM ),
		shadowNearMap( NULL ), shadowFarMap( NULL ), shadowSampler( NULL ), depthFormat( SDL_GPU_TEXTUREFORMAT_D16_UNORM ),
		sampleCount( SDL_GPU_SAMPLECOUNT_1 ), depthTexture( NULL ), msaaTexture( NULL ), targetWidth( 0 ), targetHeight( 0 ),
		carBuiltSuperLeague( false ), trackBuiltFor( -2 ), trackBuiltSuperLeague( false ), sampler( NULL ),
		vertexBuffer( NULL ), indexBuffer( NULL ), transfer( NULL ), vertexCapacity( 0 ), indexCapacity( 0 ),
		textEngine( NULL ), textItemCount( 0 ), spritePipeline( NULL ), atlasTexture( NULL ), spriteBuffer( NULL ),
		spriteTransfer( NULL ), spriteCount( 0 ), width( 800 ), height( 480 ), swapInterval( -1 )
	{
		FontLines noFont;
		SDL_zero( noFont );
		statsFont = smallFont = largeFont = noFont;
		Mesh none = { NULL, 0 };
		sky = ground = track = car = none;
	}

	bool UsesOpenGL( void ) { return false; }
	bool WantsSmoothPasses( void ) { return true; }

	bool Create( void )
	{
		window = PlatformGPUWindow();
		device = SDL_CreateGPUDevice( GpuShaderFormats(), false, NULL );
		if (!window || !device || !SDL_ClaimWindowForGPUDevice( device, window ))
		{
			printf( "The hi-res renderer can't use the GPU: %s\n", SDL_GetError() );
			exit( 1 );
		}
		printf( "Hi-res renderer: %s\n", SDL_GetGPUDeviceDriver( device ) );
		// One picture at a time: starting the next one waits until the last is on the screen, as an
		// OpenGL swap does. The main loop's pacing expects that (StuntCarRacer.cpp, SmoothPass: a
		// picture that returns early is followed by a sleep, which can miss a refresh), and it keeps
		// the delay between the controls and the screen short.
		SDL_SetGPUAllowedFramesInFlight( device, 1 );

		ChooseFormats();
		if (!CreateTextPipeline() || !CreateSolidPipelines() || !CreateShadows())
		{
			printf( "The hi-res renderer can't make its pipelines: %s\n", SDL_GetError() );
			exit( 1 );
		}
		if (!TTF_WasInit() && !TTF_Init())
		{
			printf( "TTF_Init: %s\n", SDL_GetError() );
			exit( 1 );
		}
		textEngine = TTF_CreateGPUTextEngine( device );
		CreateStaticMeshes();
		if (!CreateCockpit())
		{
			printf( "The hi-res renderer can't make the cockpit: %s\n", SDL_GetError() );
			exit( 1 );
		}
		SDL_GetWindowSizeInPixels( window, &width, &height );
		return textEngine != NULL;
	}

	void Destroy( void )
	{
		if (!device)
			return;
		SDL_WaitForGPUIdle( device );
		CloseFont( statsFont );
		CloseFont( smallFont );
		CloseFont( largeFont );
		if (spritePipeline) SDL_ReleaseGPUGraphicsPipeline( device, spritePipeline );
		if (atlasTexture) SDL_ReleaseGPUTexture( device, atlasTexture );
		if (spriteBuffer) SDL_ReleaseGPUBuffer( device, spriteBuffer );
		if (spriteTransfer) SDL_ReleaseGPUTransferBuffer( device, spriteTransfer );
		if (textEngine) TTF_DestroyGPUTextEngine( textEngine );
		if (transfer) SDL_ReleaseGPUTransferBuffer( device, transfer );
		if (vertexBuffer) SDL_ReleaseGPUBuffer( device, vertexBuffer );
		if (indexBuffer) SDL_ReleaseGPUBuffer( device, indexBuffer );
		if (sampler) SDL_ReleaseGPUSampler( device, sampler );
		if (textPipeline) SDL_ReleaseGPUGraphicsPipeline( device, textPipeline );
		if (skyPipeline) SDL_ReleaseGPUGraphicsPipeline( device, skyPipeline );
		if (groundPipeline) SDL_ReleaseGPUGraphicsPipeline( device, groundPipeline );
		if (solidPipeline) SDL_ReleaseGPUGraphicsPipeline( device, solidPipeline );
		if (trackPipeline) SDL_ReleaseGPUGraphicsPipeline( device, trackPipeline );
		if (shadowPipeline) SDL_ReleaseGPUGraphicsPipeline( device, shadowPipeline );
		if (shadowNearMap) SDL_ReleaseGPUTexture( device, shadowNearMap );
		if (shadowFarMap) SDL_ReleaseGPUTexture( device, shadowFarMap );
		if (shadowSampler) SDL_ReleaseGPUSampler( device, shadowSampler );
		Mesh *meshes[] = { &sky, &ground, &track, &car };
		for (size_t i = 0; i < sizeof(meshes) / sizeof(meshes[0]); i++)
			if (meshes[i]->buffer) SDL_ReleaseGPUBuffer( device, meshes[i]->buffer );
		if (depthTexture) SDL_ReleaseGPUTexture( device, depthTexture );
		if (msaaTexture) SDL_ReleaseGPUTexture( device, msaaTexture );
		SDL_ReleaseWindowFromGPUDevice( device, window );
		SDL_DestroyGPUDevice( device );
		device = NULL;
	}

	void Resize( int w, int h )
	{
		if (w > 0 && h > 0)
			width = w, height = h;
	}

	bool CreateTextPipeline( void )
	{
		SDL_GPUShader *vs = CreateGpuShader( device, "text_vert", SDL_GPU_SHADERSTAGE_VERTEX, 0, 1 );
		SDL_GPUShader *fs = CreateGpuShader( device, "text_frag", SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 1 );
		if (!vs || !fs)
			return false;

		SDL_GPUVertexBufferDescription buffer;
		SDL_zero( buffer );
		buffer.slot = 0;
		buffer.pitch = sizeof(TextVertex);
		buffer.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
		SDL_GPUVertexAttribute attributes[2];
		SDL_zero( attributes );
		attributes[0].location = 0;
		attributes[0].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2;
		attributes[0].offset = 0;
		attributes[1].location = 1;
		attributes[1].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2;
		attributes[1].offset = 2 * sizeof(float);

		SDL_GPUColorTargetDescription target;
		SDL_zero( target );
		target.format = SDL_GetGPUSwapchainTextureFormat( device, window );
		target.blend_state.enable_blend = true;
		target.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
		target.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
		target.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
		target.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
		target.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
		target.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;

		SDL_GPUGraphicsPipelineCreateInfo info;
		SDL_zero( info );
		info.vertex_shader = vs;
		info.fragment_shader = fs;
		info.vertex_input_state.vertex_buffer_descriptions = &buffer;
		info.vertex_input_state.num_vertex_buffers = 1;
		info.vertex_input_state.vertex_attributes = attributes;
		info.vertex_input_state.num_vertex_attributes = 2;
		info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
		info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
		info.target_info.color_target_descriptions = &target;
		info.target_info.num_color_targets = 1;
		info.target_info.has_depth_stencil_target = true;
		info.target_info.depth_stencil_format = depthFormat;
		info.multisample_state.sample_count = sampleCount;
		textPipeline = SDL_CreateGPUGraphicsPipeline( device, &info );
		SDL_ReleaseGPUShader( device, vs );
		SDL_ReleaseGPUShader( device, fs );

		SDL_GPUSamplerCreateInfo samplerInfo;
		SDL_zero( samplerInfo );
		samplerInfo.min_filter = SDL_GPU_FILTER_LINEAR;
		samplerInfo.mag_filter = SDL_GPU_FILTER_LINEAR;
		samplerInfo.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_LINEAR;
		samplerInfo.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
		samplerInfo.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
		samplerInfo.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
		sampler = SDL_CreateGPUSampler( device, &samplerInfo );
		return textPipeline && sampler;
	}

	// The best depth format and edge smoothing the GPU has for the window
	void ChooseFormats( void )
	{
		const SDL_GPUTextureFormat depths[] = { SDL_GPU_TEXTUREFORMAT_D32_FLOAT, SDL_GPU_TEXTUREFORMAT_D24_UNORM,
												SDL_GPU_TEXTUREFORMAT_D16_UNORM };
		for (size_t i = 0; i < sizeof(depths) / sizeof(depths[0]); i++)
			if (SDL_GPUTextureSupportsFormat( device, depths[i], SDL_GPU_TEXTURETYPE_2D, SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET ))
			{
				depthFormat = depths[i];
				break;
			}
		// The shadow maps are drawn to and then sampled
		const SDL_GPUTextureFormat shadowDepths[] = { SDL_GPU_TEXTUREFORMAT_D32_FLOAT, SDL_GPU_TEXTUREFORMAT_D16_UNORM };
		for (size_t i = 0; i < sizeof(shadowDepths) / sizeof(shadowDepths[0]); i++)
			if (SDL_GPUTextureSupportsFormat( device, shadowDepths[i], SDL_GPU_TEXTURETYPE_2D,
											  SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER ))
			{
				shadowFormat = shadowDepths[i];
				break;
			}
		SDL_GPUTextureFormat colourFormat = SDL_GetGPUSwapchainTextureFormat( device, window );
		if (SDL_GPUTextureSupportsSampleCount( device, colourFormat, SDL_GPU_SAMPLECOUNT_4 ) &&
			SDL_GPUTextureSupportsSampleCount( device, depthFormat, SDL_GPU_SAMPLECOUNT_4 ))
			sampleCount = SDL_GPU_SAMPLECOUNT_4;
	}

	SDL_GPUGraphicsPipeline *CreateSolidPipeline( SDL_GPUShader *vs, SDL_GPUShader *fs, bool depthTest, bool depthWrite )
	{
		SDL_GPUVertexBufferDescription buffer;
		SDL_zero( buffer );
		buffer.pitch = sizeof(SolidVertex);
		buffer.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
		SDL_GPUVertexAttribute attributes[3];
		SDL_zero( attributes );
		attributes[0].location = 0;
		attributes[0].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3;
		attributes[1].location = 1;
		attributes[1].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3;
		attributes[1].offset = 3 * sizeof(float);
		attributes[2].location = 2;
		attributes[2].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4;
		attributes[2].offset = 6 * sizeof(float);

		SDL_GPUColorTargetDescription target;
		SDL_zero( target );
		target.format = SDL_GetGPUSwapchainTextureFormat( device, window );

		SDL_GPUGraphicsPipelineCreateInfo info;
		SDL_zero( info );
		info.vertex_shader = vs;
		info.fragment_shader = fs;
		info.vertex_input_state.vertex_buffer_descriptions = &buffer;
		info.vertex_input_state.num_vertex_buffers = 1;
		info.vertex_input_state.vertex_attributes = attributes;
		info.vertex_input_state.num_vertex_attributes = 3;
		info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
		info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
		info.multisample_state.sample_count = sampleCount;
		info.depth_stencil_state.enable_depth_test = depthTest;
		info.depth_stencil_state.enable_depth_write = depthWrite;
		info.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_GREATER_OR_EQUAL;	// reversed depth: nearer is larger
		info.target_info.color_target_descriptions = &target;
		info.target_info.num_color_targets = 1;
		info.target_info.has_depth_stencil_target = true;
		info.target_info.depth_stencil_format = depthFormat;
		return SDL_CreateGPUGraphicsPipeline( device, &info );
	}

	bool CreateSolidPipelines( void )
	{
		SDL_GPUShader *vs = CreateGpuShader( device, "solid_vert", SDL_GPU_SHADERSTAGE_VERTEX, 0, 1 );
		// the fragment shaders sample the two shadow maps
		SDL_GPUShader *fs = CreateGpuShader( device, "solid_frag", SDL_GPU_SHADERSTAGE_FRAGMENT, 2, 1 );
		SDL_GPUShader *groundFs = CreateGpuShader( device, "ground_frag", SDL_GPU_SHADERSTAGE_FRAGMENT, 2, 1 );
		SDL_GPUShader *trackFs = CreateGpuShader( device, "track_frag", SDL_GPU_SHADERSTAGE_FRAGMENT, 2, 1 );
		SDL_GPUShader *skyVs = CreateGpuShader( device, "sky_vert", SDL_GPU_SHADERSTAGE_VERTEX, 0, 0 );
		SDL_GPUShader *skyFs = CreateGpuShader( device, "sky_frag", SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 1 );
		if (vs && fs && groundFs && trackFs && skyVs && skyFs)
		{
			trackPipeline = CreateSolidPipeline( vs, trackFs, true, true );
			skyPipeline = CreateSolidPipeline( skyVs, skyFs, false, false );
			groundPipeline = CreateSolidPipeline( vs, groundFs, true, false );
			solidPipeline = CreateSolidPipeline( vs, fs, true, true );
		}
		if (vs) SDL_ReleaseGPUShader( device, vs );
		if (fs) SDL_ReleaseGPUShader( device, fs );
		if (groundFs) SDL_ReleaseGPUShader( device, groundFs );
		if (trackFs) SDL_ReleaseGPUShader( device, trackFs );
		if (skyVs) SDL_ReleaseGPUShader( device, skyVs );
		if (skyFs) SDL_ReleaseGPUShader( device, skyFs );
		return skyPipeline && groundPipeline && solidPipeline && trackPipeline;
	}

	SDL_GPUTexture *CreateShadowMap( Uint32 size )
	{
		SDL_GPUTextureCreateInfo info;
		SDL_zero( info );
		info.type = SDL_GPU_TEXTURETYPE_2D;
		info.format = shadowFormat;
		info.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
		info.width = info.height = size;
		info.layer_count_or_depth = 1;
		info.num_levels = 1;
		info.sample_count = SDL_GPU_SAMPLECOUNT_1;
		return SDL_CreateGPUTexture( device, &info );
	}

	// The shadow maps, a sampler that compares with them, and the pipeline that draws them
	bool CreateShadows( void )
	{
		shadowNearMap = CreateShadowMap( SHADOW_NEAR_SIZE );
		shadowFarMap = CreateShadowMap( SHADOW_FAR_SIZE );

		SDL_GPUSamplerCreateInfo samplerInfo;
		SDL_zero( samplerInfo );
		samplerInfo.min_filter = samplerInfo.mag_filter = SDL_GPU_FILTER_LINEAR;	// blends four comparisons: softer edges
		samplerInfo.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
		samplerInfo.address_mode_u = samplerInfo.address_mode_v = samplerInfo.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
		samplerInfo.enable_compare = true;
		samplerInfo.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;		// 1 (sunlit) where the point is no further from the sun than the map
		shadowSampler = SDL_CreateGPUSampler( device, &samplerInfo );

		SDL_GPUShader *vs = CreateGpuShader( device, "shadow_vert", SDL_GPU_SHADERSTAGE_VERTEX, 0, 1 );
		SDL_GPUShader *fs = CreateGpuShader( device, "shadow_frag", SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 0 );
		if (vs && fs)
		{
			SDL_GPUVertexBufferDescription buffer;
			SDL_zero( buffer );
			buffer.pitch = sizeof(SolidVertex);
			buffer.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
			SDL_GPUVertexAttribute position;
			SDL_zero( position );
			position.format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3;

			SDL_GPUGraphicsPipelineCreateInfo info;
			SDL_zero( info );
			info.vertex_shader = vs;
			info.fragment_shader = fs;
			info.vertex_input_state.vertex_buffer_descriptions = &buffer;
			info.vertex_input_state.num_vertex_buffers = 1;
			info.vertex_input_state.vertex_attributes = &position;
			info.vertex_input_state.num_vertex_attributes = 1;
			info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
			info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
			// pushed a little away from the sun, so surfaces don't shadow themselves
			info.rasterizer_state.enable_depth_bias = true;
			info.rasterizer_state.depth_bias_constant_factor = 2.0f;
			info.rasterizer_state.depth_bias_slope_factor = 2.0f;
			info.depth_stencil_state.enable_depth_test = true;
			info.depth_stencil_state.enable_depth_write = true;
			info.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
			info.target_info.num_color_targets = 0;
			info.target_info.has_depth_stencil_target = true;
			info.target_info.depth_stencil_format = shadowFormat;
			shadowPipeline = SDL_CreateGPUGraphicsPipeline( device, &info );
		}
		if (vs) SDL_ReleaseGPUShader( device, vs );
		if (fs) SDL_ReleaseGPUShader( device, fs );
		return shadowNearMap && shadowFarMap && shadowSampler && shadowPipeline;
	}

	// A mesh in a GPU buffer of its own, copied there now
	Mesh UploadMesh( const SolidVertex *vertices, Uint32 count )
	{
		Mesh mesh = { NULL, 0 };
		if (!count)
			return mesh;
		Uint32 size = count * sizeof(SolidVertex);
		SDL_GPUBufferCreateInfo info;
		SDL_zero( info );
		info.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
		info.size = size;
		mesh.buffer = SDL_CreateGPUBuffer( device, &info );
		SDL_GPUTransferBufferCreateInfo transferInfo;
		SDL_zero( transferInfo );
		transferInfo.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
		transferInfo.size = size;
		SDL_GPUTransferBuffer *upload = SDL_CreateGPUTransferBuffer( device, &transferInfo );
		if (!mesh.buffer || !upload)
		{
			if (upload) SDL_ReleaseGPUTransferBuffer( device, upload );
			return mesh;
		}
		memcpy( SDL_MapGPUTransferBuffer( device, upload, false ), vertices, size );
		SDL_UnmapGPUTransferBuffer( device, upload );
		SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer( device );
		SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass( cmd );
		SDL_GPUTransferBufferLocation from = { upload, 0 };
		SDL_GPUBufferRegion to = { mesh.buffer, 0, size };
		SDL_UploadToGPUBuffer( copy, &from, &to, false );
		SDL_EndGPUCopyPass( copy );
		SDL_SubmitGPUCommandBuffer( cmd );
		SDL_ReleaseGPUTransferBuffer( device, upload );
		mesh.vertices = count;
		return mesh;
	}

	void ReleaseMesh( Mesh &mesh )
	{
		if (mesh.buffer)
			SDL_ReleaseGPUBuffer( device, mesh.buffer );
		mesh.buffer = NULL;
		mesh.vertices = 0;
	}

	// The car, as the classic one (Car.cpp, CreateCarInVB): a wedge between its wheels, in the same
	// colours, both cars alike. The wheels are round here, where the classic draws them as squares:
	// tyres the size of those squares, centred on them, with a hub on the outside.
	void UpdateCar( bool superLeague )
	{
		if (car.buffer && superLeague == carBuiltSuperLeague)
			return;
		ReleaseMesh( car );
		carBuiltSuperLeague = superLeague;

		const float W = CAR_WIDTH, H = CAR_HEIGHT, L = CAR_LENGTH;
		const float body[8][3] = {
			{ -W / 4, -H / 8, -L / 2 }, { -3 * W / 16, H / 4, -L / 2 }, { 3 * W / 16, H / 4, -L / 2 }, { W / 4, -H / 8, -L / 2 },	// rear
			{ -W / 4, -H / 8, L / 2 }, { -W / 4, 0, L / 2 }, { W / 4, 0, L / 2 }, { W / 4, -H / 8, L / 2 } };						// front
		unsigned sides = TrackColour( SCR_BASE + (superLeague ? 21 : 12) );
		unsigned ends = TrackColour( SCR_BASE + (superLeague ? 20 : 10) );
		unsigned top = TrackColour( SCR_BASE + 15 );
		unsigned bottom = TrackColour( SCR_BASE + (superLeague ? 19 : 9) );
		const unsigned TYRE = 0x1c1c1e, HUB = 0x8c8c90;

		const int SEGMENTS = 20;
		SolidVertex vertices[36 + 4 * SEGMENTS * 18], *out = vertices;	// body; per wheel segment: tread, inside, hub, ring
		SolidVertex b[8];
		for (int k = 0; k < 8; k++)
			b[k] = MakeVertex( body[k][0], body[k][1], body[k][2], 0 );
		AddQuad( out, Recolour( b[4], sides ), Recolour( b[5], sides ), Recolour( b[1], sides ), Recolour( b[0], sides ) );	// left
		AddQuad( out, Recolour( b[3], sides ), Recolour( b[2], sides ), Recolour( b[6], sides ), Recolour( b[7], sides ) );	// right
		AddQuad( out, Recolour( b[0], ends ), Recolour( b[1], ends ), Recolour( b[2], ends ), Recolour( b[3], ends ) );		// back
		AddQuad( out, Recolour( b[7], ends ), Recolour( b[6], ends ), Recolour( b[5], ends ), Recolour( b[4], ends ) );		// front
		AddQuad( out, Recolour( b[1], top ), Recolour( b[5], top ), Recolour( b[6], top ), Recolour( b[2], top ) );			// top
		AddQuad( out, Recolour( b[3], bottom ), Recolour( b[7], bottom ), Recolour( b[4], bottom ), Recolour( b[0], bottom ) );	// bottom

		// Wheels: across x from inner to outer, centred at height -H/8, radius H/8
		const float radius = H / 8, centreY = -H / 8;
		for (int w = 0; w < 4; w++)
		{
			float side = (w & 1) ? 1.0f : -1.0f;
			float inner = side * W / 4, outer = side * W / 2;
			float z = (w & 2) ? L / 2 : -L / 2;
			SolidVertex innerCentre = MakeVertex( inner, centreY, z, TYRE ), outerCentre = MakeVertex( outer, centreY, z, HUB );
			for (int s = 0; s < SEGMENTS; s++)
			{
				float a0 = 2 * kPi * s / SEGMENTS, a1 = 2 * kPi * (s + 1) / SEGMENTS;
				float y0 = centreY + radius * cosf( a0 ), z0 = z + radius * sinf( a0 );
				float y1 = centreY + radius * cosf( a1 ), z1 = z + radius * sinf( a1 );
				AddQuad( out, MakeVertex( inner, y0, z0, TYRE ), MakeVertex( outer, y0, z0, TYRE ),
						 MakeVertex( outer, y1, z1, TYRE ), MakeVertex( inner, y1, z1, TYRE ) );				// tread
				AddTriangle( out, innerCentre, MakeVertex( inner, y1, z1, TYRE ), MakeVertex( inner, y0, z0, TYRE ) );
				// the outside: the hub, and a ring of tyre round it
				float hy0 = centreY + 0.55f * radius * cosf( a0 ), hz0 = z + 0.55f * radius * sinf( a0 );
				float hy1 = centreY + 0.55f * radius * cosf( a1 ), hz1 = z + 0.55f * radius * sinf( a1 );
				AddTriangle( out, outerCentre, MakeVertex( outer, hy0, hz0, HUB ), MakeVertex( outer, hy1, hz1, HUB ) );
				AddQuad( out, MakeVertex( outer, hy0, hz0, TYRE ), MakeVertex( outer, y0, z0, TYRE ),
						 MakeVertex( outer, y1, z1, TYRE ), MakeVertex( outer, hy1, hz1, TYRE ) );
			}
		}
		car = UploadMesh( vertices, static_cast<Uint32>(out - vertices) );
	}

	void CreateStaticMeshes( void )
	{
		// The sky: the whole picture, in clip space (sky.frag colours it)
		SolidVertex s[6], *out = s;
		AddQuad( out, MakeVertex( -1, 1, 0, 0 ), MakeVertex( 1, 1, 0, 0 ), MakeVertex( 1, -1, 0, 0 ), MakeVertex( -1, -1, 0, 0 ) );
		sky = UploadMesh( s, 6 );

		SolidVertex gr[6];
		out = gr;
		AddQuad( out, MakeVertex( -WORLD_SIZE, 1.0f, -WORLD_SIZE, GROUND ), MakeVertex( WORLD_SIZE, 1.0f, -WORLD_SIZE, GROUND ),
				 MakeVertex( WORLD_SIZE, 1.0f, WORLD_SIZE, GROUND ), MakeVertex( -WORLD_SIZE, 1.0f, WORLD_SIZE, GROUND ) );
		ground = UploadMesh( gr, 6 );

	}

	// The track, from the game's track pieces: each piece has four corners per cross-section
	// (0 road left, 1 road right, 2 bottom left, 3 bottom right), in the game's colours
	void UpdateTrack( const GameState &state )
	{
		if (state.race.track == trackBuiltFor && state.race.super_league == trackBuiltSuperLeague)
			return;
		ReleaseMesh( track );
		trackBuiltFor = state.race.track;
		trackBuiltSuperLeague = state.race.super_league;

		long count = 0;
		const TRACK_PIECE *pieces = TrackPieces( &count );
		if (state.race.track < 0 || !pieces)
			return;
		Uint32 segments = 0;
		for (long p = 0; p < count; p++)
			if (pieces[p].coords)
				segments += pieces[p].numSegments;
		SolidVertex *vertices = new SolidVertex[segments * 30];
		SolidVertex *out = vertices;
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
				unsigned road = Asphalt( piece.roadColour[s] );
				unsigned sides = TrackColour( piece.sidesColour );
				SolidVertex v[8];
				for (int k = 0; k < 8; k++)		// heights are stored four times larger
					v[k] = MakeVertex( px + c[k].x, py + c[k].y / 4.0f, pz + c[k].z, road );

				// The road, with a line down each edge, except on the start line and on the black
				// (steep) segments (Track.cpp, CreateRoadTextureCoordinates)
				if (startLine)
					AddQuad( out, Recolour( v[0], START_LINE, PAINT_GRAIN ), Recolour( v[4], START_LINE, PAINT_GRAIN ),
							 Recolour( v[5], START_LINE, PAINT_GRAIN ), Recolour( v[1], START_LINE, PAINT_GRAIN ) );
				else if (piece.roadColour[s] == SCR_BASE)
					AddQuad( out, v[0], v[4], v[5], v[1] );
				else
				{
					unsigned line = ROAD_LINES[(piece.initialColour + s) & 1];
					SolidVertex l0 = Mix( v[0], v[1], ROAD_LINE_WIDTH ), l4 = Mix( v[4], v[5], ROAD_LINE_WIDTH );
					SolidVertex r1 = Mix( v[1], v[0], ROAD_LINE_WIDTH ), r5 = Mix( v[5], v[4], ROAD_LINE_WIDTH );
					AddQuad( out, Recolour( v[0], line, PAINT_GRAIN ), Recolour( v[4], line, PAINT_GRAIN ),
							 Recolour( l4, line, PAINT_GRAIN ), Recolour( l0, line, PAINT_GRAIN ) );
					AddQuad( out, l0, l4, r5, r1 );
					AddQuad( out, Recolour( r1, line, PAINT_GRAIN ), Recolour( r5, line, PAINT_GRAIN ),
							 Recolour( v[5], line, PAINT_GRAIN ), Recolour( v[1], line, PAINT_GRAIN ) );
				}
				AddQuad( out, Recolour( v[0], sides, SIDE_GRAIN ), Recolour( v[2], sides, SIDE_GRAIN ),
						 Recolour( v[6], sides, SIDE_GRAIN ), Recolour( v[4], sides, SIDE_GRAIN ) );
				AddQuad( out, Recolour( v[5], sides, SIDE_GRAIN ), Recolour( v[7], sides, SIDE_GRAIN ),
						 Recolour( v[3], sides, SIDE_GRAIN ), Recolour( v[1], sides, SIDE_GRAIN ) );
			}
		}
		track = UploadMesh( vertices, static_cast<Uint32>(out - vertices) );
		delete[] vertices;
	}

	// The depth buffer and the multisampled picture, at the window's size
	void UpdateTargets( Uint32 w, Uint32 h )
	{
		if (depthTexture && w == targetWidth && h == targetHeight)
			return;
		if (depthTexture) SDL_ReleaseGPUTexture( device, depthTexture );
		if (msaaTexture) SDL_ReleaseGPUTexture( device, msaaTexture );
		msaaTexture = NULL;
		SDL_GPUTextureCreateInfo info;
		SDL_zero( info );
		info.type = SDL_GPU_TEXTURETYPE_2D;
		info.width = w;
		info.height = h;
		info.layer_count_or_depth = 1;
		info.num_levels = 1;
		info.sample_count = sampleCount;
		info.format = depthFormat;
		info.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
		depthTexture = SDL_CreateGPUTexture( device, &info );
		if (sampleCount != SDL_GPU_SAMPLECOUNT_1)
		{
			info.format = SDL_GetGPUSwapchainTextureFormat( device, window );
			info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
			msaaTexture = SDL_CreateGPUTexture( device, &info );
		}
		targetWidth = w;
		targetHeight = h;
	}

	// shadowed: the pipeline's fragment shader samples the shadow maps
	void DrawMesh( SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *pass, SDL_GPUGraphicsPipeline *pipeline,
				   const Mesh &mesh, const glm::mat4 &viewProjection, const glm::mat4 &model, bool shadowed )
	{
		if (!mesh.buffer)
			return;
		SolidUniforms u = { viewProjection, model };
		SDL_BindGPUGraphicsPipeline( pass, pipeline );
		SDL_PushGPUVertexUniformData( cmd, 0, &u, sizeof(u) );
		if (shadowed)
		{
			SDL_GPUTextureSamplerBinding maps[2] = { { shadowNearMap, shadowSampler }, { shadowFarMap, shadowSampler } };
			SDL_BindGPUFragmentSamplers( pass, 0, maps, 2 );
		}
		SDL_GPUBufferBinding binding = { mesh.buffer, 0 };
		SDL_BindGPUVertexBuffers( pass, 0, &binding, 1 );
		SDL_DrawGPUPrimitives( pass, mesh.vertices, 1, 0, 0 );
	}

	// What casts shadows: the track and the cars (the player's too when the camera is inside it)
	struct Caster
	{
		const Mesh *mesh;
		glm::mat4 model;
	};

	// One shadow map: the casters' distance from the sun
	void DrawShadowMap( SDL_GPUCommandBuffer *cmd, SDL_GPUTexture *map, const glm::mat4 &sun, const Caster *casters, int count )
	{
		SDL_GPUDepthStencilTargetInfo depth;
		SDL_zero( depth );
		depth.texture = map;
		depth.clear_depth = 1.0f;
		depth.load_op = SDL_GPU_LOADOP_CLEAR;
		depth.store_op = SDL_GPU_STOREOP_STORE;
		depth.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
		depth.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
		depth.cycle = true;
		SDL_GPURenderPass *pass = SDL_BeginGPURenderPass( cmd, NULL, 0, &depth );
		for (int i = 0; i < count; i++)
			DrawMesh( cmd, pass, shadowPipeline, *casters[i].mesh, sun, casters[i].model, false );
		SDL_EndGPURenderPass( pass );
	}

	// Vsync as the game asks for it (SmoothPass turns it on during a race)
	void ApplySwapInterval( void )
	{
		int wanted = PlatformGetSwapInterval() ? 1 : 0;
		if (wanted == swapInterval)
			return;
		SDL_GPUPresentMode mode = SDL_GPU_PRESENTMODE_VSYNC;
		if (!wanted && SDL_WindowSupportsGPUPresentMode( device, window, SDL_GPU_PRESENTMODE_IMMEDIATE ))
			mode = SDL_GPU_PRESENTMODE_IMMEDIATE;
		else if (!wanted && SDL_WindowSupportsGPUPresentMode( device, window, SDL_GPU_PRESENTMODE_MAILBOX ))
			mode = SDL_GPU_PRESENTMODE_MAILBOX;
		SDL_SetGPUSwapchainParameters( device, window, SDL_GPU_SWAPCHAINCOMPOSITION_SDR, mode );
		swapInterval = wanted;
	}

	// The font at the size the classic text has for this window (15 points at 800 by 480)
	void CloseFont( FontLines &f )
	{
		for (int i = 0; i < MAX_FONT_LINES; i++)
			if (f.lines[i]) { TTF_DestroyText( f.lines[i] ); f.lines[i] = NULL; }
		if (f.font)
			TTF_CloseFont( f.font );
		f.font = NULL;
		f.size = 0;
	}

	void SetFontSize( FontLines &f, int size )
	{
		if (size < 1) size = 1;
		if (f.font && size == f.size)
			return;
		CloseFont( f );
		f.font = TTF_OpenFont( "DejaVuSans-Bold.ttf", static_cast<float>(size) );
		f.size = size;
	}

	// A line of text in a font, top left at x, y
	void AddText( FontLines &f, float x, float y, int colour, const char *format, ... )
	{
		if (!f.font || f.used >= MAX_FONT_LINES || textItemCount >= MAX_TEXT_ITEMS)
			return;
		char text[256];
		va_list args;
		va_start( args, format );
		vsnprintf( text, sizeof(text), format, args );
		va_end( args );
		if (!f.lines[f.used])
			f.lines[f.used] = TTF_CreateText( textEngine, f.font, "", 0 );
		TTF_Text *line = f.lines[f.used++];
		if (!line)
			return;
		TTF_SetTextString( line, text, 0 );
		TextItem item = { line, x, y, colour };
		textItems[textItemCount++] = item;
	}

	// Room in the GPU buffers for this many vertices and indices
	bool Reserve( Uint32 vertices, Uint32 indices )
	{
		if (vertices <= vertexCapacity && indices <= indexCapacity)
			return true;
		SDL_WaitForGPUIdle( device );
		if (vertexBuffer) SDL_ReleaseGPUBuffer( device, vertexBuffer );
		if (indexBuffer) SDL_ReleaseGPUBuffer( device, indexBuffer );
		if (transfer) SDL_ReleaseGPUTransferBuffer( device, transfer );
		vertexCapacity = (vertices > vertexCapacity * 2) ? vertices : vertexCapacity * 2;
		indexCapacity = (indices > indexCapacity * 2) ? indices : indexCapacity * 2;
		if (vertexCapacity < 1024) vertexCapacity = 1024;
		if (indexCapacity < 1536) indexCapacity = 1536;

		SDL_GPUBufferCreateInfo info;
		SDL_zero( info );
		info.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
		info.size = vertexCapacity * sizeof(TextVertex);
		vertexBuffer = SDL_CreateGPUBuffer( device, &info );
		info.usage = SDL_GPU_BUFFERUSAGE_INDEX;
		info.size = indexCapacity * sizeof(Uint32);
		indexBuffer = SDL_CreateGPUBuffer( device, &info );
		SDL_GPUTransferBufferCreateInfo transferInfo;
		SDL_zero( transferInfo );
		transferInfo.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
		transferInfo.size = vertexCapacity * sizeof(TextVertex) + indexCapacity * sizeof(Uint32);
		transfer = SDL_CreateGPUTransferBuffer( device, &transferInfo );
		return vertexBuffer && indexBuffer && transfer;
	}

	// One piece of text to draw: where its vertices and indices start in the buffers
	struct TextDraw
	{
		int colour;
		SDL_GPUTexture *atlas;
		Uint32 firstIndex, indices;
		Sint32 vertexOffset;
	};

	// Put the text lines' vertices into the GPU buffers, for DrawText. Returns how many draws.
	int UploadText( SDL_GPUCommandBuffer *cmd, TextDraw *draws, int maxDraws )
	{
		const TextItem *items = textItems;
		int count = textItemCount;
		Uint32 vertices = 0, indices = 0;
		for (int i = 0; i < count; i++)
			for (TTF_GPUAtlasDrawSequence *s = TTF_GetGPUTextDrawData( items[i].text ); s; s = s->next)
				vertices += s->num_vertices, indices += s->num_indices;
		if (!vertices || !Reserve( vertices, indices ))
			return 0;

		char *map = static_cast<char *>(SDL_MapGPUTransferBuffer( device, transfer, true ));
		TextVertex *v = reinterpret_cast<TextVertex *>(map);
		Uint32 *ix = reinterpret_cast<Uint32 *>(map + vertexCapacity * sizeof(TextVertex));
		Uint32 vertexAt = 0, indexAt = 0;
		int n = 0;
		for (int i = 0; i < count; i++)
			for (TTF_GPUAtlasDrawSequence *s = TTF_GetGPUTextDrawData( items[i].text ); s && n < maxDraws; s = s->next)
			{
				for (int k = 0; k < s->num_vertices; k++)
				{
					// SDL_ttf's y goes up from the top of the text
					v[vertexAt + k].x = items[i].x + s->xy[k].x;
					v[vertexAt + k].y = items[i].y - s->xy[k].y;
					v[vertexAt + k].u = s->uv[k].x;
					v[vertexAt + k].v = s->uv[k].y;
				}
				for (int k = 0; k < s->num_indices; k++)
					ix[indexAt + k] = static_cast<Uint32>(s->indices[k]);
				draws[n].colour = items[i].colour;
				draws[n].atlas = s->atlas_texture;
				draws[n].firstIndex = indexAt;
				draws[n].indices = s->num_indices;
				draws[n].vertexOffset = static_cast<Sint32>(vertexAt);
				n++;
				vertexAt += s->num_vertices;
				indexAt += s->num_indices;
			}
		SDL_UnmapGPUTransferBuffer( device, transfer );

		SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass( cmd );
		SDL_GPUTransferBufferLocation from;
		SDL_GPUBufferRegion to;
		from.transfer_buffer = transfer;
		from.offset = 0;
		to.buffer = vertexBuffer;
		to.offset = 0;
		to.size = vertexAt * sizeof(TextVertex);
		SDL_UploadToGPUBuffer( copy, &from, &to, true );
		from.offset = vertexCapacity * sizeof(TextVertex);
		to.buffer = indexBuffer;
		to.size = indexAt * sizeof(Uint32);
		SDL_UploadToGPUBuffer( copy, &from, &to, true );
		SDL_EndGPUCopyPass( copy );
		return n;
	}

	void DrawText( SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *pass, const TextDraw *draws, int count )
	{
		if (!count)
			return;
		float m[16];
		PixelsToClip( m, width, height );
		SDL_BindGPUGraphicsPipeline( pass, textPipeline );
		SDL_PushGPUVertexUniformData( cmd, 0, m, sizeof(m) );
		SDL_GPUBufferBinding vb = { vertexBuffer, 0 };
		SDL_GPUBufferBinding ib = { indexBuffer, 0 };
		SDL_BindGPUVertexBuffers( pass, 0, &vb, 1 );
		SDL_BindGPUIndexBuffer( pass, &ib, SDL_GPU_INDEXELEMENTSIZE_32BIT );
		int colour = -1;
		for (int i = 0; i < count; i++)
		{
			if (draws[i].colour != colour)
			{
				colour = draws[i].colour;
				SDL_PushGPUFragmentUniformData( cmd, 0, TEXT_COLOURS[colour], 4 * sizeof(float) );
			}
			SDL_GPUTextureSamplerBinding binding = { draws[i].atlas, sampler };
			SDL_BindGPUFragmentSamplers( pass, 0, &binding, 1 );
			SDL_DrawGPUIndexedPrimitives( pass, draws[i].indices, 1, draws[i].firstIndex, draws[i].vertexOffset, 0 );
		}
	}

	// The cockpit: the atlas, and the pipeline that draws its pieces
	bool CreateCockpit( void )
	{
		InitAtlasCoord();
		int w = 0, h = 0, n = 0;
		unsigned char *pixels = stbi_load( "Bitmap/atlas.png", &w, &h, &n, 4 );
		if (!pixels)
			return false;
		SDL_GPUTextureCreateInfo info;
		SDL_zero( info );
		info.type = SDL_GPU_TEXTURETYPE_2D;
		info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
		info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
		info.width = w;
		info.height = h;
		info.layer_count_or_depth = 1;
		info.num_levels = 1;
		atlasTexture = SDL_CreateGPUTexture( device, &info );
		SDL_GPUTransferBufferCreateInfo transferInfo;
		SDL_zero( transferInfo );
		transferInfo.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
		transferInfo.size = static_cast<Uint32>(w * h * 4);
		SDL_GPUTransferBuffer *upload = SDL_CreateGPUTransferBuffer( device, &transferInfo );
		if (atlasTexture && upload)
		{
			memcpy( SDL_MapGPUTransferBuffer( device, upload, false ), pixels, transferInfo.size );
			SDL_UnmapGPUTransferBuffer( device, upload );
			SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer( device );
			SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass( cmd );
			SDL_GPUTextureTransferInfo from;
			SDL_zero( from );
			from.transfer_buffer = upload;
			from.pixels_per_row = w;
			from.rows_per_layer = h;
			SDL_GPUTextureRegion to;
			SDL_zero( to );
			to.texture = atlasTexture;
			to.w = w;
			to.h = h;
			to.d = 1;
			SDL_UploadToGPUTexture( copy, &from, &to, false );
			SDL_EndGPUCopyPass( copy );
			SDL_SubmitGPUCommandBuffer( cmd );
		}
		if (upload)
			SDL_ReleaseGPUTransferBuffer( device, upload );
		stbi_image_free( pixels );

		SDL_GPUBufferCreateInfo bufferInfo;
		SDL_zero( bufferInfo );
		bufferInfo.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
		bufferInfo.size = MAX_SPRITE_VERTICES * sizeof(SpriteVertex);
		spriteBuffer = SDL_CreateGPUBuffer( device, &bufferInfo );
		transferInfo.size = bufferInfo.size;
		spriteTransfer = SDL_CreateGPUTransferBuffer( device, &transferInfo );

		SDL_GPUShader *vs = CreateGpuShader( device, "sprite_vert", SDL_GPU_SHADERSTAGE_VERTEX, 0, 1 );
		SDL_GPUShader *fs = CreateGpuShader( device, "sprite_frag", SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 0 );
		if (vs && fs)
		{
			SDL_GPUVertexBufferDescription buffer;
			SDL_zero( buffer );
			buffer.pitch = sizeof(SpriteVertex);
			buffer.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
			SDL_GPUVertexAttribute attributes[3];
			SDL_zero( attributes );
			attributes[0].location = 0;
			attributes[0].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2;
			attributes[1].location = 1;
			attributes[1].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2;
			attributes[1].offset = 2 * sizeof(float);
			attributes[2].location = 2;
			attributes[2].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4;
			attributes[2].offset = 4 * sizeof(float);

			SDL_GPUColorTargetDescription target;
			SDL_zero( target );
			target.format = SDL_GetGPUSwapchainTextureFormat( device, window );
			target.blend_state.enable_blend = true;
			target.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
			target.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
			target.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
			target.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
			target.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
			target.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;

			SDL_GPUGraphicsPipelineCreateInfo pipelineInfo;
			SDL_zero( pipelineInfo );
			pipelineInfo.vertex_shader = vs;
			pipelineInfo.fragment_shader = fs;
			pipelineInfo.vertex_input_state.vertex_buffer_descriptions = &buffer;
			pipelineInfo.vertex_input_state.num_vertex_buffers = 1;
			pipelineInfo.vertex_input_state.vertex_attributes = attributes;
			pipelineInfo.vertex_input_state.num_vertex_attributes = 3;
			pipelineInfo.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
			pipelineInfo.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
			pipelineInfo.target_info.color_target_descriptions = &target;
			pipelineInfo.target_info.num_color_targets = 1;
			pipelineInfo.target_info.has_depth_stencil_target = true;
			pipelineInfo.target_info.depth_stencil_format = depthFormat;
			pipelineInfo.multisample_state.sample_count = sampleCount;
			spritePipeline = SDL_CreateGPUGraphicsPipeline( device, &pipelineInfo );
		}
		if (vs) SDL_ReleaseGPUShader( device, vs );
		if (fs) SDL_ReleaseGPUShader( device, fs );
		return atlasTexture && spriteBuffer && spriteTransfer && spritePipeline;
	}

	// A rectangle of the atlas, as Car.cpp's AddQuad: mirrored if revX, only the first part (w) of its width
	void AddSprite( float x1, float y1, float x2, float y2, int idx, int revX, float w )
	{
		float u1 = revX ? atlas_tx2[idx] : atlas_tx1[idx], v1 = atlas_ty1[idx];
		float u2 = revX ? atlas_tx1[idx] : atlas_tx2[idx], v2 = atlas_ty2[idx];
		if (w != 1.0f)
			u2 = u1 + (u2 - u1) * w;
#ifdef linux
		// Atlas.cpp counts v up from the bottom there, for OpenGL; GPU textures count down from the top
		v1 = 1.0f - v1;
		v2 = 1.0f - v2;
#endif
		AddRectangle( x1, y1, x2, y2, u1, v1, u2, v2, 0xffffff );
	}

	void AddRectangle( float x1, float y1, float x2, float y2, float u1, float v1, float u2, float v2, unsigned rgb )
	{
		if (spriteCount + 6 > MAX_SPRITE_VERTICES)
			return;
		float r = ((rgb >> 16) & 0xff) / 255.0f, g = ((rgb >> 8) & 0xff) / 255.0f, b = (rgb & 0xff) / 255.0f;
		SpriteVertex c[4] = { { x1, y1, u1, v1, r, g, b, 1 }, { x2, y1, u2, v1, r, g, b, 1 },
							  { x2, y2, u2, v2, r, g, b, 1 }, { x1, y2, u1, v2, r, g, b, 1 } };
		const int order[6] = { 0, 1, 2, 0, 2, 3 };
		for (int k = 0; k < 6; k++)
			sprites[spriteCount++] = c[order[k]];
	}

	// The cockpit, as the classic draws it (Car.cpp, DrawCockpit), from the game state
	void AddCockpit( const GameState &state, bool wide )
	{
		const PlayerView &p = state.player;
		bool league = state.race.super_league;
		float scaleX = width / (wide ? static_cast<float>(BASE_WIDTH_WIDESCREEN) : static_cast<float>(BASE_WIDTH_STANDARD));
		float scaleY = height / static_cast<float>(BASE_HEIGHT);
		float Wide = wide ? COCKPIT_WIDESCREEN_OFFSET : 0.0f;

		// The front wheels: turning, and moving up and down with the road
		float below = static_cast<float>(p.front_left_below_road >> 6);
		float X1 = (Wide + COCKPIT_WHEEL_LEFT_OFFSET) * 2 * scaleX, X2 = ((Wide + COCKPIT_WHEEL_LEFT_OFFSET) * 2 + 2 * COCKPIT_WHEEL_WIDTH) * scaleX;
		float Y1 = (480.0f - COCKPIT_WHEEL_HEIGHT * 2.4f - COCKPIT_WHEEL_BOTTOM_GAP * 2.4f) * scaleY - below * scaleY;
		float Y2 = (480.0f - COCKPIT_WHEEL_BOTTOM_GAP * 2.4f) * scaleY - below * scaleY;
		AddSprite( X1, Y1, X2, Y2, eWheel0 + (p.left_wheel_angle >> 16) % 6, 0, 1 );
		below = static_cast<float>(p.front_right_below_road >> 6);
		X1 = (Wide * 2.f + 640.f - COCKPIT_WHEEL_LEFT_OFFSET * 2.f - COCKPIT_WHEEL_WIDTH * 2) * scaleX;
		X2 = (Wide * 2.f + 640.f - COCKPIT_WHEEL_LEFT_OFFSET * 2.f) * scaleX;
		Y1 = (480.0f - COCKPIT_WHEEL_HEIGHT * 2.4f - COCKPIT_WHEEL_BOTTOM_GAP * 2.4f) * scaleY - below * scaleY;
		Y2 = (480.0f - COCKPIT_WHEEL_BOTTOM_GAP * 2.4f) * scaleY - below * scaleY;
		AddSprite( X1, Y1, X2, Y2, eWheel0 + (p.right_wheel_angle >> 16) % 6, 1, 1 );

		// The engine, and its flames while the boost is on: a frame every two game ticks (50 a second)
		int engineFrame = eEngine;
		if (p.boost_on)
		{
			const int engineframes[8] = { 0, 0, 0, 1, 2, 2, 2, 1 };
			long frame = static_cast<long>(DXUTGetTime() * 50.0) % 16;
			engineFrame = eEngineFlames0 + engineframes[frame >> 1];
		}
		if (wide)
		{
			AddSprite( 0.0f, COCKPIT_WLEFT_Y_OFFSET * 2.4f * scaleY, COCKPIT_WLEFT_X_OFFSET * 2.f * scaleX, 480.0f * scaleY,
					   league ? eCockpitWL2 : eCockpitWL, 0, 1 );
			AddSprite( (800.f - COCKPIT_WRIGHT_X_OFFSET) * scaleX, COCKPIT_WRIGHT_Y_OFFSET * 2.4f * scaleY, 800.f * scaleX, 480.0f * scaleY,
					   league ? eCockpitWR2 : eCockpitWR, 0, 1 );
		}
		AddSprite( (Wide + COCKPIT_ENGINE_X_OFFSET) * 2.0f * scaleX, COCKPIT_ENGINE_Y_OFFSET * 2.4f * scaleY,
				   (Wide + COCKPIT_ENGINE_X_OFFSET + COCKPIT_ENGINE_WIDTH) * 2.0f * scaleX, (COCKPIT_ENGINE_Y_OFFSET + COCKPIT_ENGINE_HEIGHT) * 2.4f * scaleY,
				   engineFrame, 0, 1 );
		AddSprite( (Wide + COCKPIT_TOP_X_OFFSET) * 2.f * scaleX, 0.0f, (Wide + COCKPIT_TOP_X_OFFSET + COCKPIT_TOP_WIDTH) * 2.f * scaleX,
				   COCKPIT_TOP_HEIGHT * 2.4f * scaleY, league ? eCockpitTop2 : eCockpitTop, 0, 1 );
		AddSprite( Wide * 2.f * scaleX, 0.0f, (Wide + COCKPIT_TOP_X_OFFSET) * 2.f * scaleX, COCKPIT_SIDE_HEIGHT * 2.4f * scaleY,
				   league ? eCockpitLeft2 : eCockpitLeft, 0, 1 );
		AddSprite( (Wide + COCKPIT_RIGHT_X_OFFSET) * 2.f * scaleX, 0.0f, (640.0f + Wide * 2.f) * scaleX, COCKPIT_SIDE_HEIGHT * 2.4f * scaleY,
				   league ? eCockpitRight2 : eCockpitRight, 0, 1 );
		AddSprite( Wide * 2 * scaleX, COCKPIT_SIDE_HEIGHT * 2.4f * scaleY, (640.0f + Wide * 2.f) * scaleX, 480.0f * scaleY,
				   league ? eCockpitBottom2 : eCockpitBottom, 0, 1 );

		// Damage: the crack along the top, and the holes
		if (p.damage)
		{
			float damage = static_cast<float>(p.damage);
			if (damage > COCKPIT_TOP_WIDTH) damage = COCKPIT_TOP_WIDTH;
			AddSprite( (Wide + COCKPIT_TOP_X_OFFSET) * 2.0f * scaleX, 0.0f, (Wide + COCKPIT_TOP_X_OFFSET + damage) * 2.0f * scaleX,
					   COCKPIT_DAMAGE_HEIGHT * 2.4f * scaleY, league ? eCracking2 : eCracking, 0, damage / COCKPIT_TOP_WIDTH );
		}
		for (long i = 0; i < p.holes; i++)
		{
			float holeX1 = (Wide + COCKPIT_HOLE_X_OFFSET + COCKPIT_HOLE_SPACING * i) * 2 * scaleX, holeX2 = holeX1 + COCKPIT_HOLE_WIDTH * 2.0f * scaleX;
			AddSprite( holeX1, 0.0f, holeX2, COCKPIT_DAMAGE_HEIGHT * 2.4f * scaleY, league ? eHole2 : eHole, 0, 1 );
		}

		// The speed bar: yellow, then orange from the top of the scale on
		long speed = p.speed;
		float filled = ((speed > COCKPIT_SPEEDBAR_MAX) ? (speed - COCKPIT_SPEEDBAR_MAX) : speed) / static_cast<float>(COCKPIT_SPEEDBAR_MAX) * COCKPIT_SPEEDBAR_WIDTH;
		float speedX1 = (Wide * 2.f + COCKPIT_SPEEDBAR_X_OFFSET) * scaleX, speedX2 = (Wide * 2.f + COCKPIT_SPEEDBAR_X_OFFSET + filled) * scaleX;
		float speedY1 = (480.0f - COCKPIT_SPEEDBAR_Y_OFFSET) * scaleY, speedY2 = (480.0f - COCKPIT_SPEEDBAR_Y_OFFSET + COCKPIT_SPEEDBAR_HEIGHT) * scaleY;
		AddRectangle( speedX1, speedY1, speedX2, speedY2, -1, 0, -1, 0, (speed > COCKPIT_SPEEDBAR_MAX) ? 0xffcc00 : 0xffff00 );
	}

	// The text, as the classic shows it (StuntCarRacer.cpp: RenderText, HandleTrackMenu,
	// HandleTrackPreview; the Linux positions, for DejaVu Sans), and the cockpit
	void BuildOverlay( const GameState &state )
	{
		textItemCount = 0;
		spriteCount = 0;
		statsFont.used = smallFont.used = largeFont.used = 0;

		bool wide = width * 2 >= height * 3;		// widescreen (800 x 480) rather than 640 x 480
		float textScale = width / (wide ? static_cast<float>(BASE_WIDTH_WIDESCREEN) : static_cast<float>(BASE_WIDTH_STANDARD));
		float H = static_cast<float>(height);
		SetFontSize( statsFont, height * 15 / 480 );
		SetFontSize( smallFont, static_cast<int>(15 * textScale) );
		SetFontSize( largeFont, static_cast<int>(25 * textScale) );
		float line = static_cast<float>(static_cast<int>(15 * textScale));		// the text helper's line spacing
		char name[100];

		// The frame stats (F5, --fps), as PlatformSwap draws them for OpenGL
		if (FrameStatsOn())
		{
			char text[200];
			float x = 12.0f * height / 480;
			Narrow( FrameStatsRates(), text, sizeof(text) );
			AddText( statsFont, x, 0.0f, YELLOW, "%s", text );
			Narrow( FrameStatsDisplay(), text, sizeof(text) );
			AddText( statsFont, x, static_cast<float>(statsFont.size), YELLOW, "%s", text );
		}

		float x = static_cast<float>(static_cast<int>((2 + (wide ? 10 : 0)) * textScale));
		Narrow( state.race.track == NO_TRACK ? L"None" : GetTrackName( state.race.track ), name, sizeof(name) );
		switch (state.race.mode)
		{
			case 0:		// TRACK_MENU
			{
				float y = static_cast<float>(static_cast<int>(15 * 8 * textScale));
				AddText( smallFont, x, y, YELLOW, "Choose track :-" );
				for (long i = 0; i < NUM_TRACKS; i++)
				{
					char track[100];
					Narrow( GetTrackName( i ), track, sizeof(track) );
					AddText( smallFont, x, y + line * (i + 1), YELLOW, "'%ld' -  %s", i + 1, track );
				}
				y = static_cast<float>(static_cast<int>(H - 15 * 8 * textScale));
				AddText( smallFont, x, y, YELLOW, "Current track - %s.  Press 'S' to select, Escape to quit", name );
				AddText( smallFont, x, y + line, YELLOW, "'L' to switch Super League On/Off" );
				break;
			}
			case 1:		// TRACK_PREVIEW
			{
				float y = static_cast<float>(static_cast<int>(H - 15 * 9 * textScale));
				AddText( smallFont, x, y, YELLOW, "Selected track - %s.  Press 'S' to start game", name );
				AddText( smallFont, x, y + line, YELLOW, "'M' for track menu, Escape to quit" );
				AddText( smallFont, x, y + 2 * line, YELLOW, "(Press F4 to change scenery, F9 / F10 to adjust frame rate)" );
				y = static_cast<float>(static_cast<int>(H - 15 * 6 * textScale));
				AddText( smallFont, x, y, YELLOW, "Keyboard controls during game :-" );
				AddText( smallFont, x, y + line, YELLOW, "  Arrow left = Steer left, Arrow right = Steer right, Space = Accelerate, Arrow Down = Brake" );
				AddText( smallFont, x, y + 2 * line, YELLOW, "  R = Point car in opposite direction, P = Pause, O = Unpause" );
				AddText( smallFont, x, y + 3 * line, YELLOW, "  M = Back to track menu, Escape = Quit" );
				break;
			}
			default:	// GAME_IN_PROGRESS, GAME_OVER
			{
				if (!state.camera.outside)
					AddCockpit( state, wide );
				float centre = static_cast<float>(static_cast<int>((250 + (wide ? 80 : 0)) * textScale));
				double now = DXUTGetTime();

				// The opponent's name for four seconds at the start
				if ((now - state.race.start_time) < 4.0 && state.opponent.id != NO_OPPONENT_ID)
				{
					Narrow( opponentNames[state.opponent.id], name, sizeof(name) );
					AddText( smallFont, centre, static_cast<float>(static_cast<int>(H - 15 * 20 * textScale)), YELLOW, "Opponent: %s", name );
				}

				// The dashboard: lap, boost, and how far the opponent is ahead or behind
				float scaleY = H / BASE_HEIGHT;
				char lap[24] = "  ";
				if (state.player.lap > 0)
					snprintf( lap, sizeof(lap), "%ld", state.player.lap );
				long distance = state.opponent.distance;
				AddText( smallFont, static_cast<float>(static_cast<int>((75 + (wide ? 80 : 0)) * textScale)),
						 static_cast<float>(static_cast<int>((BASE_HEIGHT - 52.0f) * scaleY)), BLACK, "L%s        B%02ld", lap, state.player.boost_left );
				AddText( smallFont, static_cast<float>(static_cast<int>(((distance >= 0 ? 69 : 76) + (wide ? 80 : 0)) * textScale)),
						 static_cast<float>(static_cast<int>((BASE_HEIGHT - 29.0f) * scaleY)), BLACK, "         %+05ld", distance );

				// The end of the race: won or lost, flashing, for six seconds, then GAME OVER
				if (state.race.finished)
				{
					double endTime = state.race.end_time;
					bool gameOver = (state.race.mode == 3);
					if (endTime == 0.0)
						endTime = now;
					if ((now - endTime) > 6.0)
						gameOver = true;
					double since = now - endTime;
					if (gameOver)
					{
						AddText( largeFont, centre, static_cast<float>(static_cast<int>(H - 25 * 13 * textScale)), WHITE, "GAME OVER" );
						AddText( largeFont, static_cast<float>(static_cast<int>((132 + (wide ? 80 : 0)) * textScale)),
								 static_cast<float>(static_cast<int>(H - 25 * 11 * textScale)), WHITE, "Press 'M' for track menu" );
					}
					else
					{
						int colour = (since - static_cast<long>(since)) < 0.5 ? WHITE : BLACK;
						AddText( largeFont, centre, static_cast<float>(static_cast<int>(H - 25 * 12 * textScale)), colour,
								 state.race.won ? "RACE WON" : "RACE LOST" );
					}
				}
				break;
			}
		}
	}

	void UploadSprites( SDL_GPUCommandBuffer *cmd )
	{
		if (!spriteCount)
			return;
		Uint32 size = spriteCount * sizeof(SpriteVertex);
		memcpy( SDL_MapGPUTransferBuffer( device, spriteTransfer, true ), sprites, size );
		SDL_UnmapGPUTransferBuffer( device, spriteTransfer );
		SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass( cmd );
		SDL_GPUTransferBufferLocation from = { spriteTransfer, 0 };
		SDL_GPUBufferRegion to = { spriteBuffer, 0, size };
		SDL_UploadToGPUBuffer( copy, &from, &to, true );
		SDL_EndGPUCopyPass( copy );
	}

	void DrawSprites( SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *pass )
	{
		if (!spriteCount)
			return;
		float m[16];
		PixelsToClip( m, width, height );
		SDL_BindGPUGraphicsPipeline( pass, spritePipeline );
		SDL_PushGPUVertexUniformData( cmd, 0, m, sizeof(m) );
		SDL_GPUTextureSamplerBinding binding = { atlasTexture, sampler };
		SDL_BindGPUFragmentSamplers( pass, 0, &binding, 1 );
		SDL_GPUBufferBinding vb = { spriteBuffer, 0 };
		SDL_BindGPUVertexBuffers( pass, 0, &vb, 1 );
		SDL_DrawGPUPrimitives( pass, spriteCount, 1, 0, 0 );
	}

	void DrawFrame( const GameState &state, double fraction )
	{
		ApplySwapInterval();
		UpdateTrack( state );
		UpdateCar( state.race.super_league );

		SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer( device );
		if (!cmd)
			return;
		SDL_GPUTexture *target = NULL;
		Uint32 w = 0, h = 0;
		if (!SDL_WaitAndAcquireGPUSwapchainTexture( cmd, window, &target, &w, &h ) || !target)
		{
			SDL_SubmitGPUCommandBuffer( cmd );		// the window is hidden or minimised
			return;
		}
		width = static_cast<int>(w);
		height = static_cast<int>(h);
		UpdateTargets( w, h );

		// The cockpit, dashboard and text: built, then copied to the GPU before the picture is drawn
		BuildOverlay( state );
		TextDraw draws[64];
		int textDraws = UploadText( cmd, draws, 64 );
		UploadSprites( cmd );

		ScenePoses poses = PosesFor( state, fraction );
		glm::mat4 projection = Projection( kPi / 4, static_cast<float>(width) / height, NEAR_Z, FAR_Z );
		glm::mat4 viewProjection = projection * poses.view;
		glm::mat4 turnOnly = projection * glm::mat4( glm::mat3( poses.view ) );	// the view without moving the camera
		glm::mat4 clipToDirection = glm::inverse( turnOnly );
		glm::vec3 camera = glm::vec3( glm::inverse( poses.view )[3] );

		const glm::mat4 identity( 1.0f );
		Caster casters[3];
		int casterCount = 0;
		if (state.race.track >= 0 && track.buffer)
		{
			casters[casterCount].mesh = &track;
			casters[casterCount++].model = identity;
		}
		bool showOpponent = poses.racing || state.race.mode == 1;		// TRACK_PREVIEW shows the opponent
		glm::mat4 opponentModel = CarMatrix( identity, poses.opponent, OPPONENT_LIFT );
		glm::mat4 playerModel = CarMatrix( identity, poses.player, PLAYER_LIFT );
		if (showOpponent)
		{
			casters[casterCount].mesh = &car;
			casters[casterCount++].model = opponentModel;
		}
		if (poses.racing)
		{
			casters[casterCount].mesh = &car;
			casters[casterCount++].model = playerModel;
		}

		// The shadow maps: the near one centred a little ahead of the camera, along the ground
		glm::vec4 ahead = clipToDirection * glm::vec4( 0.0f, 0.0f, 0.5f, 1.0f );
		glm::vec3 forward = glm::vec3( ahead ) / ahead.w;
		forward -= glm::vec3( UP ) * glm::dot( forward, glm::vec3( UP ) );
		float forwardLength = glm::length( forward );
		forward = forwardLength > 1e-4f ? forward / forwardLength : glm::vec3( 0.0f );
		glm::mat4 sunNear = SunMatrix( camera + forward * (SHADOW_NEAR_HALF * 0.6f), SHADOW_NEAR_HALF, SHADOW_NEAR_DEPTH, SHADOW_NEAR_SIZE );
		glm::mat4 sunFar = SunMatrix( TRACK_CENTRE, SHADOW_FAR_HALF, SHADOW_FAR_DEPTH, SHADOW_FAR_SIZE );
		DrawShadowMap( cmd, shadowNearMap, sunNear, casters, casterCount );
		DrawShadowMap( cmd, shadowFarMap, sunFar, casters, casterCount );

		SDL_GPUColorTargetInfo colour;
		SDL_zero( colour );
		colour.load_op = SDL_GPU_LOADOP_CLEAR;
		colour.clear_color.a = 1.0f;
		if (msaaTexture)
		{
			colour.texture = msaaTexture;
			colour.store_op = SDL_GPU_STOREOP_RESOLVE;
			colour.resolve_texture = target;
			colour.cycle = true;
		}
		else
		{
			colour.texture = target;
			colour.store_op = SDL_GPU_STOREOP_STORE;
		}
		SDL_GPUDepthStencilTargetInfo depth;
		SDL_zero( depth );
		depth.texture = depthTexture;
		depth.clear_depth = 0.0f;					// reversed depth: 0 is the far plane
		depth.load_op = SDL_GPU_LOADOP_CLEAR;
		depth.store_op = SDL_GPU_STOREOP_DONT_CARE;
		depth.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
		depth.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
		depth.cycle = true;
		SDL_GPURenderPass *pass = SDL_BeginGPURenderPass( cmd, &colour, 1, &depth );

		// The sky and the haze, for all the fragment shaders: pushed once, used by every draw after
		AtmosphereUniforms atmosphere;
		atmosphere.clipToDirection = clipToDirection;
		atmosphere.camera = glm::vec4( camera, 1.0f );
		atmosphere.up = UP;
		atmosphere.sun = SUN_DIRECTION;
		atmosphere.haze = glm::vec4( HAZE, HAZE_DISTANCE );
		// seconds, for the clouds' drift; wrapped (at a point where they're out of sight) to keep the float precise
		atmosphere.zenith = glm::vec4( ZENITH, static_cast<float>( SDL_GetTicks() % 3600000 ) / 1000.0f );
		atmosphere.shadowNear = sunNear;
		atmosphere.shadowFar = sunFar;
		atmosphere.light = LIGHT;
		SDL_PushGPUFragmentUniformData( cmd, 0, &atmosphere, sizeof(atmosphere) );

		DrawMesh( cmd, pass, skyPipeline, sky, identity, identity, false );
		DrawMesh( cmd, pass, groundPipeline, ground, viewProjection, identity, true );
		if (state.race.track >= 0)
			DrawMesh( cmd, pass, trackPipeline, track, viewProjection, identity, true );
		if (showOpponent)
			DrawMesh( cmd, pass, solidPipeline, car, viewProjection, opponentModel, true );
		if (poses.racing && state.camera.outside)
			DrawMesh( cmd, pass, solidPipeline, car, viewProjection, playerModel, true );

		DrawSprites( cmd, pass );
		DrawText( cmd, pass, draws, textDraws );
		SDL_EndGPURenderPass( pass );
		SDL_SubmitGPUCommandBuffer( cmd );
	}
};

}

IRenderer *CreateGpuRenderer( void )
{
	return new GpuRenderer();
}
