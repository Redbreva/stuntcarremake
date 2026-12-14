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
#include "render/IRenderer.h"
#include "platform/window.h"
#include "platform/frame_stats.h"

namespace {

const float SKY[4] = { 0.45f, 0.65f, 0.95f, 1.0f };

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

// A UTF-8 copy of a short wide string (the frame stats lines are plain ASCII)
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
	SDL_GPUSampler *sampler;
	SDL_GPUBuffer *vertexBuffer, *indexBuffer;
	SDL_GPUTransferBuffer *transfer;
	Uint32 vertexCapacity, indexCapacity;	// in vertices and indices
	TTF_TextEngine *textEngine;
	TTF_Font *font;
	int fontSize;
	TTF_Text *statsLines[2];
	int width, height;
	int swapInterval;						// the one the swapchain has

	GpuRenderer() : window( NULL ), device( NULL ), textPipeline( NULL ), sampler( NULL ),
		vertexBuffer( NULL ), indexBuffer( NULL ), transfer( NULL ), vertexCapacity( 0 ), indexCapacity( 0 ),
		textEngine( NULL ), font( NULL ), fontSize( 0 ), width( 800 ), height( 480 ), swapInterval( -1 )
	{
		statsLines[0] = statsLines[1] = NULL;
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

		if (!CreateTextPipeline())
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
		SDL_GetWindowSizeInPixels( window, &width, &height );
		return textEngine != NULL;
	}

	void Destroy( void )
	{
		if (!device)
			return;
		SDL_WaitForGPUIdle( device );
		for (int i = 0; i < 2; i++)
			if (statsLines[i]) TTF_DestroyText( statsLines[i] );
		if (font) TTF_CloseFont( font );
		if (textEngine) TTF_DestroyGPUTextEngine( textEngine );
		if (transfer) SDL_ReleaseGPUTransferBuffer( device, transfer );
		if (vertexBuffer) SDL_ReleaseGPUBuffer( device, vertexBuffer );
		if (indexBuffer) SDL_ReleaseGPUBuffer( device, indexBuffer );
		if (sampler) SDL_ReleaseGPUSampler( device, sampler );
		if (textPipeline) SDL_ReleaseGPUGraphicsPipeline( device, textPipeline );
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
	void UpdateFont( void )
	{
		int size = height * 15 / 480;
		if (size < 6) size = 6;
		if (font && size == fontSize)
			return;
		for (int i = 0; i < 2; i++)
			if (statsLines[i]) { TTF_DestroyText( statsLines[i] ); statsLines[i] = NULL; }
		if (font)
			TTF_CloseFont( font );
		font = TTF_OpenFont( "DejaVuSans-Bold.ttf", static_cast<float>(size) );
		fontSize = size;
		if (font)
			for (int i = 0; i < 2; i++)
				statsLines[i] = TTF_CreateText( textEngine, font, "", 0 );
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
		SDL_GPUTexture *atlas;
		Uint32 firstIndex, indices;
		Sint32 vertexOffset;
	};

	// Put the text lines' vertices into the GPU buffers, for DrawText. Returns how many draws.
	int UploadText( SDL_GPUCommandBuffer *cmd, TTF_Text **lines, const float (*origins)[2], int count,
					TextDraw *draws, int maxDraws )
	{
		Uint32 vertices = 0, indices = 0;
		for (int i = 0; i < count; i++)
			for (TTF_GPUAtlasDrawSequence *s = lines[i] ? TTF_GetGPUTextDrawData( lines[i] ) : NULL; s; s = s->next)
				vertices += s->num_vertices, indices += s->num_indices;
		if (!vertices || !Reserve( vertices, indices ))
			return 0;

		char *map = static_cast<char *>(SDL_MapGPUTransferBuffer( device, transfer, true ));
		TextVertex *v = reinterpret_cast<TextVertex *>(map);
		Uint32 *ix = reinterpret_cast<Uint32 *>(map + vertexCapacity * sizeof(TextVertex));
		Uint32 vertexAt = 0, indexAt = 0;
		int n = 0;
		for (int i = 0; i < count; i++)
			for (TTF_GPUAtlasDrawSequence *s = lines[i] ? TTF_GetGPUTextDrawData( lines[i] ) : NULL; s && n < maxDraws; s = s->next)
			{
				for (int k = 0; k < s->num_vertices; k++)
				{
					// SDL_ttf's y goes up from the top of the text
					v[vertexAt + k].x = origins[i][0] + s->xy[k].x;
					v[vertexAt + k].y = origins[i][1] - s->xy[k].y;
					v[vertexAt + k].u = s->uv[k].x;
					v[vertexAt + k].v = s->uv[k].y;
				}
				for (int k = 0; k < s->num_indices; k++)
					ix[indexAt + k] = static_cast<Uint32>(s->indices[k]);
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

	void DrawText( SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *pass, const TextDraw *draws, int count,
				   const float colour[4] )
	{
		if (!count)
			return;
		float m[16];
		PixelsToClip( m, width, height );
		SDL_BindGPUGraphicsPipeline( pass, textPipeline );
		SDL_PushGPUVertexUniformData( cmd, 0, m, sizeof(m) );
		SDL_PushGPUFragmentUniformData( cmd, 0, colour, 4 * sizeof(float) );
		SDL_GPUBufferBinding vb = { vertexBuffer, 0 };
		SDL_GPUBufferBinding ib = { indexBuffer, 0 };
		SDL_BindGPUVertexBuffers( pass, 0, &vb, 1 );
		SDL_BindGPUIndexBuffer( pass, &ib, SDL_GPU_INDEXELEMENTSIZE_32BIT );
		for (int i = 0; i < count; i++)
		{
			SDL_GPUTextureSamplerBinding binding = { draws[i].atlas, sampler };
			SDL_BindGPUFragmentSamplers( pass, 0, &binding, 1 );
			SDL_DrawGPUIndexedPrimitives( pass, draws[i].indices, 1, draws[i].firstIndex, draws[i].vertexOffset, 0 );
		}
	}

	void DrawFrame( const GameState &, double )
	{
		ApplySwapInterval();
		UpdateFont();

		SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer( device );
		if (!cmd)
			return;
		SDL_GPUTexture *target = NULL;
		Uint32 targetWidth = 0, targetHeight = 0;
		if (!SDL_WaitAndAcquireGPUSwapchainTexture( cmd, window, &target, &targetWidth, &targetHeight ) || !target)
		{
			SDL_SubmitGPUCommandBuffer( cmd );		// the window is hidden or minimised
			return;
		}
		width = static_cast<int>(targetWidth);
		height = static_cast<int>(targetHeight);

		// The frame stats (F5, --fps), as PlatformSwap draws them for OpenGL
		TextDraw draws[16];
		int textDraws = 0;
		if (FrameStatsOn() && statsLines[0])
		{
			char text[200];
			Narrow( FrameStatsRates(), text, sizeof(text) );
			TTF_SetTextString( statsLines[0], text, 0 );
			Narrow( FrameStatsDisplay(), text, sizeof(text) );
			TTF_SetTextString( statsLines[1], text, 0 );
			float x = 12.0f * height / 480;
			float origins[2][2] = { { x, 0.0f }, { x, static_cast<float>(fontSize) } };
			textDraws = UploadText( cmd, statsLines, origins, 2, draws, 16 );
		}

		SDL_GPUColorTargetInfo colour;
		SDL_zero( colour );
		colour.texture = target;
		colour.clear_color.r = SKY[0];
		colour.clear_color.g = SKY[1];
		colour.clear_color.b = SKY[2];
		colour.clear_color.a = SKY[3];
		colour.load_op = SDL_GPU_LOADOP_CLEAR;
		colour.store_op = SDL_GPU_STOREOP_STORE;
		SDL_GPURenderPass *pass = SDL_BeginGPURenderPass( cmd, &colour, 1, NULL );
		const float yellow[4] = { 1.0f, 1.0f, 0.0f, 1.0f };
		DrawText( cmd, pass, draws, textDraws, yellow );
		SDL_EndGPURenderPass( pass );
		SDL_SubmitGPUCommandBuffer( cmd );
	}
};

}

IRenderer *CreateGpuRenderer( void )
{
	return new GpuRenderer();
}
