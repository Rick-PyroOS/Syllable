/*
 *  The Syllable application server
 *  The compositor: the shadow screen, presenting, repaint highlights and
 *  the mouse cursor drawn over the screen
 *
 *  This program is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 */

#ifndef __F_COMPOSITOR_H__
#define __F_COMPOSITOR_H__

#include <vector>
#include <atheos/types.h>
#include <gui/region.h>
#include <util/locker.h>
#include "cursoroverlay.h"

class SrvBitmap;
class TopLayer;

/* What the TopLayer's windows are put together into and how that gets to
   the framebuffer.  The TopLayer owns one; it keeps the window tree and the
   regions, and puts the windows' pixels into GetTarget().

   Shadow screen (AppserverConfig "shadow_screen"): the TopLayer and the
   windows without a backbuffer draw into a copy of the screen in system
   memory; Present() copies what changed there to the real framebuffer (the
   front), the only place the mouse cursor must be hidden.  Off, everything
   draws straight to the framebuffer as before.

   Cursor overlay (AppserverConfig "cursor_overlay", needs the shadow
   screen): the mouse cursor is put together with what is under it when
   copying to the front, instead of the DisplayDriver's sprite.

   Repaint highlights (AppserverConfig "show_repaints"): screen rects
   blended yellow, taken away 250 ms after.

   Call with g_cLayerGate closed, unless a method says otherwise. */
class Compositor
{
public:
	Compositor( TopLayer* pcTop, SrvBitmap* pcFront );
	~Compositor();

	// Allocates (or frees) the shadow screen to match the front, and points
	// the TopLayer at it (or at the front)
	void SetupShadow( bool bOn );
	bool HasShadowScreen() const { return( m_pcShadowBitmap != NULL ); }
	SrvBitmap* GetFrontBitmap() const { return( m_pcFrontBitmap ); }
	SrvBitmap* GetShadowBitmap() const { return( m_pcShadowBitmap ); }

	// Copies the damage drawn into the shadow screen to the front.  bLate:
	// done by the compositor tick (nobody presented it), for the metrics.
	void Present( bool bLate = false );
	// While held (> 0), Present() does nothing: an outer call presents once
	void HoldPresent() { m_nPresentHold++; }
	void ReleasePresent() { m_nPresentHold--; }

	bool HasCursorOverlay() const { return( m_bCursorOverlay ); }
	// The setting or the shadow screen changed.  bTellDriver: the
	// DisplayDriver gives its image to the overlay, or makes its sprite again.
	void UpdateCursorMode( bool bTellDriver );
	void SetCursorImage( SrvBitmap* pcImage, const os::IPoint& cHotSpot, const os::IPoint& cPos );
	void MoveCursor( const os::IPoint& cPos );

	// Blends the repaint highlight over cRect of pcDst (the screen) and
	// remembers it, to take it away later; nothing while clearing them
	void FlashRect( SrvBitmap* pcDst, const os::IRect& cRect );
	bool IsClearingFlashes() const { return( m_bNoFlash ); }
	// Takes away the highlights older than 250 ms (all if bAll)
	void ClearFlashes( bigtime_t nNow, bool bAll );

	// The compositor tick (metrics.cpp): whether there's damage nobody
	// presented or a repaint highlight to take away, and doing it
	bool NeedsTick( bigtime_t nNow );
	void Tick( bigtime_t nNow );

private:
	void _CopyToFront( os::Region& cRegion, bool bFlash, bool bCursorMoved, int* pnRects, int64* pnPixels );
	void _DrawCursor( const os::IRect& cRect );

	TopLayer* m_pcTop;
	SrvBitmap* m_pcFrontBitmap;		// The framebuffer (g_pcScreenBitmap)
	SrvBitmap* m_pcShadowBitmap;		// Its copy in system memory, or NULL
	int m_nPresentHold;			// > 0: an outer call presents (UpdateRegions())
	bool m_bNoFlash;			// Clearing highlights: draw none

	struct Flash_s
	{
		os::IRect cRect;
		bigtime_t nTime;
	};
	std::vector<Flash_s> m_cFlashes;
	os::Locker m_cFlashLock;

	CursorOverlay m_cCursor;
	bool m_bCursorOverlay;			// m_cCursor is the mouse cursor
};

#endif
