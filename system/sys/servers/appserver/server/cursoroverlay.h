/*
 *  The Syllable application server
 *  The mouse cursor drawn by the compositor
 *
 *  This program is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 */

#ifndef __F_CURSOROVERLAY_H__
#define __F_CURSOROVERLAY_H__

#include <gui/rect.h>
#include <util/locker.h>

class SrvBitmap;

/* The mouse cursor as the compositor draws it (TopLayer, with the shadow
   screen on and AppserverConfig "cursor_overlay"): an image blended over the
   screen at the mouse position, put together with what is under it when
   the screen is updated, instead of a sprite that saves what is under it
   and is hidden and drawn again around every change to the screen.

   The shadow screen never has the cursor in it; TopLayer::Present() puts
   the cursor over what it copies, so the framebuffer is never without it.

   Room for later: a scale (shake to find the cursor) and a ring around it
   would change GetBounds() and Draw() only. */
class CursorOverlay
{
public:
	CursorOverlay();
	~CursorOverlay();

	/* The image (CS_RGB32 with alpha, or CS_CMAP8 as SrvSprite takes it)
	   and its hotspot; NULL: no cursor.  The overlay keeps a reference. */
	void		SetImage( SrvBitmap* pcImage, const os::IPoint& cHotSpot );
	void		SetPosition( const os::IPoint& cPos );
	os::IPoint	GetPosition() const { return ( m_cPos ); }
	bool		HasImage() const { return ( m_pcImage != NULL ); }

	/* Screen coordinates (image rect + position - hotspot); not valid
	   without an image */
	os::IRect	GetBounds() const;

	/* Blends the part of the cursor in cScreenClip (screen coordinates)
	   over pcDst, whose pixel (0,0) is cDstOrigin on the screen */
	void		Draw( SrvBitmap* pcDst, const os::IRect& cScreenClip, const os::IPoint& cDstOrigin );

	/* A bitmap the size of the cursor at least, in the screen's colour
	   space, to put the cursor together in before it goes to the screen */
	SrvBitmap*	GetScratch( SrvBitmap* pcScreen );

	void		Lock()   { m_cLock.Lock(); }
	void		Unlock() { m_cLock.Unlock(); }
private:
	os::Locker	m_cLock;
	SrvBitmap*	m_pcImage;
	SrvBitmap*	m_pcScratch;
	os::IPoint	m_cHotSpot;
	os::IPoint	m_cPos;
};

#endif // __F_CURSOROVERLAY_H__
