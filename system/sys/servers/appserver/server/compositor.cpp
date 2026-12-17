/*
 *  The Syllable application server
 *  The compositor: the shadow screen, presenting, repaint highlights and
 *  the mouse cursor drawn over the screen (compositor.h)
 *
 *  This program is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 */

#include "compositor.h"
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

Compositor::Compositor( TopLayer* pcTop, SrvBitmap* pcFront ) : m_cFlashLock( "repaint_flashes" )
{
	m_pcTop = pcTop;
	m_pcFrontBitmap = pcFront;
	m_pcShadowBitmap = NULL;
	m_nPresentHold = 0;
	m_bNoFlash = false;
	m_bCursorOverlay = false;
}

Compositor::~Compositor()
{
	/* The TopLayer lives as long as the appserver: nothing to free, as before */
}

/* Allocates (or frees) the shadow screen to match the front: its size and
   colour space, in system memory */
void Compositor::SetupShadow( bool bOn )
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
	m_pcTop->_SetTarget( pcShadow != NULL ? pcShadow : pcFront );
	if( pcOld != NULL && pcOld != pcShadow )
		pcOld->Release();
	/* The cursor overlay needs the shadow screen (in the constructor,
	   g_pcTopView isn't this yet: the driver asks once it is) */
	UpdateCursorMode( g_pcTopView == m_pcTop );
}

void Compositor::Present( bool bLate )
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
void Compositor::_CopyToFront( Region& cRegion, bool bFlash, bool bCursorMoved, int* pnRects, int64* pnPixels )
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
			FlashRect( m_pcFrontBitmap, pcClip->m_cBounds );
	}
	SrvSprite::Unhide();
	m_cCursor.Unlock();
}

/* The cursor put together with the shadow screen under it in a small
   bitmap in system memory, then copied to the front in one go: nothing is
   read from video memory and the cursor never flickers.  m_cCursor locked. */
void Compositor::_DrawCursor( const IRect& cRect )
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
void Compositor::UpdateCursorMode( bool bTellDriver )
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

void Compositor::SetCursorImage( SrvBitmap* pcImage, const IPoint& cHotSpot, const IPoint& cPos )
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

void Compositor::MoveCursor( const IPoint& cPos )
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
	return ( g_pcTopView != NULL && g_pcTopView->GetCompositor()->HasCursorOverlay() );
}

void cursor_overlay_set_image( SrvBitmap* pcImage, const IPoint& cHotSpot, const IPoint& cPos )
{
	if( g_pcTopView != NULL )
		g_pcTopView->GetCompositor()->SetCursorImage( pcImage, cHotSpot, cPos );
}

void cursor_overlay_move( const IPoint& cPos )
{
	if( g_pcTopView != NULL )
		g_pcTopView->GetCompositor()->MoveCursor( cPos );
}

/* Blends the repaint highlight over cRect of pcDst (the screen) and
   remembers it, to take it away later */
void Compositor::FlashRect( SrvBitmap* pcDst, const IRect& cRect )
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
void Compositor::ClearFlashes( bigtime_t nNow, bool bAll )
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
		m_pcTop->ComposeRegion( cClear );
		m_bNoFlash = false;
	}
}

bool Compositor::NeedsTick( bigtime_t nNow )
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

void Compositor::Tick( bigtime_t nNow )
{
	Present( true );
	ClearFlashes( nNow, !g_bShowRepaints );
}
