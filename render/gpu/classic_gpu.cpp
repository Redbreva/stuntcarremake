/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Redbreva
 *
 * Part of Stunt Car Racer Remake, licensed under the GNU Lesser General
 * Public License v3 or later. See LICENSE and THIRD-PARTY.md.
 */

// See classic_gpu.h

#include <string.h>
#include <map>
#include <vector>
#include "dxstdafx.h"			// OpenGL, and SDL 3 with the note on "linux"
#include "render/gpu/gpu_device.h"
#include "render/gpu/classic_gpu.h"
#include "platform/window.h"

namespace {

struct ClassicVertex
{
	float position[4];
	Uint8 colour[4];
	float uv[2];
};

// What OpenGL would draw a set of triangles with
struct DrawState
{
	bool depth;				// depth test, and depth written: the game changes them together
	bool blend, alphaTest;
	bool smoothEdges;		// GL_MULTISAMPLE, which the cockpit turns off
	SDL_GPUCullMode cull;
	SDL_GPUFrontFace front;
	GLuint texture;			// 0 for none
	glm::mat4 matrix;		// to clip space
	GLint viewport[4];		// from the bottom left
};

struct Draw
{
	DrawState state;
	Uint32 first, count;
};

bool started = false;
std::vector<ClassicVertex> vertices;
std::vector<Draw> draws;

SDL_GPUDevice *device = NULL;
SDL_Window *window = NULL;
SDL_GPUTextureFormat colourFormat, depthFormat;
SDL_GPUSampleCount sampleCount;
SDL_GPUShader *vertexShader = NULL, *fragmentShader = NULL;
std::map<int, SDL_GPUGraphicsPipeline *> pipelines;		// made when first needed
std::map<GLuint, SDL_GPUTexture *> textures;			// copies of OpenGL's, by its numbers; 0 is plain white
SDL_GPUSampler *sampler = NULL;
SDL_GPUBuffer *vertexBuffer = NULL;
SDL_GPUTransferBuffer *vertexTransfer = NULL;
Uint32 vertexCapacity = 0;
SDL_GPUTexture *msaaTexture = NULL, *depthTexture = NULL;	// for the window's size
Uint32 targetWidth = 0, targetHeight = 0;

void Check( bool worked, const char *what )
{
	if (worked)
		return;
	printf( "The classic renderer can't make %s: %s\n", what, SDL_GetError() );
	exit( 1 );
}

DrawState ReadState( void )
{
	DrawState s;
	s.depth = glIsEnabled( GL_DEPTH_TEST );
	s.blend = glIsEnabled( GL_BLEND );
	s.alphaTest = glIsEnabled( GL_ALPHA_TEST );
	s.smoothEdges = glIsEnabled( GL_MULTISAMPLE );

	s.cull = SDL_GPU_CULLMODE_NONE;
	if (glIsEnabled( GL_CULL_FACE ))
	{
		GLint face;
		glGetIntegerv( GL_CULL_FACE_MODE, &face );
		s.cull = (face == GL_FRONT) ? SDL_GPU_CULLMODE_FRONT : SDL_GPU_CULLMODE_BACK;
	}
	GLint front;
	glGetIntegerv( GL_FRONT_FACE, &front );
	s.front = (front == GL_CW) ? SDL_GPU_FRONTFACE_CLOCKWISE : SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;

	GLint texture = 0;
	if (glIsEnabled( GL_TEXTURE_2D ))
		glGetIntegerv( GL_TEXTURE_BINDING_2D, &texture );
	s.texture = static_cast<GLuint>(texture);

	// OpenGL's clip space has depths from -w to w, the GPU's from 0 to w
	glm::mat4 projection, modelView, depths( 1.0f );
	glGetFloatv( GL_PROJECTION_MATRIX, glm::value_ptr( projection ) );
	glGetFloatv( GL_MODELVIEW_MATRIX, glm::value_ptr( modelView ) );
	depths[2][2] = 0.5f;
	depths[3][2] = 0.5f;
	s.matrix = depths * projection * modelView;
	glGetIntegerv( GL_VIEWPORT, s.viewport );
	return s;
}

bool SameState( const DrawState &a, const DrawState &b )
{
	return a.depth == b.depth && a.blend == b.blend && a.alphaTest == b.alphaTest && a.smoothEdges == b.smoothEdges &&
		a.cull == b.cull && a.front == b.front && a.texture == b.texture && a.matrix == b.matrix &&
		!memcmp( a.viewport, b.viewport, sizeof(a.viewport) );
}

// One of OpenGL's arrays (glVertexPointer, glColorPointer, glTexCoordPointer), where it is now
struct Array
{
	const char *data;		// NULL if it's off
	GLint size, stride;

	Array( GLenum array, GLenum pointerName, GLenum sizeName, GLenum strideName, int elementSize ) : data( NULL ), size( 0 ), stride( 0 )
	{
		if (!glIsEnabled( array ))
			return;
		GLvoid *pointer;
		glGetPointerv( pointerName, &pointer );
		data = static_cast<const char *>(pointer);
		glGetIntegerv( sizeName, &size );
		glGetIntegerv( strideName, &stride );
		if (stride == 0)
			stride = size * elementSize;
	}
};

SDL_GPUTexture *MakeTexture( SDL_GPUTextureFormat format, SDL_GPUTextureUsageFlags usage, Uint32 w, Uint32 h, SDL_GPUSampleCount samples )
{
	SDL_GPUTextureCreateInfo info;
	SDL_zero( info );
	info.type = SDL_GPU_TEXTURETYPE_2D;
	info.format = format;
	info.usage = usage;
	info.width = w;
	info.height = h;
	info.layer_count_or_depth = 1;
	info.num_levels = 1;
	info.sample_count = samples;
	SDL_GPUTexture *texture = SDL_CreateGPUTexture( device, &info );
	Check( texture != NULL, "a texture" );
	return texture;
}

// Copy a texture from OpenGL, if it isn't there already
void UpdateTexture( SDL_GPUCopyPass *copy, GLuint id )
{
	if (textures.count( id ))
		return;

	GLint w = 1, h = 1;
	std::vector<Uint8> pixels( 4, 255 );
	if (id != 0)
	{
		GLint bound;
		glGetIntegerv( GL_TEXTURE_BINDING_2D, &bound );
		glBindTexture( GL_TEXTURE_2D, id );
		glGetTexLevelParameteriv( GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &w );
		glGetTexLevelParameteriv( GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &h );
		if (w < 1 || h < 1)
			w = h = 1;		// an empty texture
		pixels.assign( static_cast<size_t>(w) * h * 4, 255 );
		glGetTexImage( GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data() );
		glBindTexture( GL_TEXTURE_2D, static_cast<GLuint>(bound) );
	}

	SDL_GPUTexture *texture = MakeTexture( SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, SDL_GPU_TEXTUREUSAGE_SAMPLER, w, h, SDL_GPU_SAMPLECOUNT_1 );
	SDL_GPUTransferBufferCreateInfo info;
	SDL_zero( info );
	info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
	info.size = static_cast<Uint32>(pixels.size());
	SDL_GPUTransferBuffer *transfer = SDL_CreateGPUTransferBuffer( device, &info );
	Check( transfer != NULL, "a texture" );
	void *to = SDL_MapGPUTransferBuffer( device, transfer, false );
	Check( to != NULL, "a texture" );
	memcpy( to, pixels.data(), pixels.size() );
	SDL_UnmapGPUTransferBuffer( device, transfer );

	SDL_GPUTextureTransferInfo source;
	SDL_zero( source );
	source.transfer_buffer = transfer;
	SDL_GPUTextureRegion region;
	SDL_zero( region );
	region.texture = texture;
	region.w = w;
	region.h = h;
	region.d = 1;
	SDL_UploadToGPUTexture( copy, &source, &region, false );
	SDL_ReleaseGPUTransferBuffer( device, transfer );
	textures[id] = texture;
}

void ReleaseVertexBuffers( void )
{
	if (vertexBuffer) SDL_ReleaseGPUBuffer( device, vertexBuffer );
	if (vertexTransfer) SDL_ReleaseGPUTransferBuffer( device, vertexTransfer );
	vertexBuffer = NULL;
	vertexTransfer = NULL;
	vertexCapacity = 0;
}

// The picture's vertices and textures
void Upload( SDL_GPUCommandBuffer *cmd )
{
	Uint32 count = static_cast<Uint32>(vertices.size());
	if (count > vertexCapacity)
	{
		ReleaseVertexBuffers();
		vertexCapacity = count * 3 / 2;
		SDL_GPUBufferCreateInfo info;
		SDL_zero( info );
		info.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
		info.size = vertexCapacity * sizeof(ClassicVertex);
		vertexBuffer = SDL_CreateGPUBuffer( device, &info );
		SDL_GPUTransferBufferCreateInfo transferInfo;
		SDL_zero( transferInfo );
		transferInfo.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
		transferInfo.size = info.size;
		vertexTransfer = SDL_CreateGPUTransferBuffer( device, &transferInfo );
		Check( vertexBuffer && vertexTransfer, "its vertex buffer" );
	}

	SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass( cmd );
	if (count > 0)
	{
		void *to = SDL_MapGPUTransferBuffer( device, vertexTransfer, true );
		Check( to != NULL, "its vertices" );
		memcpy( to, vertices.data(), count * sizeof(ClassicVertex) );
		SDL_UnmapGPUTransferBuffer( device, vertexTransfer );
		SDL_GPUTransferBufferLocation source = { vertexTransfer, 0 };
		SDL_GPUBufferRegion region = { vertexBuffer, 0, static_cast<Uint32>(count * sizeof(ClassicVertex)) };
		SDL_UploadToGPUBuffer( copy, &source, &region, true );
	}
	for (size_t i = 0; i < draws.size(); i++)
		UpdateTexture( copy, draws[i].state.texture );
	SDL_EndGPUCopyPass( copy );
}

SDL_GPUGraphicsPipeline *Pipeline( const DrawState &s, bool scene )
{
	int key = (s.depth ? 1 : 0) + (s.blend ? 2 : 0) + (scene ? 4 : 0) + (s.front == SDL_GPU_FRONTFACE_CLOCKWISE ? 8 : 0) + 16 * static_cast<int>(s.cull);
	if (pipelines.count( key ))
		return pipelines[key];

	SDL_GPUVertexBufferDescription buffer;
	SDL_zero( buffer );
	buffer.pitch = sizeof(ClassicVertex);
	buffer.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
	SDL_GPUVertexAttribute attributes[3];
	SDL_zero( attributes );
	attributes[0].location = 0;
	attributes[0].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4;
	attributes[0].offset = offsetof( ClassicVertex, position );
	attributes[1].location = 1;
	attributes[1].format = SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM;
	attributes[1].offset = offsetof( ClassicVertex, colour );
	attributes[2].location = 2;
	attributes[2].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2;
	attributes[2].offset = offsetof( ClassicVertex, uv );

	SDL_GPUColorTargetDescription target;
	SDL_zero( target );
	target.format = colourFormat;
	target.blend_state.enable_blend = s.blend;
	target.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
	target.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
	target.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
	target.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
	target.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
	target.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
	// The window has no alpha in OpenGL: leave it solid
	target.blend_state.enable_color_write_mask = true;
	target.blend_state.color_write_mask = SDL_GPU_COLORCOMPONENT_R | SDL_GPU_COLORCOMPONENT_G | SDL_GPU_COLORCOMPONENT_B;

	SDL_GPUGraphicsPipelineCreateInfo info;
	SDL_zero( info );
	info.vertex_shader = vertexShader;
	info.fragment_shader = fragmentShader;
	info.vertex_input_state.vertex_buffer_descriptions = &buffer;
	info.vertex_input_state.num_vertex_buffers = 1;
	info.vertex_input_state.vertex_attributes = attributes;
	info.vertex_input_state.num_vertex_attributes = 3;
	info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
	info.rasterizer_state.cull_mode = s.cull;
	info.rasterizer_state.front_face = s.front;
	info.rasterizer_state.enable_depth_clip = true;
	info.target_info.color_target_descriptions = &target;
	info.target_info.num_color_targets = 1;
	if (scene)
	{
		info.multisample_state.sample_count = sampleCount;
		info.depth_stencil_state.enable_depth_test = s.depth;
		info.depth_stencil_state.enable_depth_write = s.depth;
		info.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;		// OpenGL's GL_LESS
		info.target_info.has_depth_stencil_target = true;
		info.target_info.depth_stencil_format = depthFormat;
	}
	SDL_GPUGraphicsPipeline *pipeline = SDL_CreateGPUGraphicsPipeline( device, &info );
	Check( pipeline != NULL, "a pipeline" );
	pipelines[key] = pipeline;
	return pipeline;
}

void ReleaseTargets( void )
{
	if (msaaTexture) SDL_ReleaseGPUTexture( device, msaaTexture );
	if (depthTexture) SDL_ReleaseGPUTexture( device, depthTexture );
	msaaTexture = depthTexture = NULL;
}

void UpdateTargets( Uint32 w, Uint32 h )
{
	if (depthTexture && w == targetWidth && h == targetHeight)
		return;
	ReleaseTargets();
	depthTexture = MakeTexture( depthFormat, SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET, w, h, sampleCount );
	if (sampleCount != SDL_GPU_SAMPLECOUNT_1)
		msaaTexture = MakeTexture( colourFormat, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET, w, h, sampleCount );
	targetWidth = w;
	targetHeight = h;
}

void DrawRange( SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *pass, size_t from, size_t to, bool scene )
{
	if (from == to)
		return;
	SDL_GPUBufferBinding binding = { vertexBuffer, 0 };
	SDL_BindGPUVertexBuffers( pass, 0, &binding, 1 );
	for (size_t i = from; i < to; i++)
	{
		const DrawState &s = draws[i].state;
		SDL_BindGPUGraphicsPipeline( pass, Pipeline( s, scene ) );
		SDL_GPUViewport viewport = { static_cast<float>(s.viewport[0]), static_cast<float>(static_cast<int>(targetHeight) - s.viewport[1] - s.viewport[3]),
									 static_cast<float>(s.viewport[2]), static_cast<float>(s.viewport[3]), 0.0f, 1.0f };
		SDL_SetGPUViewport( pass, &viewport );
		SDL_GPUTextureSamplerBinding texture = { textures[s.texture], sampler };
		SDL_BindGPUFragmentSamplers( pass, 0, &texture, 1 );
		SDL_PushGPUVertexUniformData( cmd, 0, glm::value_ptr( s.matrix ), sizeof(s.matrix) );
		float options[4] = { s.alphaTest ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f };
		SDL_PushGPUFragmentUniformData( cmd, 0, options, sizeof(options) );
		SDL_DrawGPUPrimitives( pass, draws[i].count, 1, draws[i].first, 0 );
	}
}

}

void ClassicDrawArrays( GLenum mode, GLint first, GLsizei count )
{
	if (!started)
	{
		glDrawArrays( mode, first, count );
		return;
	}

	Array position( GL_VERTEX_ARRAY, GL_VERTEX_ARRAY_POINTER, GL_VERTEX_ARRAY_SIZE, GL_VERTEX_ARRAY_STRIDE, sizeof(float) );
	Array colour( GL_COLOR_ARRAY, GL_COLOR_ARRAY_POINTER, GL_COLOR_ARRAY_SIZE, GL_COLOR_ARRAY_STRIDE, 1 );
	Array uv( GL_TEXTURE_COORD_ARRAY, GL_TEXTURE_COORD_ARRAY_POINTER, GL_TEXTURE_COORD_ARRAY_SIZE, GL_TEXTURE_COORD_ARRAY_STRIDE, sizeof(float) );
	if (!position.data || count < 3)
		return;

	// The vertices in the order that makes separate triangles (the classic draws nothing else)
	std::vector<int> order;
	switch (mode)
	{
	case GL_TRIANGLES:
		for (int i = 0; i + 2 < count; i += 3)
			for (int k = 0; k < 3; k++)
				order.push_back( i + k );
		break;
	case GL_TRIANGLE_STRIP:
		for (int i = 0; i + 2 < count; i++)
		{
			// every other triangle of a strip goes round the other way
			order.push_back( (i & 1) ? i + 1 : i );
			order.push_back( (i & 1) ? i : i + 1 );
			order.push_back( i + 2 );
		}
		break;
	case GL_TRIANGLE_FAN:
		for (int i = 1; i + 1 < count; i++)
		{
			order.push_back( 0 );
			order.push_back( i );
			order.push_back( i + 1 );
		}
		break;
	case GL_QUADS:
		for (int i = 0; i + 3 < count; i += 4)
		{
			const int corners[6] = { 0, 1, 2, 0, 2, 3 };
			for (int k = 0; k < 6; k++)
				order.push_back( i + corners[k] );
		}
		break;
	default:
		printf( "ClassicDrawArrays: mode %d isn't done\n", mode );
		return;
	}

	ClassicVertex v = { { 0.0f, 0.0f, 0.0f, 1.0f }, { 255, 255, 255, 255 }, { 0.0f, 0.0f } };
	if (!colour.data)
	{
		float now[4];
		glGetFloatv( GL_CURRENT_COLOR, now );
		for (int k = 0; k < 4; k++)
			v.colour[k] = static_cast<Uint8>(SDL_clamp( now[k], 0.0f, 1.0f ) * 255.0f + 0.5f);
	}
	Draw draw;
	draw.state = ReadState();
	draw.first = static_cast<Uint32>(vertices.size());
	draw.count = static_cast<Uint32>(order.size());
	for (size_t i = 0; i < order.size(); i++)
	{
		size_t from = first + order[i];
		memcpy( v.position, position.data + from * position.stride, position.size * sizeof(float) );
		if (colour.data)
			memcpy( v.colour, colour.data + from * colour.stride, 4 );
		if (uv.data)
			memcpy( v.uv, uv.data + from * uv.stride, 2 * sizeof(float) );
		vertices.push_back( v );
	}

	if (!draws.empty() && SameState( draws.back().state, draw.state ))
		draws.back().count += draw.count;
	else
		draws.push_back( draw );
}

void ClassicTextureChanged( GLuint texture )
{
	std::map<GLuint, SDL_GPUTexture *>::iterator found = textures.find( texture );
	if (found == textures.end())
		return;
	SDL_ReleaseGPUTexture( device, found->second );
	textures.erase( found );
}

void ClassicGpuCreate( void )
{
	device = GetGpuDevice();
	window = PlatformGPUWindow();
	colourFormat = SDL_GetGPUSwapchainTextureFormat( device, window );
	const SDL_GPUTextureFormat depths[] = { SDL_GPU_TEXTUREFORMAT_D32_FLOAT, SDL_GPU_TEXTUREFORMAT_D24_UNORM, SDL_GPU_TEXTUREFORMAT_D16_UNORM };
	depthFormat = SDL_GPU_TEXTUREFORMAT_D16_UNORM;
	for (size_t i = 0; i < sizeof(depths) / sizeof(depths[0]); i++)
		if (SDL_GPUTextureSupportsFormat( device, depths[i], SDL_GPU_TEXTURETYPE_2D, SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET ))
		{
			depthFormat = depths[i];
			break;
		}
	sampleCount = SDL_GPU_SAMPLECOUNT_1;
	if (GL_MSAA && SDL_GPUTextureSupportsSampleCount( device, colourFormat, SDL_GPU_SAMPLECOUNT_4 ) &&
		SDL_GPUTextureSupportsSampleCount( device, depthFormat, SDL_GPU_SAMPLECOUNT_4 ))
		sampleCount = SDL_GPU_SAMPLECOUNT_4;

	vertexShader = CreateGpuShader( device, "classic_vert", SDL_GPU_SHADERSTAGE_VERTEX, 0, 1 );
	fragmentShader = CreateGpuShader( device, "classic_frag", SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 1 );
	Check( vertexShader && fragmentShader, "its shaders" );

	// As LoadTexture sets OpenGL's textures (dx_linux.cpp)
	SDL_GPUSamplerCreateInfo info;
	SDL_zero( info );
	info.min_filter = info.mag_filter = SDL_GPU_FILTER_LINEAR;
	info.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
	info.address_mode_u = info.address_mode_v = info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
	sampler = SDL_CreateGPUSampler( device, &info );
	Check( sampler != NULL, "its sampler" );
	printf( "Classic renderer: %s\n", SDL_GetGPUDeviceDriver( device ) );
}

void ClassicGpuDestroy( void )
{
	if (!device)
		return;
	SDL_WaitForGPUIdle( device );
	for (std::map<GLuint, SDL_GPUTexture *>::iterator i = textures.begin(); i != textures.end(); ++i)
		SDL_ReleaseGPUTexture( device, i->second );
	textures.clear();
	for (std::map<int, SDL_GPUGraphicsPipeline *>::iterator i = pipelines.begin(); i != pipelines.end(); ++i)
		SDL_ReleaseGPUGraphicsPipeline( device, i->second );
	pipelines.clear();
	ReleaseVertexBuffers();
	ReleaseTargets();
	SDL_ReleaseGPUSampler( device, sampler );
	SDL_ReleaseGPUShader( device, vertexShader );
	SDL_ReleaseGPUShader( device, fragmentShader );
	device = NULL;
	GiveBackGpuDevice();
}

void ClassicGpuStart( void )
{
	vertices.clear();
	draws.clear();
	started = true;
}

void ClassicGpuShow( void )
{
	started = false;
	ApplyGpuSwapInterval();
	SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer( device );
	if (!cmd)
		return;
	Uint32 w = 0, h = 0;
	SDL_GPUTexture *picture = StartGpuPicture( cmd, &w, &h );
	if (!picture)
	{
		SDL_SubmitGPUCommandBuffer( cmd );		// the window is hidden or minimised
		return;
	}
	UpdateTargets( w, h );
	Upload( cmd );

	// The scene has smooth edges. The cockpit turns them off, and only flat things come after it
	// (its speed bar and the text), so from there on draw straight on the finished scene.
	size_t flat = draws.size();
	if (msaaTexture)
		for (flat = 0; flat < draws.size() && draws[flat].state.smoothEdges; flat++)
			;

	SDL_GPUColorTargetInfo colour;
	SDL_zero( colour );
	colour.load_op = SDL_GPU_LOADOP_CLEAR;
	colour.clear_color.a = 1.0f;
	if (msaaTexture)
	{
		colour.texture = msaaTexture;
		colour.store_op = SDL_GPU_STOREOP_RESOLVE;
		colour.resolve_texture = picture;
		colour.cycle = true;
	}
	else
	{
		colour.texture = picture;
		colour.store_op = SDL_GPU_STOREOP_STORE;
	}
	SDL_GPUDepthStencilTargetInfo depth;
	SDL_zero( depth );
	depth.texture = depthTexture;
	depth.clear_depth = 1.0f;
	depth.load_op = SDL_GPU_LOADOP_CLEAR;
	depth.store_op = SDL_GPU_STOREOP_DONT_CARE;
	depth.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
	depth.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
	depth.cycle = true;
	SDL_GPURenderPass *pass = SDL_BeginGPURenderPass( cmd, &colour, 1, &depth );
	DrawRange( cmd, pass, 0, flat, true );
	SDL_EndGPURenderPass( pass );

	if (flat < draws.size())
	{
		SDL_zero( colour );
		colour.texture = picture;
		colour.load_op = SDL_GPU_LOADOP_LOAD;
		colour.store_op = SDL_GPU_STOREOP_STORE;
		pass = SDL_BeginGPURenderPass( cmd, &colour, 1, NULL );
		DrawRange( cmd, pass, flat, draws.size(), false );
		SDL_EndGPURenderPass( pass );
	}
	// In full screen on the Mac there are black bars round the picture (StuntCarRacer.cpp: ApplyScreenSize)
	SDL_Rect area = { 0, 0, static_cast<int>(w), static_cast<int>(h) };
	if (!draws.empty())
	{
		const GLint *v = draws.back().state.viewport;
		SDL_Rect seen = { v[0], static_cast<int>(h) - v[1] - v[3], v[2], v[3] };
		area = seen;
	}
	FinishGpuPicture( cmd, &area );
	SDL_SubmitGPUCommandBuffer( cmd );
}
