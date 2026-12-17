/*  libsyllable.so - the highlevel API library for Syllable
 *  Copyright (C) 1999 - 2001 Kurt Skauen
 *  Copyright (C) 2003 - 2005 Syllable Team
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

#ifndef	__F_GUI_STRINGVIEW_H__
#define	__F_GUI_STRINGVIEW_H__

#include <atheos/types.h>
#include <gui/view.h>
#include <graphics/textlayout.h>
#include <util/string.h>

namespace os
{
#if 0 // Fool Emacs auto-indent
}
#endif

/** A label: a line or a paragraph of text.
 * \ingroup gui
 * \par Description:
 *	Drawn with Pango in the theme's text colour, so it follows light and
 *	dark.  The view is transparent: the label sits on whatever its parent
 *	draws.  A style picks the role of the text: body text, quieter
 *	secondary text, a caption, a heading or a title.  Long text can wrap
 *	to the view's width (SetWrap()) or be cut short with an ellipsis
 *	(SetEllipsize(), at the end by default).  The alignment is a mask of
 *	os::drawtext_flags (DTF_ALIGN_LEFT, DTF_ALIGN_CENTER, DTF_ALIGN_RIGHT,
 *	DTF_ALIGN_TOP, DTF_ALIGN_BOTTOM; middle by default).
 * \par
 *	An underscore marks the label's keyboard shortcut ("_Name"), as on
 *	buttons; SetAccelShown( false ) draws underscores as they are.
 *****************************************************************************/
class StringView : public View
{
public:
	enum Style
	{
		STYLE_BODY,			///< Ordinary text
		STYLE_SECONDARY,	///< Quieter text: hints, descriptions
		STYLE_CAPTION,		///< Smaller and quieter: notes under a control
		STYLE_HEADING,		///< Semi-bold, a little larger: a section's title
		STYLE_TITLE			///< Bold and larger: a page's or dialog's title
	};

    StringView( Rect cFrame, const String& cName, const String& cString,
		uint32 nAlign = DTF_DEFAULT,
		uint32 nResizeMask = CF_FOLLOW_LEFT | CF_FOLLOW_TOP,
		uint32 nFlags  = WID_WILL_DRAW | WID_FULL_UPDATE_ON_RESIZE );
	/* Deprecated constructor using alignment eAlign instead of uint32 nAlign */
	StringView( Rect cFrame, const String& cName, const String& cString,
		alignment eAlign,
		uint32 nResizeMask = CF_FOLLOW_LEFT | CF_FOLLOW_TOP,
		uint32 nFlags  = WID_WILL_DRAW | WID_FULL_UPDATE_ON_RESIZE );
    ~StringView();

    void	SetMinPreferredSize( int nWidthChars, int nHeightChars = 1 );
    void	SetMaxPreferredSize( int nWidthChars, int nHeightChars = 1 );
    virtual Point GetPreferredSize( bool bLargest ) const;
    /** Its preferred size; wrapping, as wide as there is room for */
    virtual Point GetMaxSize() const;
    /** Wrapping, its height depends on its width */
    virtual bool HasHeightForWidth() const;
    virtual void GetHeightForWidth( float vWidth, float* pvMin, float* pvMax, float* pvPreferred ) const;
    virtual void  Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics );
    virtual void  FrameSized( const Point& cDelta );

    void	 SetString( const String& cString );
    const String& GetString( void ) const;
    void	 SetAlignment( uint32 nAlign );
    uint32	 GetAlignment( void ) const;
    bool HasBorder() const;
    void SetRenderBorder( bool bRender );

	void	SetStyle( Style eStyle );
	Style	GetStyle() const;
	/** Wrap long text at word boundaries to the view's width.  A wrapping
	 *  label's preferred height is for its preferred width. */
	void	SetWrap( bool bWrap );
	bool	GetWrap() const;
	/** Where to cut text that doesn't fit (a label that doesn't wrap). */
	void	SetEllipsize( graphics::eEllipsizeMode eMode );
	graphics::eEllipsizeMode GetEllipsize() const;
	/** Use this colour instead of the style's. */
	void	SetTextColor( const Color32_s& sColor );
	/** Back to the style's colour. */
	void	ResetTextColor();
	void	SetAccelShown( bool bShown );
	bool	IsAccelShown() const;
	/** For a wrapping label: the width its preferred size is worked out
	 *  for (0, the default, for 40 average characters). */
	void	SetWrapWidth( float vWidth );

private:
    StringView& operator=( const StringView& );
    StringView( const StringView& );

	class Private;
	Private* m;
};

}

#endif	//	__F_GUI_STRINGVIEW_H__
