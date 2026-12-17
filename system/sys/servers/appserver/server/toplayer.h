/*
 *  The Syllable application server
 *	Copyright (C) 2005 - Syllable Team
 *  Copyright (C) 1999 - 2001 Kurt Skauen
 *
 *  This program is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
 */

#ifndef	__F_TOPLAYER_H__
#define	__F_TOPLAYER_H__

#include <vector>
#include <atheos/types.h>
#include <util/locker.h>
#include "layer.h"
#include "cursoroverlay.h"

class TopLayer : public Layer
{
public:
	TopLayer( SrvBitmap* pcBitmap );
	
	// Public methods
	void LayerFrameChanged( Layer* pcChild, os::IRect cFrame );
	void RedrawLayer( Layer* pcBackbufferedLayer, Layer* pcChild, bool bRedrawChildren );
	void FreeBackbuffers( void );
	
	// Implementation of the layer methods
	void SetFrame( const os::Rect& cRect );
	void RebuildRegion( bool bForce );
	void MoveChilds( void );
	void InvalidateNewAreas( void );
	void UpdateIfNeeded();
	
	void AddChild( Layer* pcChild, bool bTopmost );
    void RemoveChild( Layer* pcChild );
    
    void UpdateRegions( bool bForce = true );

	// Compositing: the screen pixels in cScreen (screen coordinates) drawn
	// again from the windows' backbuffers, bottom to top, the translucent
	// pixels of each (Layer::SetTranslucentRegion()) blended over those below
	void ComposeRegion( const os::Region& cScreen );

	// Shadow screen (AppserverConfig "shadow_screen"): the TopLayer and the
	// windows without a backbuffer draw into a copy of the screen in system
	// memory; Present() copies what changed there to the real framebuffer
	// (the front), the only place the mouse cursor must be hidden.  Off,
	// everything draws straight to the framebuffer as before.  Call with
	// g_cLayerGate closed.
	void SetShadowScreen( bool bOn );
	bool HasShadowScreen() const { return( m_pcShadowBitmap != NULL ); }
	SrvBitmap* GetFrontBitmap() const { return( m_pcFrontBitmap ); }
	// Copies the damage drawn into the shadow screen to the front.  bLate:
	// done by the compositor tick (nobody presented it), for the metrics.
	void Present( bool bLate = false );

	// The mouse cursor drawn by the compositor (CursorOverlay), with the
	// shadow screen on and AppserverConfig "cursor_overlay" on; otherwise
	// the DisplayDriver's sprite.  Call with g_cLayerGate closed.
	bool HasCursorOverlay() const { return( m_bCursorOverlay ); }
	void SetCursorOverlay( bool bOn );
	void SetCursorImage( SrvBitmap* pcImage, const os::IPoint& cHotSpot, const os::IPoint& cPos );
	void MoveCursorOverlay( const os::IPoint& cPos );

	// The compositor tick (metrics.cpp): whether there's damage nobody
	// presented or a repaint highlight to take away, and doing it (with
	// g_cLayerGate closed)
	bool NeedsTick( bigtime_t nNow );
	void Tick( bigtime_t nNow );
private:
	void _SetupShadow( bool bOn );
	void _SetTarget( SrvBitmap* pcTarget );
	void _FlashRect( SrvBitmap* pcDst, const os::IRect& cRect );
	void _ClearFlashes( bigtime_t nNow, bool bAll );
	void _UpdateCursorMode( bool bTellDriver );
	void _CopyToFront( os::Region& cRegion, bool bFlash, bool bCursorMoved, int* pnRects, int64* pnPixels );
	void _DrawCursor( const os::IRect& cRect );

	os::Region* _GetOpaqueRegion( Layer* pcChild ) const;
	os::Region* _GetTranslucentRegion( Layer* pcChild ) const;
	void _BlitToScreen( Layer* pcChild, os::Region& cDst, os::Region* pcCompose, bool* pbSpritesHidden );

	os::Region* m_pcTranslucentReg;		// All windows' translucent pixels, screen coordinates
	os::Region* m_pcPrevTranslucentReg;	// The same before the last region rebuild
	bool m_bComposeTranslucent;		// Regions rebuilt: compose both after the update

	SrvBitmap* m_pcFrontBitmap;		// The framebuffer (g_pcScreenBitmap)
	SrvBitmap* m_pcShadowBitmap;		// Its copy in system memory, or NULL
	int m_nPresentHold;			// > 0: an outer call presents (UpdateRegions())
	bool m_bNoFlash;			// Clearing highlights: draw none

	// Repaint highlights (AppserverConfig "show_repaints"): screen rects
	// blended yellow, taken away 250 ms after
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





