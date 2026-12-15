/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Redbreva
 *
 * Part of Stunt Car Racer Remake, licensed under the GNU Lesser General
 * Public License v3 or later. See LICENSE and THIRD-PARTY.md.
 */

// The classic picture, drawn with SDL's GPU API instead of OpenGL (Metal on the Mac, Vulkan on Linux),
// so that it can share the window with the hi-res renderer and F12 can change between them.
//
// The classic drawing code stays as it is. It still sets everything up in OpenGL (on the hidden window
// the game always has), and OpenGL still does the book-keeping: matrices, textures, what's on and off.
// Only the last step is different. ClassicDrawArrays reads that state back and keeps the triangles, and
// ClassicGpuShow draws them all. So the picture follows OpenGL's rules without copying them in two places.

#ifndef _CLASSIC_GPU_H_
#define _CLASSIC_GPU_H_

#ifdef USE_GPU

// glDrawArrays with the arrays set by glVertexPointer and friends. Draws with OpenGL, unless a
// picture has been started with ClassicGpuStart.
void ClassicDrawArrays( GLenum mode, GLint first, GLsizei count );

// An OpenGL texture has been deleted or filled again: the GPU's copy is out of date
void ClassicTextureChanged( GLuint texture );

void ClassicGpuCreate( void );
void ClassicGpuDestroy( void );
void ClassicGpuStart( void );		// the drawing after this is kept
void ClassicGpuShow( void );		// draw it and show the picture

#else

#define ClassicDrawArrays glDrawArrays
#define ClassicTextureChanged( texture )

#endif
#endif
