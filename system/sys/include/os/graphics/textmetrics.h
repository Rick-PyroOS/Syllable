// Graphics (C)opyright 2026 The Pyro developers
//
// This is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful, but
// WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
// See the GNU General Public License for more details.

#ifndef __GRAPHICS_TEXTMETRICS_H_
#define __GRAPHICS_TEXTMETRICS_H_

// Measuring text the way graphics::Graphics draws it (Pango and cairo), for
// code that has no Graphics to hand, such as a control's GetPreferredSize().
//
// os::View::GetTextExtent(), GetStringWidth() and GetFontHeight() measure
// with the view's os::Font, which asks the appserver's old FreeType
// FontServer.  Text a control draws through Graphics::DrawText() or a
// ControlLook is laid out by Pango, which measures a little differently even
// for the same family and size: size such a control with these instead, so
// its label isn't wrapped or clipped.

#include <gui/point.h>
#include <gui/font.h>
#include <util/string.h>
#include <graphics/gfont.h>

namespace graphics
{

/** The size cText takes when Graphics::DrawText() draws it in cFont.
 * \par Description:
 *	Lays cText out as Graphics::DrawText() does: as markup with an
 *	underscore accelerator ("_Open") when bDisplayAccel is true, else as
 *	plain text, on one line (wrapped only at line breaks) when nWidth is
 *	negative, else wrapped to nWidth pixels.
 * \return The width and height in pixels.
 *****************************************************************************/
os::Point MeasureText( const os::String& cText, const GFont& cFont, bool bDisplayAccel = true, double nWidth = -1.0 );

/** As above, in the default font: what a Graphics draws with until its
 *  SetFont() is called (GFont(), DEFAULT_FONT_REGULAR in os/gui/fontdefaults.h),
 *  so what ControlLook::DrawLabel() draws button labels in. */
os::Point MeasureText( const os::String& cText, bool bDisplayAccel = true, double nWidth = -1.0 );

/** cFont's height, as Pango gives it, in os::View::GetFontHeight()'s terms:
 *  ascender and descender in pixels, both positive (as the FontServer gives
 *  them), and line_gap the space between lines beyond them. */
void GetFontHeight( const GFont& cFont, os::font_height* psHeight );

/** The default font's height (see MeasureText()). */
void GetFontHeight( os::font_height* psHeight );

} // End of namespace

#endif
