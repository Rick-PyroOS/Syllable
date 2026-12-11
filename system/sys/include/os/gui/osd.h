/*  libos - the on-screen display: OSDInfo, OSDView and OSD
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
 */

#ifndef __F_GUI_OSD_H__
#define __F_GUI_OSD_H__

#include <gui/view.h>
#include <util/string.h>

#include <memory>

namespace graphics
{
	class Graphics;
	class SVGImage;
}

namespace os
{

class Bitmap;
class Image;

/** \brief What the on-screen display shows: a plain struct.
 * \ingroup gui
 *****************************************************************************/
struct OSDInfo
{
	/** What it is about ("volume", "brightness", "capslock"): showing
	 *  the same kind again while it is up updates it in place.  Empty:
	 *  every Show() replaces */
	String cKind;
	/** The large icon, at most one of the three (the first set is used);
	 *  an SVG is drawn in the text colour (held as in ToastInfo, with a
	 *  deleter that Release()s it).  None: no icon */
	std::shared_ptr<graphics::SVGImage> pcSVG;
	std::shared_ptr<Bitmap> pcBitmap;
	std::shared_ptr<Image> pcImage;
	/** Under the icon; empty: none */
	String cTitle;
	/** A level bar, 0 to 1 (clamped); below 0: none */
	float vLevel;
	/** The bar in this many blocks; 0: a smooth bar.  At most 50 */
	int nSegments;
	/** In place of the bar when there is no level ("Caps Lock on", "75%") */
	String cText;
	/** Milliseconds before it fades; 0: the OSD's default (1.5 s) */
	int nTimeout;

	OSDInfo() : vLevel( -1.0f ), nSegments( 0 ), nTimeout( 0 ) {}
};

/** \brief The on-screen display's card: icon, title, level bar or text.
 * \ingroup gui
 *****************************************************************************/
class OSDView : public View
{
public:
	static const float WIDTH;

	OSDView( const Rect& cFrame, const String& cName, const OSDInfo& sInfo, uint32 nResizeMask = CF_FOLLOW_LEFT | CF_FOLLOW_TOP );
	~OSDView();

	void SetInfo( const OSDInfo& sInfo );
	const OSDInfo& GetInfo() const;

	/** The size an OSD with sInfo takes */
	static Point GetSizeFor( const OSDInfo& sInfo );

	virtual Point GetPreferredSize( bool bLargest ) const;
	virtual void Paint( const Rect& cUpdateRect );
	virtual void Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics );

private:
	OSDView( const OSDView& );
	OSDView& operator=( const OSDView& );

	class Private;
	Private* m;
};

/** \brief Volume, brightness and the like, briefly, over everything.
 * \ingroup gui
 * \par Description:
 *	One card at a time, in a borderless window cut to the look's shape
 *	(ControlLook::OSDPath()) that never takes the focus, centred low on
 *	the screen by default.  Show() puts it up, fading in, and it fades out
 *	after the info's timeout.  Showing the same kind again while it is up
 *	updates it in place and starts its time again; another kind replaces
 *	it.  The fade is the window's shape mask made see-through, with the
 *	appserver's compositing; the timer runs on a looper of the OSD's own.
 * \par
 *	For tests, an OSD made with bWindows false makes no window or looper:
 *	Advance() moves its clock.
 *****************************************************************************/
class OSD
{
public:
	OSD( bool bWindows = true );
	~OSD();

	/** One for the whole application, made on first use */
	static OSD* Get();

	/** Put sInfo up.  \return Its id: the one already up for the same
	 *  kind, else a new one */
	int Show( const OSDInfo& sInfo );
	/** Fade out now */
	void Hide();
	/** Whether it is up (showing or fading in; not fading out) */
	bool IsShown() const;
	/** The id of what is up, 0 for none */
	int GetCurrentId() const;
	/** What is up (clamped as it is drawn) */
	OSDInfo GetCurrentInfo() const;

	/** The time before it fades when the info doesn't say, in
	 *  milliseconds (default 1500) */
	void SetDefaultTimeout( int nMilliseconds );
	int GetDefaultTimeout() const;
	/** Where the card's centre goes, as fractions of the screen (default
	 *  0.5, 0.8: centred, in the lower third) */
	void SetPosition( const Point& cRelative );
	Point GetPosition() const;
	/** The screen (default: the desktop's) */
	void SetScreen( const Rect& cScreen );

	/** Run the clock to nNow (microseconds), for tests without windows */
	void Advance( bigtime_t nNow );
	/** How far in it is: 0 hidden to 1 shown */
	float GetOpacity() const;
	/** Where the card is (an invalid Rect when hidden) */
	Rect GetFrame() const;

	static const bigtime_t FADE_IN_TIME;
	static const bigtime_t FADE_OUT_TIME;

private:
	OSD( const OSD& );
	OSD& operator=( const OSD& );

	class Private;
	Private* m;
};

}	// namespace os

#endif	// __F_GUI_OSD_H__
