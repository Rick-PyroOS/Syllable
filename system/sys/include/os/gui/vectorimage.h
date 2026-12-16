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

#ifndef __F_GUI_VECTORIMAGE_H__
#define __F_GUI_VECTORIMAGE_H__

#include <gui/image.h>
#include <gui/gfxtypes.h>
#include <util/string.h>

namespace graphics
{
class SVGImage;
class Colour;
}

namespace os
{

class View;

/** An SVG icon that is an os::Image: sharp at any size, and coloured by
 *  the control that draws it.
 * \ingroup gui
 * \par Description:
 *	Use it wherever an os::Image goes: Button::SetIcon(), menu items,
 *	ItemList rows (ItemData::pcImage), TextField::SetIcon(), ImageView.
 *	Controls that paint with a graphics::Graphics draw it as vector paths
 *	(graphics::ControlLook::DrawIcon()), so it stays sharp on HiDPI and
 *	when scaled; code that wants pixels gets them from ToBitmapImage().
 * \par
 *	A one-colour icon (IsMonochrome(): every path one grey, as icon sets
 *	draw with currentColor) is drawn in the control's colour for its
 *	state: the view's STYLE_ICON colour (gui/viewstyle.h), else its text
 *	colour, so it changes on hover, on an accent, and fades when disabled
 *	with no second image.  A many-coloured icon keeps its colours and is
 *	faded when disabled.  SetTint() fixes the colour; SetMonochrome()
 *	says which kind it is when the guess is wrong.
 * \par
 *	FromTheme() asks for an icon by name ("document-save", "edit-copy":
 *	the freedesktop icon names where one exists).  The name is looked up
 *	when it is drawn, in /system/config/themes/<theme>/icons/, then in
 *	the theme's controls/, then Pyro's, then the application's resources
 *	(<name>.svg), so a theme change restyles it.
 * \par Example:
 * \code
 *	pcSave->SetIcon( VectorImage::FromTheme( "document-save" ) );
 *	pcLogo->SetIcon( VectorImage::Load( "/boot/Applications/Foo/foo.svg" ) );
 * \endcode
 * \sa graphics::SVGImage, graphics::ControlLook::DrawIcon()
 *****************************************************************************/
class VectorImage : public Image
{
public:
	/** An empty image: Load() one into it. */
	VectorImage();
	/** pcImage, which gains a reference (graphics::SVGImage::AddRef()). */
	VectorImage( graphics::SVGImage* pcImage );
	VectorImage( const VectorImage& cOther );
	virtual ~VectorImage();

	/** The SVG file at cPath (cached by path).
	 * \return NULL if it is missing or isn't an SVG. */
	static VectorImage* Load( const String& cPath );
	/** nLen bytes of SVG text. \return NULL if they don't parse. */
	static VectorImage* FromData( const char* pzData, size_t nLen );
	/** The theme's icon cName, looked up each time it is drawn (see
	 *  above).  Never NULL: an icon the theme hasn't drawn draws nothing
	 *  (IsValid() says whether it is there now). */
	static VectorImage* FromTheme( const String& cName );
	/** The application's resource cName (an SVG in its resources, such
	 *  as "icon.svg"). \return NULL if there is none. */
	static VectorImage* FromResource( const String& cName );
	/** The theme's icon for the application cName (an executable's file
	 *  name): themes/<theme>/apps/<cName>.svg, then Pyro's.  How a theme
	 *  restyles applications; os::RegistrarManager::GetTypeAndIcon() and
	 *  a window's default icon look here before the application's own.
	 * \return NULL if neither theme has one. */
	static VectorImage* ForApplication( const String& cName );

	/** The theme name it was made with, "" if none. */
	String GetThemeName() const;
	/** The SVG drawn now, NULL if none (for a theme icon, the one the
	 *  current theme has).  No reference is added: don't Release() it. */
	graphics::SVGImage* GetSVG() const;

	/** Draw it in this colour always, whatever the control's state. */
	void SetTint( const Color32_s& sTint );
	void ClearTint();
	bool HasTint() const;
	Color32_s GetTint() const;
	/** Whether the control colours it.  The default is the SVG's own
	 *  IsMonochrome(); setting it fixes it either way. */
	void SetMonochrome( bool bMonochrome );
	bool IsMonochrome() const;

	/** Draw at cDst (fitted, keeping its aspect ratio), in pcTint if not
	 *  NULL (a monochrome icon; a many-coloured one ignores it, as it
	 *  ignores SetTint()), with vOpacity.  What the control look uses. */
	void Draw( graphics::Graphics& cGraphics, const Rect& cDst, const graphics::Colour* pcTint, double vOpacity = 1.0 ) const;
	/** The icon as pixels, cSize big, in pcTint (as above). */
	BitmapImage* ToBitmapImage( const IPoint& cSize, const graphics::Colour* pcTint = NULL ) const;

	// From Image
	virtual const String ImageType( void ) const;
	virtual bool IsValid( void ) const;
	/** Reads an SVG from the stream. */
	virtual status_t Load( StreamableIO* pcSource, const String& cType = "" );
	/** Writes PNG pixels (cType "image/png") at GetSize(); an SVG isn't
	 *  kept as text, so it can't be written back. */
	virtual status_t Save( StreamableIO* pcDest, const String& cType );
	/** Drawn in its tint, else the text colour if monochrome. */
	virtual void Draw( const Point& cPos, graphics::Graphics& cGraphics );
	virtual void Draw( const Rect& cSource, const Rect& cDest, graphics::Graphics& cGraphics );
	/** The size controls give it (a button lays out round it): the SVG's
	 *  own until SetSize(); 16 x 16 for a theme icon not drawn yet. */
	virtual status_t SetSize( const Point& cSize );
	virtual Point GetSize( void ) const;
	/** F_COLORIZE ("color") sets the tint; F_GRAY greys it (a grey tint
	 *  for a monochrome icon, else half opacity).  Others: -1. */
	virtual status_t ApplyFilter( const Message& cFilterData );
	using Image::ApplyFilter;

	VectorImage& operator=( const VectorImage& cOther );

private:
	class Private;
	Private* m;
};

}

#endif // __F_GUI_VECTORIMAGE_H__
