/*  libos - the highlevel API library for Pyro
 *  Copyright (C) 2026 The Pyro developers
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 *
 *  This library is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 *  Library General Public License for more details.
 *
 *  You should have received a copy of the GNU Library General Public
 *  License along with this library; if not, write to the Free
 *  Software Foundation, Inc., 59 Temple Place - Suite 330, Boston,
 *  MA 02111-1307, USA
 */

#ifndef __GRAPHICS_SVGIMAGE_H_
#define __GRAPHICS_SVGIMAGE_H_

#include <atheos/types.h>
#include <gui/point.h>
#include <gui/rect.h>
#include <util/string.h>

typedef struct _cairo cairo_t;		// as <cairo/cairo.h> has it

namespace os
{
class BitmapImage;
}

namespace graphics
{

class Graphics;
class Colour;

/** An SVG document, kept as vector paths and drawn with a Graphics.
 * \ingroup graphics
 * \par Description:
 *	The document is parsed once (with nanosvg) into cubic Bézier paths,
 *	and Draw() turns them into Shape, FillStyle and PenStyle calls on the
 *	Graphics it's given.  Nothing is rasterised on the client: through a
 *	GraphicsView the paths go to the appserver like any other shape, so
 *	the result is sharp at any size and scale.
 * \par
 *	Meant for small theme glyphs (arrows, checkmarks, expanders): solid
 *	fills and strokes, linear and radial gradients.  Not supported: text,
 *	images, filters, masks, clip paths, the even-odd fill rule (drawn as
 *	non-zero), and gradient spread modes.  Group opacity is folded into
 *	each shape's colours, so overlapping translucent shapes differ a little.
 * \par Threads:
 *	An SVGImage never changes after it's made, so any number of threads
 *	can Draw() the same one at once without a lock.  Its reference count
 *	is atomic.  Load() and FlushCache() share a process-wide cache that
 *	has its own lock; neither holds it while reading a file or parsing,
 *	and neither calls out while holding it, so it can't take part in a
 *	lock-order deadlock.
 * \par Lifetime:
 *	Reference counted, like os::Font: Load() and FromData() return an
 *	image the caller owns one reference to; Release() it when done.  Never
 *	delete it.
 * \sa Graphics::DrawSVG()
 *****************************************************************************/
class SVGImage
{
public:
	/** The image at cPath, from the cache, or parsed and then cached.
	 * \return A new reference (Release() it), or NULL if the file is
	 *	missing or isn't an SVG.  A miss is cached too, so asking for a
	 *	glyph a theme doesn't have costs one map lookup after the first
	 *	time. */
	static SVGImage* Load( const os::String& cPath );
	/** An image parsed from nLen bytes of SVG text; not cached.
	 * \return A new reference, or NULL if it doesn't parse. */
	static SVGImage* FromData( const char* pzData, size_t nLen );
	/** Drop the cache's references, and its record of misses.  Images in
	 *  use stay valid until their last Release().  Call it when the theme
	 *  changes (DefaultControlLook::ColorConfigChanged() does). */
	static void FlushCache();

	void AddRef();
	void Release();

	/** The document's size in pixels (its width and height, or viewBox). */
	os::Point GetSize() const;

	/** Draw the image scaled to fit cDst, keeping its aspect ratio, and
	 *  centred.  Leaves cGraphics' pen and fill style changed. */
	void Draw( Graphics& cGraphics, const os::Rect& cDst ) const;
	/** As Draw(), but every fill and stroke is cTint, with the image's
	 *  own alpha.  For one-colour glyphs that follow the theme's colours,
	 *  in place of SVG's currentColor. */
	void Draw( Graphics& cGraphics, const os::Rect& cDst, const Colour& cTint ) const;
	/** As Draw(), with pcTint optional (NULL: the image's own colours),
	 *  and every colour's alpha multiplied by vOpacity (0 to 1): how a
	 *  disabled control fades a many-coloured icon. */
	void Draw( Graphics& cGraphics, const os::Rect& cDst, const Colour* pcTint, double vOpacity ) const;
	/** True if every fill and stroke is one solid grey (black included,
	 *  and what SVG's currentColor parses to): a glyph meant to be drawn
	 *  in a control's text colour.  An icon with other colours, or a
	 *  gradient, keeps its own. */
	bool IsMonochrome() const;
	/** As Draw(), straight into a cairo context: for code that draws with
	 *  cairo and has no Graphics, such as the appserver's decorators.
	 *  pcTint may be NULL.  psCairo's state is saved and restored; unlike
	 *  the Graphics versions, the even-odd fill rule is honoured. */
	void Draw( cairo_t* psCairo, const os::Rect& cDst, const Colour* pcTint = NULL ) const;

	/** Draw the image, fitted as Draw() fits it, into nWidth x nHeight
	 *  pixels of B, G, R, A bytes with the alpha not premultiplied (what
	 *  CS_RGB32 bitmaps, MPTR_RGB32 pointers and the PNG loader use), its
	 *  rows nBytesPerRow apart.  For where only pixels will do: pointers,
	 *  and the Image and Bitmap APIs.  pcTint may be NULL.
	 * \return false if nothing could be drawn (a size of 0, no memory). */
	bool Rasterise( uint8* pDst, int nWidth, int nHeight, int nBytesPerRow, const Colour* pcTint = NULL ) const;
	/** The image drawn into a new os::BitmapImage (CS_RGB32) of cSize,
	 *  for the calls that take an os::Image or an os::Bitmap: icons in
	 *  menus, buttons and item lists.  The caller owns it.
	 * \return NULL if it could not be drawn. */
	os::BitmapImage* ToBitmapImage( const os::IPoint& cSize, const Colour* pcTint = NULL ) const;

private:
	SVGImage( void* psImage );
	~SVGImage();
	SVGImage( const SVGImage& );
	SVGImage& operator=( const SVGImage& );

	void _Draw( Graphics& cGraphics, const os::Rect& cDst, const Colour* pcTint, double vAlpha ) const;

	class Private;
	Private* m;
};

} // End of namespace

#endif	// __GRAPHICS_SVGIMAGE_H_
