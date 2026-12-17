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
 
#include <stdlib.h>
#include <macros.h>
#include <gui/window.h>
#include "toplayer.h"
#include "server.h"
#include "ddriver.h"
#include "bitmap.h"
#include "sprite.h"
#include "config.h"
#include "metrics.h"

using namespace os;

/* The repaint highlight: blended over what was drawn, for 250 ms */
static const Color32_s REPAINT_COLOUR( 255, 220, 0, 90 );
static const bigtime_t REPAINT_TIME = 250000LL;

/* Shadow screen damage: what was drawn into the shadow screen since the
   last Present().  Windows without a backbuffer draw into it from their own
   threads with g_cLayerGate only locked (shared), so it has its own lock.
   The rects are gathered cheaply (a run of glyphs merges into one rect) and
   put into a region when presented. */
SrvBitmap* g_pcShadowBitmap = NULL;
static Locker s_cDamageLock( "shadow_damage" );
static std::vector<IRect> s_cDamageRects;
static Region s_cDamageReg;
static const uint MAX_DAMAGE_RECTS = 64;

void note_shadow_damage( SrvBitmap* pcDst, const IRect& cRect )
{
	if( pcDst == NULL || pcDst != g_pcShadowBitmap || !cRect.IsValid() )
		return;
	s_cDamageLock.Lock();
	if( !s_cDamageRects.empty() )
	{
		IRect& cLast = s_cDamageRects.back();
		if( cLast.Includes( cRect ) )
		{
			s_cDamageLock.Unlock();
			return;
		}
		/* Merge with the last rect if their union isn't much bigger */
		IRect cUnion = cLast | cRect;
		if( compositor::Area( cUnion ) <= ( compositor::Area( cLast ) + compositor::Area( cRect ) ) * 5 / 4 + 256 )
		{
			cLast = cUnion;
			s_cDamageLock.Unlock();
			return;
		}
	}
	if( s_cDamageRects.size() >= MAX_DAMAGE_RECTS )
	{
		for( uint i = 0; i < s_cDamageRects.size(); ++i )
			s_cDamageReg.Include( s_cDamageRects[i] );
		s_cDamageRects.clear();
	}
	s_cDamageRects.push_back( cRect );
	s_cDamageLock.Unlock();
}

static bool shadow_damage_pending()
{
	s_cDamageLock.Lock();
	bool bPending = !s_cDamageRects.empty() || !s_cDamageReg.IsEmpty();
	s_cDamageLock.Unlock();
	return ( bPending );
}

static void take_shadow_damage( Region* pcDamage )
{
	s_cDamageLock.Lock();
	for( uint i = 0; i < s_cDamageRects.size(); ++i )
		s_cDamageReg.Include( s_cDamageRects[i] );
	s_cDamageRects.clear();
	ClipRect* pcClip;
	ENUMCLIPLIST( &s_cDamageReg.m_cRects, pcClip )
		pcDamage->Include( pcClip->m_cBounds );
	s_cDamageReg.Clear();
	s_cDamageLock.Unlock();
}

static void clear_shadow_damage()
{
	s_cDamageLock.Lock();
	s_cDamageRects.clear();
	s_cDamageReg.Clear();
	s_cDamageLock.Unlock();
}

TopLayer::TopLayer( SrvBitmap* pcBitmap ) : Layer( pcBitmap ), m_cFlashLock( "repaint_flashes" )
{
	m_pcTranslucentReg = NULL;
	m_pcPrevTranslucentReg = NULL;
	m_bComposeTranslucent = false;
	m_pcFrontBitmap = pcBitmap;
	m_pcShadowBitmap = NULL;
	m_nPresentHold = 0;
	m_bNoFlash = false;
	m_bCursorOverlay = false;

	AppserverConfig* pcConfig = AppserverConfig::GetInstance();
	_SetupShadow( pcConfig == NULL || pcConfig->GetShadowScreen() );
}

/* The bitmap the TopLayer and the windows without a backbuffer draw into:
   not Layer::SetBitmap(), which would set it for the windows with one too */
void TopLayer::_SetTarget( SrvBitmap* pcTarget )
{
	if( m_pcBitmap == pcTarget )
		return;
	m_pcBitmap = pcTarget;
	m_bFontPalletteValid = false;
	for( Layer* pcChild = m_pcBottomChild; NULL != pcChild; pcChild = pcChild->m_pcHigherSibling )
	{
		if( pcChild->m_pcBackbuffer == NULL && pcChild->m_pcBitmap != NULL )
			pcChild->SetBitmap( pcTarget );
	}
}

/* Allocates (or frees) the shadow screen to match the front: its size and
   colour space, in system memory */
void TopLayer::_SetupShadow( bool bOn )
{
	SrvBitmap* pcFront = m_pcFrontBitmap;
	SrvBitmap* pcOld = m_pcShadowBitmap;
	SrvBitmap* pcShadow = pcOld;

	if( bOn && pcFront != NULL && pcFront->m_nWidth > 0 && pcFront->m_nHeight > 0 )
	{
		if( pcShadow == NULL || pcShadow->m_nWidth != pcFront->m_nWidth || pcShadow->m_nHeight != pcFront->m_nHeight
			|| pcShadow->m_eColorSpc != pcFront->m_eColorSpc )
		{
			pcShadow = new SrvBitmap( pcFront->m_nWidth, pcFront->m_nHeight, pcFront->m_eColorSpc, NULL, 0 );
			if( pcShadow->m_pRaster == NULL )
			{
				dbprintf( "Error: TopLayer: no memory for a %dx%d shadow screen, drawing to the screen\n", pcFront->m_nWidth, pcFront->m_nHeight );
				pcShadow->Release();
				pcShadow = NULL;
			}
			else
			{
				pcShadow->m_pcDriver = pcFront->m_pcDriver;
				pcShadow->m_nFlags = pcFront->m_nFlags;
				/* What is on the screen now, so what isn't redrawn at once
				   (a window waiting for its paint) isn't black */
				if( pcFront->m_pRaster != NULL && pcFront->m_pcDriver != NULL )
					pcFront->m_pcDriver->BltBitmap( pcShadow, pcFront, pcFront->GetBounds(), pcFront->GetBounds(), DM_COPY, 0xff );
				dbprintf( "TopLayer: shadow screen %dx%d\n", pcShadow->m_nWidth, pcShadow->m_nHeight );
			}
		}
	}
	else
		pcShadow = NULL;

	clear_shadow_damage();
	m_pcShadowBitmap = pcShadow;
	g_pcShadowBitmap = pcShadow;
	_SetTarget( pcShadow != NULL ? pcShadow : pcFront );
	if( pcOld != NULL && pcOld != pcShadow )
		pcOld->Release();
	/* The cursor overlay needs the shadow screen (in the constructor,
	   g_pcTopView isn't this yet: the driver asks once it is) */
	_UpdateCursorMode( g_pcTopView == this );
}

void TopLayer::SetShadowScreen( bool bOn )
{
	if( bOn == HasShadowScreen() )
		return;
	_ClearFlashes( 0, true );
	_SetupShadow( bOn );
	/* Everything again, into the new target */
	Invalidate( true );
	SetDirtyRegFlags();
	UpdateRegions();
}

void TopLayer::Present( bool bLate )
{
	if( m_pcShadowBitmap == NULL || m_nPresentHold > 0 )
		return;

	Region cDamage;
	take_shadow_damage( &cDamage );
	if( cDamage.IsEmpty() )
		return;

	const bigtime_t nStart = compositor::Now();
	int nRects = 0;
	int64 nPixels = 0;
	_CopyToFront( cDamage, true, false, &nRects, &nPixels );
	if( g_bCompositorMetrics && nRects > 0 )
		compositor::AddPresent( nRects, nPixels, get_system_time() - nStart, bLate );
}

/* Copies cRegion (screen coordinates) from the shadow screen to the front.
   With the cursor overlay, what of it is under the cursor is put together
   with the cursor first (_DrawCursor()), so the front never shows the
   screen without the cursor; bCursorMoved: the cursor is drawn again even
   if nothing under it changed.  bFlash: the copied rects get the repaint
   highlight (show_repaints). */
void TopLayer::_CopyToFront( Region& cRegion, bool bFlash, bool bCursorMoved, int* pnRects, int64* pnPixels )
{
	const IRect cScreen = m_pcFrontBitmap->GetBounds();
	cRegion.Intersect( Region( cScreen ) );
	cRegion.Optimize();

	m_cCursor.Lock();
	IRect cCursor;
	bool bDrawCursor = false;
	if( m_bCursorOverlay && m_cCursor.HasImage() )
	{
		cCursor = m_cCursor.GetBounds() & cScreen;
		if( cCursor.IsValid() )
		{
			Region cUnder( cRegion );
			cUnder.Intersect( Region( cCursor ) );
			bDrawCursor = bCursorMoved || !cUnder.IsEmpty();
			if( !cUnder.IsEmpty() )
			{
				cRegion.Exclude( cCursor );
				cRegion.Optimize();
			}
		}
	}

	if( cRegion.IsEmpty() && !bDrawCursor )
	{
		m_cCursor.Unlock();
		return;
	}

	IRect cHide = cRegion.IsEmpty() ? cCursor : cRegion.GetBounds();
	if( bDrawCursor )
		cHide |= cCursor;
	DisplayDriver* pcDriver = m_pcFrontBitmap->m_pcDriver;
	ClipRect* pcClip;

	SrvSprite::Hide( cHide );	// other sprites (drag and drop, applications')
	ENUMCLIPLIST( &cRegion.m_cRects, pcClip )
	{
		pcDriver->BltBitmap( m_pcFrontBitmap, m_pcShadowBitmap, pcClip->m_cBounds, pcClip->m_cBounds, DM_COPY, 0xff );
		( *pnRects )++;
		*pnPixels += compositor::Area( pcClip->m_cBounds );
	}
	if( bDrawCursor )
	{
		_DrawCursor( cCursor );
		( *pnRects )++;
		*pnPixels += compositor::Area( cCursor );
	}
	if( bFlash && g_bShowRepaints )
	{
		ENUMCLIPLIST( &cRegion.m_cRects, pcClip )
			_FlashRect( m_pcFrontBitmap, pcClip->m_cBounds );
	}
	SrvSprite::Unhide();
	m_cCursor.Unlock();
}

/* The cursor put together with the shadow screen under it in a small
   bitmap in system memory, then copied to the front in one go: nothing is
   read from video memory and the cursor never flickers.  m_cCursor locked. */
void TopLayer::_DrawCursor( const IRect& cRect )
{
	SrvBitmap* pcScratch = m_cCursor.GetScratch( m_pcFrontBitmap );
	if( pcScratch == NULL )
		return;
	DisplayDriver* pcDriver = m_pcFrontBitmap->m_pcDriver;
	const IRect cLocal = cRect - cRect.LeftTop();
	pcDriver->BltBitmap( pcScratch, m_pcShadowBitmap, cRect, cLocal, DM_COPY, 0xff );
	m_cCursor.Draw( pcScratch, cRect, cRect.LeftTop() );
	pcDriver->BltBitmap( m_pcFrontBitmap, pcScratch, cLocal, cRect, DM_COPY, 0xff );
}

/* Whether the compositor draws the cursor: the setting, and a shadow
   screen to draw it from.  bTellDriver: the DisplayDriver gives its image
   to the overlay, or makes its sprite again. */
void TopLayer::_UpdateCursorMode( bool bTellDriver )
{
	AppserverConfig* pcConfig = AppserverConfig::GetInstance();
	const bool bOn = m_pcShadowBitmap != NULL && ( pcConfig == NULL || pcConfig->GetCursorOverlay() );
	if( bOn == m_bCursorOverlay )
		return;
	if( !bOn )
	{
		/* Take the overlay's cursor off the screen */
		m_cCursor.Lock();
		IRect cOld = m_cCursor.HasImage() ? m_cCursor.GetBounds() : IRect();
		m_bCursorOverlay = false;
		m_cCursor.SetImage( NULL, IPoint() );
		m_cCursor.Unlock();
		if( cOld.IsValid() && m_pcShadowBitmap != NULL )
		{
			Region cRestore( cOld );
			int nRects = 0;
			int64 nPixels = 0;
			_CopyToFront( cRestore, false, false, &nRects, &nPixels );
		}
	}
	else
		m_bCursorOverlay = true;
	dbprintf( "TopLayer: cursor %s\n", m_bCursorOverlay ? "drawn by the compositor" : "sprite" );
	if( bTellDriver && g_pcDispDrv != NULL )
		g_pcDispDrv->CursorOverlayChanged();
}

void TopLayer::SetCursorOverlay( bool bOn )
{
	(void)bOn;	// read from the config, with the shadow screen
	_UpdateCursorMode( true );
}

void TopLayer::SetCursorImage( SrvBitmap* pcImage, const IPoint& cHotSpot, const IPoint& cPos )
{
	m_cCursor.Lock();
	Region cDamage;
	if( m_cCursor.HasImage() )
		cDamage.Include( m_cCursor.GetBounds() );
	m_cCursor.SetImage( m_bCursorOverlay ? pcImage : NULL, cHotSpot );
	m_cCursor.SetPosition( cPos );
	m_cCursor.Unlock();
	if( m_pcShadowBitmap == NULL )
		return;
	int nRects = 0;
	int64 nPixels = 0;
	_CopyToFront( cDamage, false, true, &nRects, &nPixels );
}

void TopLayer::MoveCursorOverlay( const IPoint& cPos )
{
	if( !m_bCursorOverlay || m_pcShadowBitmap == NULL )
		return;
	const bigtime_t nStart = compositor::Now();
	m_cCursor.Lock();
	if( cPos == m_cCursor.GetPosition() )
	{
		m_cCursor.Unlock();
		return;
	}
	Region cDamage;
	if( m_cCursor.HasImage() )
		cDamage.Include( m_cCursor.GetBounds() );
	m_cCursor.SetPosition( cPos );
	m_cCursor.Unlock();
	int nRects = 0;
	int64 nPixels = 0;
	_CopyToFront( cDamage, true, true, &nRects, &nPixels );
	if( g_bCompositorMetrics )
		compositor::AddCursorMove( get_system_time() - nStart );
}

/* What the DisplayDriver asks (ddriver.h) */
bool cursor_overlay_active()
{
	return ( g_pcTopView != NULL && g_pcTopView->HasCursorOverlay() );
}

void cursor_overlay_set_image( SrvBitmap* pcImage, const IPoint& cHotSpot, const IPoint& cPos )
{
	if( g_pcTopView != NULL )
		g_pcTopView->SetCursorImage( pcImage, cHotSpot, cPos );
}

void cursor_overlay_move( const IPoint& cPos )
{
	if( g_pcTopView != NULL )
		g_pcTopView->MoveCursorOverlay( cPos );
}

/* Blends the repaint highlight over cRect of pcDst (the screen) and
   remembers it, to take it away later */
void TopLayer::_FlashRect( SrvBitmap* pcDst, const IRect& cRect )
{
	if( m_bNoFlash || !cRect.IsValid() )
		return;
	pcDst->m_pcDriver->FillRect( pcDst, cRect, REPAINT_COLOUR, DM_BLEND );
	Flash_s sFlash;
	sFlash.cRect = cRect;
	sFlash.nTime = get_system_time();
	m_cFlashLock.Lock();
	m_cFlashes.push_back( sFlash );
	m_cFlashLock.Unlock();
}

/* Takes away the repaint highlights older than REPAINT_TIME (all if bAll):
   copied again from the shadow screen, which never has them, or without
   one composed again from the windows' backbuffers */
void TopLayer::_ClearFlashes( bigtime_t nNow, bool bAll )
{
	Region cClear;
	m_cFlashLock.Lock();
	for( uint i = 0; i < m_cFlashes.size(); )
	{
		if( bAll || nNow - m_cFlashes[i].nTime >= REPAINT_TIME )
		{
			cClear.Include( m_cFlashes[i].cRect );
			m_cFlashes.erase( m_cFlashes.begin() + i );
		}
		else
			++i;
	}
	m_cFlashLock.Unlock();
	if( cClear.IsEmpty() )
		return;
	cClear.Intersect( Region( m_pcFrontBitmap->GetBounds() ) );
	cClear.Optimize();
	if( cClear.IsEmpty() )
		return;

	if( m_pcShadowBitmap != NULL )
	{
		int nRects = 0;
		int64 nPixels = 0;
		_CopyToFront( cClear, false, false, &nRects, &nPixels );
	}
	else
	{
		m_bNoFlash = true;
		ComposeRegion( cClear );
		m_bNoFlash = false;
	}
}

bool TopLayer::NeedsTick( bigtime_t nNow )
{
	if( m_pcShadowBitmap != NULL && shadow_damage_pending() )
		return ( true );
	bool bNeeded = false;
	m_cFlashLock.Lock();
	if( !m_cFlashes.empty() && ( !g_bShowRepaints || nNow - m_cFlashes.front().nTime >= REPAINT_TIME ) )
		bNeeded = true;
	m_cFlashLock.Unlock();
	return ( bNeeded );
}

void TopLayer::Tick( bigtime_t nNow )
{
	Present( true );
	_ClearFlashes( nNow, !g_bShowRepaints );
}

/* Compositing.  Every window border with a backbuffer keeps its pixels, so
   the screen can be put together from them.  A window's shape may have
   translucent pixels (antialiased corners): the windows below aren't hidden
   there, and the screen there is composed bottom to top, each window's own
   translucent pixels blended (DM_BLEND, per-pixel alpha) over what's below.
   Everywhere else a window is opaque and copied as before.  A window without
   a backbuffer has no translucent pixels. */

static void include_offset( Region* pcDst, const Region& cSrc, const IPoint& cOffset )
{
	ClipRect* pcClip;
	ENUMCLIPLIST( &cSrc.m_cRects, pcClip )
		pcDst->Include( pcClip->m_cBounds + cOffset );
}

/* The child's translucent pixels on the screen, or NULL */
Region* TopLayer::_GetTranslucentRegion( Layer* pcChild ) const
{
	if( pcChild->m_pcTranslucentReg == NULL || pcChild->m_pcBackbuffer == NULL || pcChild->m_nHideCount > 0 )
		return ( NULL );
	Region* pcReg = new Region();
	include_offset( pcReg, *pcChild->m_pcTranslucentReg, pcChild->GetILeftTop() );
	pcReg->Intersect( Region( GetIBounds() ) );
	if( pcReg->IsEmpty() )
	{
		delete pcReg;
		return ( NULL );
	}
	return ( pcReg );
}

/* What of the screen the child hides: its frame, or its shape, less its
   translucent pixels */
Region* TopLayer::_GetOpaqueRegion( Layer* pcChild ) const
{
	Region* pcReg = new Region();
	if( pcChild->m_pcShapeConstrainReg != NULL )
		include_offset( pcReg, *pcChild->m_pcShapeConstrainReg, pcChild->GetILeftTop() );
	else
		pcReg->Include( pcChild->GetIFrame() );
	pcReg->Intersect( Region( GetIBounds() ) );
	Region* pcTranslucent = _GetTranslucentRegion( pcChild );
	if( pcTranslucent != NULL )
	{
		pcReg->Exclude( *pcTranslucent );
		delete pcTranslucent;
	}
	return ( pcReg );
}

void TopLayer::ComposeRegion( const Region& cScreen )
{
	if( cScreen.IsEmpty() || m_pcBitmap == NULL )
		return;

	const bigtime_t nStart = compositor::Now();
	int nBlendRects = 0;
	int64 nBlendPixels = 0;
	/* The shadow screen isn't on the screen: no cursor to hide in it */
	const bool bShadow = m_pcShadowBitmap != NULL;
	if( !bShadow )
		SrvSprite::Hide( cScreen.GetBounds() );
	for( Layer* pcChild = m_pcBottomChild; NULL != pcChild; pcChild = pcChild->m_pcHigherSibling )
	{
		if( pcChild->m_nHideCount > 0 || pcChild->m_pcBackbuffer == NULL || pcChild->m_pcVisibleFullReg == NULL )
			continue;

		Region cDst( *pcChild->m_pcVisibleFullReg );
		cDst.Intersect( cScreen );
		if( cDst.IsEmpty() )
			continue;

		const IPoint cLeftTop = pcChild->GetILeftTop();
		Region* pcTranslucent = _GetTranslucentRegion( pcChild );
		Region cBlend;
		if( pcTranslucent != NULL )
		{
			cBlend.Set( cDst );
			cBlend.Intersect( *pcTranslucent );
			cDst.Exclude( *pcTranslucent );
			delete pcTranslucent;
		}

		ClipRect* pcClip;
		ENUMCLIPLIST( &cDst.m_cRects, pcClip )
			m_pcBitmap->m_pcDriver->BltBitmap( m_pcBitmap, pcChild->m_pcBackbuffer, pcClip->m_cBounds - cLeftTop, pcClip->m_cBounds, DM_COPY, 0xff );
		if( !cBlend.IsEmpty() )
			pcChild->ApplyEdgeAlpha();	// a kept shape (SetCornerRadius(), SetShapeMask()): its edge alpha
		ENUMCLIPLIST( &cBlend.m_cRects, pcClip )
		{
			m_pcBitmap->m_pcDriver->BltBitmap( m_pcBitmap, pcChild->m_pcBackbuffer, pcClip->m_cBounds - cLeftTop, pcClip->m_cBounds, DM_BLEND, 0xff );
			nBlendRects++;
			nBlendPixels += compositor::Area( pcClip->m_cBounds );
		}
	}
	/* Without a shadow screen the highlight goes straight on the screen
	   (with one, Present() puts it on what it copies) */
	if( g_bShowRepaints && !bShadow && !m_bNoFlash )
	{
		ClipRect* pcClip;
		ENUMCLIPLIST( &cScreen.m_cRects, pcClip )
			_FlashRect( m_pcBitmap, pcClip->m_cBounds );
	}
	if( !bShadow )
		SrvSprite::Unhide();
	if( g_bCompositorMetrics )
		compositor::AddCompose( nBlendRects, nBlendPixels, get_system_time() - nStart );
}

/* Shows cDst (screen coordinates, in the child's visible region) from the
   child's backbuffer: copied, but what is translucent (the child's or a
   window's above) is left to ComposeRegion(), added to pcCompose */
void TopLayer::_BlitToScreen( Layer* pcChild, Region& cDst, Region* pcCompose, bool* pbSpritesHidden )
{
	if( m_pcTranslucentReg != NULL )
	{
		Region cComposed( cDst );
		cComposed.Intersect( *m_pcTranslucentReg );
		ClipRect* pcClip;
		ENUMCLIPLIST( &cComposed.m_cRects, pcClip )
			pcCompose->Include( pcClip->m_cBounds );
		cDst.Exclude( *m_pcTranslucentReg );
	}

	const IPoint cLeftTop = pcChild->GetILeftTop();
	const bigtime_t nStart = compositor::Now();
	const bool bShadow = m_pcShadowBitmap != NULL;
	int nRects = 0;
	int64 nPixels = 0;
	ClipRect* pcClip;
	ENUMCLIPLIST( &cDst.m_cRects, pcClip )
	{
		const IRect cDstRect = pcClip->m_cBounds;
		nRects++;
		nPixels += compositor::Area( cDstRect );
		/* The shadow screen isn't on the screen: no cursor to hide in it */
		if( bShadow )
		{
			m_pcBitmap->m_pcDriver->BltBitmap( m_pcBitmap, pcChild->m_pcBackbuffer, cDstRect - cLeftTop, cDstRect, DM_COPY, 0xff );
			continue;
		}
		if( *pbSpritesHidden == false && SrvSprite::CoveredByRect( cDstRect ) )
		{
			SrvSprite::HideForCopy( cDstRect );
			*pbSpritesHidden = true;
		}
		if( *pbSpritesHidden == false && SrvSprite::DoIntersect( cDstRect ) )
		{
			SrvSprite::Hide();
			*pbSpritesHidden = true;
		}
		m_pcBitmap->m_pcDriver->BltBitmap( m_pcBitmap, pcChild->m_pcBackbuffer, cDstRect - cLeftTop, cDstRect, DM_COPY, 0xff );
		if( g_bShowRepaints && !m_bNoFlash )
			_FlashRect( m_pcBitmap, cDstRect );
	}
	if( g_bCompositorMetrics )
		compositor::AddBlit( nRects, nPixels, get_system_time() - nStart );
}



/** Reallocates the backbuffer of a layer.
 * \par Description:
 * Called by layers which are attached to the top layer (the window borders
 * and the window selector) when their frame has changed. The method will reallocate
 * the backbuffer if necessary.
 * \param pcChild - Pointer to the layer.
 * \param cFrame - New frame of the layer.
 * \author Arno Klenke
 *****************************************************************************/
void TopLayer::LayerFrameChanged( Layer* pcChild, IRect cFrame )
{
	SrvBitmap* pcBackbuffer = NULL;
	
	if( pcChild->GetWindow() != NULL && ( pcChild->GetWindow()->GetFlags() & WND_SINGLEBUFFER ) )
		return;
	
	__assertw( m_pcBitmap != NULL );
	
	/* Do not reallocate the backbuffer if there is already one with a matching size */
	if( pcChild->m_pcBackbuffer != NULL  && cFrame.IsValid() )
		if( abs( cFrame.Width() -  ( pcChild->m_pcBackbuffer->m_nWidth - 11 ) ) < 10
			&& abs( cFrame.Height() - ( pcChild->m_pcBackbuffer->m_nHeight - 11 ) ) < 10 &&
			m_pcBitmap->m_eColorSpc == pcChild->m_pcBackbuffer->m_eColorSpc )
	{
		pcChild->SetBitmap( pcChild->m_pcBackbuffer );
		return;
	}


	if( cFrame.IsValid() )
	{
		/* Allocate the new backbuffer: in video memory, unless there's a
		   shadow screen (in system memory: copying and blending from
		   video memory to it would read video memory, which is slow) */
		if( m_pcShadowBitmap == NULL )
			pcBackbuffer = m_pcBitmap->m_pcDriver->AllocateBitmap( cFrame.Width() + 11, cFrame.Height() + 11,
													m_pcBitmap->m_eColorSpc );
		if( pcBackbuffer != NULL )
		{
			pcBackbuffer->m_pcDriver = m_pcBitmap->m_pcDriver;
			__assertw( pcBackbuffer->m_pRaster != NULL );
			//dbprintf( "Reallocated backbuffer %i %i\n", cFrame.Width() + 1, cFrame.Height() + 1 );			
		} 
		// No (more) video memory for it: a backbuffer in system memory, so
		// every window has one (compositing needs them), whatever the driver
		else {
			pcBackbuffer = new SrvBitmap( cFrame.Width() + 11, cFrame.Height() + 11, 
													m_pcBitmap->m_eColorSpc, NULL, 0 );
			if( pcBackbuffer != NULL )
			{
				pcBackbuffer->m_pcDriver = m_pcBitmap->m_pcDriver;
				__assertw( pcBackbuffer->m_pRaster != NULL );
				//dbprintf( "Reallocated backbuffer %i %i\n", cFrame.Width() + 1, cFrame.Height() + 1 );
			}
		}
	}
	if( pcChild->m_pcBackbuffer != NULL )
	{
		/* Copy and release the old one */
		SrvBitmap* pcOldBuffer = pcChild->m_pcBackbuffer;
		if( pcBackbuffer != NULL )
		{
			IRect cBlitRect = IRect( 0, 0, pcOldBuffer->m_nWidth - 1, pcOldBuffer->m_nHeight - 1 )
						& IRect( 0, 0, pcBackbuffer->m_nWidth - 1, pcBackbuffer->m_nHeight - 1 );
			if( cBlitRect.IsValid() )			
				pcBackbuffer->m_pcDriver->BltBitmap( pcBackbuffer, pcOldBuffer, cBlitRect, cBlitRect, DM_COPY, 0xff );
			/* Fill new areas with the default color */
			if( pcBackbuffer->m_nWidth > pcOldBuffer->m_nWidth )
				pcBackbuffer->m_pcDriver->FillRect( pcBackbuffer, os::IRect( pcOldBuffer->m_nWidth, 0, pcBackbuffer->m_nWidth - 1, pcBackbuffer->m_nHeight - 1 ),
													os::get_default_color( COL_NORMAL ), DM_COPY );
			if( pcBackbuffer->m_nHeight > pcOldBuffer->m_nHeight )
				pcBackbuffer->m_pcDriver->FillRect( pcBackbuffer, os::IRect( 0, pcOldBuffer->m_nHeight, pcBackbuffer->m_nWidth - 1, pcBackbuffer->m_nHeight - 1 ),
													os::get_default_color( COL_NORMAL ), DM_COPY );													
		} else {
			if( cFrame.IsValid() )
			{
				dbprintf("Error: Failed to allocate new backbuffer -> falling back to single buffer!\n" );
				/* Fall back to singlebuffer */
				pcChild->Invalidate( true );
				if( pcChild->GetWindow() != NULL )
					pcChild->GetWindow()->SetFlags( pcChild->GetWindow()->GetFlags() | WND_SINGLEBUFFER );
			}
		}
		pcOldBuffer->Release();
		//dbprintf( "Released old backbuffer\n" );
	}
	else if( pcBackbuffer != NULL )
	{
		/* New backbuffer */
		pcBackbuffer->m_pcDriver->FillRect( pcBackbuffer, os::IRect( 0, 0, pcBackbuffer->m_nWidth - 1, pcBackbuffer->m_nHeight - 1 ),
													os::get_default_color( COL_NORMAL ), DM_COPY );													
		pcChild->Invalidate( true );
	}
	pcChild->m_pcBackbuffer = pcBackbuffer;
	if( pcBackbuffer == NULL )
		pcChild->SetBitmap( m_pcBitmap );
	else
		pcChild->SetBitmap( pcBackbuffer );
	// Smooth or stepped corners go with the backbuffer
	pcChild->UpdateKeptShape();
}

/** Frees the backbuffer of all layers.
 * \par Description:
 * Called before a screen mode change to free all backbuffers. This is necessary
 * if the videodriver uses the memory manager of the DisplayDriver class. If we
 * wouldn’t do this then this allocation could fail.
 * been changed.
 * \author Arno Klenke
 *****************************************************************************/
void TopLayer::FreeBackbuffers( void )
{
	Layer* pcChild;
	
	for( pcChild = m_pcBottomChild; NULL != pcChild; pcChild = pcChild->m_pcHigherSibling )
	{
		if( pcChild->m_pcBackbuffer != NULL )
		{
			pcChild->m_pcBackbuffer->Release();
			pcChild->m_pcBackbuffer = NULL;
			pcChild->SetBitmap( NULL );
		}
	}
}

/** Redraws a layer.
 * \par Description:
 * Called from various places. It will redraw a layer.
 * \param pcBackbufferedLayer - The backbuffered layer.
 * \param pcChild - Pointer to the layer.
 * \param bRedrawChildren - If true then also the child areas will be updated.
 * \author Arno Klenke
 *****************************************************************************/
void TopLayer::RedrawLayer( Layer* pcBackbufferedLayer, Layer* pcChild, bool bRedrawChildren )
{
	ClipRect* pcWindowClip;
	ClipRect* pcLayerClip;
	if( pcChild->m_nHideCount > 0 || pcChild->m_pcBitmapReg == NULL ) 
		return;
		
	if( pcChild->GetWindow() != NULL && ( pcChild->GetWindow()->GetPaintCounter() > 0 /* || pcChild->GetWindow()->HasPendingSizeEvents( this )*/ ))
	{
		pcChild->m_bNeedsRedraw = true;
		return;
	}
	
	
	if( pcBackbufferedLayer->m_pcBackbuffer == NULL || pcBackbufferedLayer->m_pcVisibleFullReg == NULL )
		return;
		
	IPoint cTopLeft = IPoint( pcChild->ConvertToRoot( Point( 0, 0 ) ) );
	
	__assertw( m_pcBitmap != NULL );
	
	const bool bShadow = m_pcShadowBitmap != NULL;
	if( !bShadow )
		SrvSprite::Hide( pcChild->GetIBounds() + cTopLeft );
	
	/* Intersect the visible region of the directly connected layer with the visible region of the layer */		
	Region cDst;
	ENUMCLIPLIST( ( bRedrawChildren ? &pcChild->m_pcBitmapFullReg->m_cRects : &pcChild->m_pcBitmapReg->m_cRects ), pcLayerClip )
		cDst.Include( pcLayerClip->m_cBounds + cTopLeft );
	cDst.Intersect( *pcBackbufferedLayer->m_pcVisibleFullReg );
	(void)pcWindowClip;

	Region cCompose;
	bool bSpritesHidden = true;	// hidden above
	_BlitToScreen( pcBackbufferedLayer, cDst, &cCompose, &bSpritesHidden );
	ComposeRegion( cCompose );
	
	if( !bShadow )
		SrvSprite::Unhide();
	Present();
}


/** Reallocates the backbuffer of all layers.
 * \par Description:
 * This method overrides the implementation in the Layer class. It will
 * reallocate the backbuffer of all layers because the colorspace might have
 * been changed.
 * \author Arno Klenke
 *****************************************************************************/
void TopLayer::SetFrame( const os::Rect& cRect )
{
	Layer::SetFrame( cRect );
	Layer* pcChild;

	/* The screen mode changed: a shadow screen of the new size, before the
	   backbuffers (they take its colour space).  The setting is read again
	   here too. */
	_ClearFlashes( 0, true );
	AppserverConfig* pcConfig = AppserverConfig::GetInstance();
	_SetupShadow( pcConfig == NULL || pcConfig->GetShadowScreen() );
	
	for( pcChild = m_pcBottomChild; NULL != pcChild; pcChild = pcChild->m_pcHigherSibling )
	{
		LayerFrameChanged( pcChild, pcChild->GetIFrame() );
	}
}


static int SortCmp( const void *pNode1, const void *pNode2 )
{
	ClipRect *pcClip1 = *( ( ClipRect ** ) pNode1 );
	ClipRect *pcClip2 = *( ( ClipRect ** ) pNode2 );


	if( pcClip1->m_cBounds.left > pcClip2->m_cBounds.right && pcClip1->m_cBounds.right < pcClip2->m_cBounds.left )
	{
		if( pcClip1->m_cMove.x < 0 )
		{
			return ( pcClip1->m_cBounds.left - pcClip2->m_cBounds.left );
		}
		else
		{
			return ( pcClip2->m_cBounds.left - pcClip1->m_cBounds.left );
		}
	}
	else
	{
		if( pcClip1->m_cMove.y < 0 )
		{
			return ( pcClip1->m_cBounds.top - pcClip2->m_cBounds.top );
		}
		else
		{
			return ( pcClip2->m_cBounds.top - pcClip1->m_cBounds.top );
		}
	}
}


/** Updates moved layers.
 * \par Description:
 * This method overrides the implementation in the Layer class. It will move the
 * content of moved layers. We use framebuffer to framebuffer blits for non
 * backbuffered windows and videomemory to framebuffer blits otherwise.
 * \author Arno Klenke
 *****************************************************************************/
void TopLayer::MoveChilds( void )
{
	Layer* pcChild;
	ClipRect* pcClip;
	
	/* Update the contents of the moved layers */
	for( pcChild = m_pcBottomChild; NULL != pcChild; pcChild = pcChild->m_pcHigherSibling )
	{
		if( pcChild->m_nHideCount == 0 && pcChild->m_cDeltaMove != IPoint( 0, 0 ) )
		{
			if( pcChild->m_bHasInvalidRegs && pcChild->m_pcVisibleFullReg != NULL )
			{
				if( pcChild->m_pcBackbuffer == NULL && pcChild->m_pcPrevVisibleFullReg != NULL )
				{
					Region cCopy;
					ClipRect* pcOldClip = NULL;
					ClipRect* pcNewClip = NULL;
					int nCount = 0;
					IPoint cChildMove( pcChild->m_cDeltaMove );
				
					ENUMCLIPLIST( &pcChild->m_pcPrevVisibleFullReg->m_cRects, pcOldClip )
					{
						ENUMCLIPLIST( &pcChild->m_pcVisibleFullReg->m_cRects, pcNewClip )
						{
							IRect cRect = ( pcOldClip->m_cBounds + cChildMove ) & pcNewClip->m_cBounds;
							if( cRect.IsValid() )
							{
								nCount++;
								cCopy.AddRect( cRect );
							}
						}
					}
					
					if( nCount == 0 )
					{
						continue;
					}
				
					ClipRect **apsClips = new ClipRect *[nCount];

					for( int i = 0; i < nCount; ++i )
					{
						apsClips[i] = cCopy.m_cRects.RemoveHead();
						apsClips[i]->m_cMove = cChildMove;
						__assertw( apsClips[i] != NULL );
					}
					qsort( apsClips, nCount, sizeof( ClipRect * ), SortCmp );

					for( int i = 0; i < nCount; ++i )
					{
						ClipRect *pcClip = apsClips[i];
	
						m_pcBitmap->m_pcDriver->BltBitmap( m_pcBitmap, m_pcBitmap, pcClip->m_cBounds - cChildMove, pcClip->m_cBounds, DM_COPY, 0xff );
						Region::FreeClipRect( pcClip );
					}
					delete[]apsClips;
				}
				else if( pcChild->m_pcBackbuffer != NULL )
				{			
					/* Mark the invalid regions */
					pcChild->m_bForceRedraw = true;
					ENUMCLIPLIST( &pcChild->m_pcVisibleFullReg->m_cRects, pcClip )
					{
						IRect cDstRect = pcClip->m_cBounds;
						if( cDstRect.IsValid() ) {
							if( pcChild->m_pcVisibleDamageReg == NULL )
								pcChild->m_pcVisibleDamageReg = new Region( cDstRect - pcChild->GetIFrame().LeftTop() );
							else
								pcChild->m_pcVisibleDamageReg->AddRect( cDstRect - pcChild->GetIFrame().LeftTop() );
						}						
					}
				}
			}
		}
	}
	
	delete( m_pcPrevBitmapFullReg );
	m_pcPrevBitmapFullReg = NULL;
	
	for( pcChild = m_pcBottomChild; NULL != pcChild; pcChild = pcChild->m_pcHigherSibling )
	{
		pcChild->MoveChilds();
	}
}


/** Updates newly visible areas.
 * \par Description:
 * This method overrides the implementation in the Layer class. It will update newly
 * visible areas of directly connected layer by using backbuffer to framebuffer blits.
 * \author Arno Klenke
 *****************************************************************************/
void TopLayer::InvalidateNewAreas( void )
{
	Layer* pcChild;
	ClipRect* pcClip;
	
	
	Layer::InvalidateNewAreas();
	
	/* Update the contents of layers which have not been moved */
	for( pcChild = m_pcBottomChild; NULL != pcChild; pcChild = pcChild->m_pcHigherSibling )
	{
		if( pcChild->m_cDeltaMove == IPoint( 0, 0 ) && pcChild->m_nHideCount == 0 && 
			pcChild->m_bHasInvalidRegs && pcChild->m_pcVisibleFullReg != NULL && pcChild->m_pcBackbuffer != NULL )
		{
			/* Calculate newly visible areas */
			Region cDamage( *pcChild->m_pcVisibleFullReg );
			
			if( pcChild->m_pcPrevVisibleFullReg != NULL )
				cDamage.Exclude( *pcChild->m_pcPrevVisibleFullReg );
			
			cDamage.Optimize();
			
			if( !cDamage.IsEmpty() )
			{
				/* Mark the invalid regions */
				ENUMCLIPLIST( &cDamage.m_cRects, pcClip )
				{
					if( pcChild->m_pcVisibleDamageReg == NULL )
						pcChild->m_pcVisibleDamageReg = new Region( pcClip->m_cBounds - pcChild->GetIFrame().LeftTop() );
					else
						pcChild->m_pcVisibleDamageReg->AddRect( pcClip->m_cBounds - pcChild->GetIFrame().LeftTop() );
				}
			}
		}
		delete( pcChild->m_pcPrevVisibleFullReg );
		pcChild->m_pcPrevVisibleFullReg = NULL;
	}
	
}


/** Updates the visible areas of the connected layer.
 * \par Description:
 * This method overrides the implementation in the Layer class. It will rebuild
 * the visible areas of the connected layers.
 * \param bForce - Not used here. Just passed to the base implementation.
 * \author Arno Klenke
 *****************************************************************************/
void TopLayer::RebuildRegion( bool bForce )
{
	Layer* pcChild;
	Layer* pcSibling;
	
	
	bool bRebuilt = false;
	
	Layer::RebuildRegion( bForce );
	
	for( pcChild = m_pcBottomChild; NULL != pcChild; pcChild = pcChild->m_pcHigherSibling )
	{
		__assertw( pcChild->m_pcPrevVisibleFullReg == NULL );
		if( !pcChild->m_bHasInvalidRegs && !bForce )
			continue;
			
		pcChild->m_pcPrevVisibleFullReg = pcChild->m_pcVisibleFullReg;
		pcChild->m_pcVisibleFullReg = NULL;
		
		if( pcChild->m_nHideCount > 0 )
		{
			delete( pcChild->m_pcPrevVisibleFullReg );
			pcChild->m_pcPrevVisibleFullReg = NULL;
			continue;
		}
		
		/* Build the visible region of the layer: its shape, less what the
		   windows above hide (not their translucent pixels) */
		pcChild->m_pcVisibleFullReg = new Region( ( pcChild->GetIFrame() & GetIBounds() ) );
		if( pcChild->m_pcShapeConstrainReg != NULL )
			pcChild->m_pcVisibleFullReg->Intersect( *pcChild->m_pcShapeConstrainReg, pcChild->GetILeftTop() );
		for( pcSibling = pcChild->m_pcHigherSibling; NULL != pcSibling; pcSibling = pcSibling->m_pcHigherSibling )
		{
			if( pcSibling->m_nHideCount == 0 && pcSibling->GetIFrame().DoIntersect( pcChild->GetIFrame() ) )
			{
				Region* pcOpaque = _GetOpaqueRegion( pcSibling );
				pcChild->m_pcVisibleFullReg->Exclude( *pcOpaque );
				delete pcOpaque;
			}
		}
		pcChild->m_pcVisibleFullReg->Optimize();
		bRebuilt = true;
	}

	/* All the translucent pixels on the screen; the old ones are composed
	   again after the update (UpdateRegions()), so none is left behind */
	if( bRebuilt || bForce )
	{
		Region* pcTranslucent = NULL;
		for( pcChild = m_pcBottomChild; NULL != pcChild; pcChild = pcChild->m_pcHigherSibling )
		{
			Region* pcChildReg = _GetTranslucentRegion( pcChild );
			if( pcChildReg == NULL )
				continue;
			if( pcTranslucent == NULL )
				pcTranslucent = pcChildReg;
			else
			{
				ClipRect* pcClip;
				ENUMCLIPLIST( &pcChildReg->m_cRects, pcClip )
					pcTranslucent->Include( pcClip->m_cBounds );
				delete pcChildReg;
			}
		}
		if( m_pcPrevTranslucentReg == NULL )
			m_pcPrevTranslucentReg = m_pcTranslucentReg;
		else if( m_pcTranslucentReg != NULL )
		{
			ClipRect* pcClip;
			ENUMCLIPLIST( &m_pcTranslucentReg->m_cRects, pcClip )
				m_pcPrevTranslucentReg->Include( pcClip->m_cBounds );
			delete m_pcTranslucentReg;
		}
		m_pcTranslucentReg = pcTranslucent;
		m_bComposeTranslucent = true;
	}
}

void TopLayer::UpdateIfNeeded()
{
	Layer::UpdateIfNeeded();
	
	Layer* pcChild;
	ClipRect* pcSrcClip;
	ClipRect* pcDstClip;
	
	bool bSpritesHidden = false;
	Region cCompose;	// translucent pixels to put together
	(void)pcDstClip;
	
	__assertw( m_pcBitmap != NULL );
	
	/* Update the contents of layers which have not been moved */
	for( pcChild = m_pcBottomChild; NULL != pcChild; pcChild = pcChild->m_pcHigherSibling )
	{
		if( pcChild->m_nHideCount == 0 && pcChild->m_pcBackbuffer != NULL )
		{
			if( pcChild->GetWindow() != NULL && ( ( pcChild->GetWindow()->GetPaintCounter() > 0 /*
				|| pcChild->GetWindow()->HasPendingSizeEvents( this )*/ ) && !pcChild->m_bForceRedraw ) )
				continue;
			
			pcChild->RebuildRedrawRegion( pcChild );
			
			
			/* Update the layer */
			if( pcChild->m_pcVisibleDamageReg != NULL && !pcChild->m_pcVisibleDamageReg->IsEmpty() )
			{
				pcChild->m_pcVisibleDamageReg->Optimize();
				Region cDst;
				ENUMCLIPLIST( &pcChild->m_pcVisibleDamageReg->m_cRects, pcSrcClip )
					cDst.Include( pcSrcClip->m_cBounds + pcChild->GetIFrame().LeftTop() );
				cDst.Intersect( *pcChild->m_pcVisibleFullReg );
				_BlitToScreen( pcChild, cDst, &cCompose, &bSpritesHidden );
			}
		}	
		pcChild->m_bForceRedraw = false;		
		delete( pcChild->m_pcVisibleDamageReg );
		pcChild->m_pcVisibleDamageReg = NULL;
	}
						
	if( bSpritesHidden )
		SrvSprite::Unhide();

	ComposeRegion( cCompose );
	Present();
}

/** Adds a child to the toplayer.
 * \par Description:
 * This method overrides the implementation in the Layer class. It will call the
 * base implementation but will also create a backbuffer for the layer.
 * \param pcChild - Pointer to the child.
 * \param bTopmost - Just passed to the base implementation.
 * \author Arno Klenke
 *****************************************************************************/
void TopLayer::AddChild( Layer * pcChild, bool bTopmost )
{
	/* Allocate the backbuffer for the child if it is added */
	//dbprintf( "Added %s\n", pcChild->GetName() );
	Layer::AddChild( pcChild, bTopmost );

	LayerFrameChanged( pcChild, pcChild->GetIFrame() );
}


/** Removes a layer from the toplayer.
 * \par Description:
 * This method overrides the implementation in the Layer class. It will call the
 * base implementation but will also delete the visible region of the child.
 * The backbuffer is not deleted here (it is deleted in the destructor of the layer
 * class) because if a view is moved to top it is first removed and then readded.
 * In this case we want to keep the backbuffer.
 * \param pcChild - Pointer to the child.
 * \author Arno Klenke
 *****************************************************************************/
void TopLayer::RemoveChild( Layer * pcChild )
{
	//dbprintf( "Removed %s\n", pcChild->GetName() );
	Layer::RemoveChild( pcChild );
	/* Delete the visible areas of the child */
	delete( pcChild->m_pcVisibleFullReg );
	pcChild->m_pcVisibleFullReg = NULL;
	delete( pcChild->m_pcVisibleDamageReg );
	pcChild->m_pcVisibleDamageReg = NULL;
}


/** Does the necessary steps to update a layer.
 * \par Description:
 * This method overrides the implementation in the Layer class. It works like the
 * base implementation but also draws visible areas of the top layer.
 * \param bForce - If set then the regions will be recalculated even if the 
 *					m_bHasInvalidRegs flag is not set.
 * \author Arno Klenke
 *****************************************************************************/
void TopLayer::UpdateRegions( bool bForce )
{
	const bigtime_t nStart = compositor::Now();
	m_nPresentHold++;	// presented once, at the end
	RebuildRegion( bForce );
	MoveChilds();
	InvalidateNewAreas();
	
	if( m_bHasInvalidRegs && m_pcParent == NULL && m_pcBitmap != NULL && m_pcDamageReg != NULL )
	{
		if( m_pcBitmap == m_pcFrontBitmap || m_pcBitmap == m_pcShadowBitmap )
		{
			/* Update the content of the top layer */
			ClipRect *pcClip;
			Color32_s sColor( 0, 0, 0, 255 );
			IPoint cTopLeft( ConvertToRoot( Point( 0, 0 ) ) );

			Region cDrawReg( *m_pcBitmapReg );

			cDrawReg.Intersect( *m_pcDamageReg );

			ENUMCLIPLIST( &cDrawReg.m_cRects, pcClip )
			{
				m_pcBitmap->m_pcDriver->FillRect( m_pcBitmap, pcClip->m_cBounds + cTopLeft, sColor, DM_COPY );
			}
		}
		delete m_pcDamageReg;

		m_pcDamageReg = NULL;
	}
	

	UpdateIfNeeded();

	/* Where translucent pixels were and are: composed again, so a window
	   moved, resized or hidden leaves no blended edge behind */
	if( m_bComposeTranslucent )
	{
		m_bComposeTranslucent = false;
		Region cCompose;
		ClipRect* pcClip;
		if( m_pcPrevTranslucentReg != NULL )
			ENUMCLIPLIST( &m_pcPrevTranslucentReg->m_cRects, pcClip )
				cCompose.Include( pcClip->m_cBounds );
		if( m_pcTranslucentReg != NULL )
			ENUMCLIPLIST( &m_pcTranslucentReg->m_cRects, pcClip )
				cCompose.Include( pcClip->m_cBounds );
		ComposeRegion( cCompose );
		delete m_pcPrevTranslucentReg;
		m_pcPrevTranslucentReg = NULL;
	}
		
	ClearDirtyRegFlags();
	m_nPresentHold--;
	Present();
	if( g_bCompositorMetrics )
		compositor::AddUpdate( get_system_time() - nStart );
}









