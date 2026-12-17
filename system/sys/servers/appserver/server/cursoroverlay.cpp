/*
 *  The Syllable application server
 *  The mouse cursor drawn by the compositor
 *
 *  This program is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 */

#include <gui/guidefines.h>
#include "cursoroverlay.h"
#include "bitmap.h"
#include "ddriver.h"

using namespace os;

CursorOverlay::CursorOverlay() : m_cLock( "cursor_overlay" )
{
	m_pcImage = NULL;
	m_pcScratch = NULL;
}

CursorOverlay::~CursorOverlay()
{
	if( m_pcImage != NULL )
		m_pcImage->Release();
	if( m_pcScratch != NULL )
		m_pcScratch->Release();
}

void CursorOverlay::SetImage( SrvBitmap* pcImage, const IPoint& cHotSpot )
{
	if( pcImage != NULL )
		pcImage->AddRef();
	if( m_pcImage != NULL )
		m_pcImage->Release();
	m_pcImage = pcImage;
	m_cHotSpot = cHotSpot;
}

void CursorOverlay::SetPosition( const IPoint& cPos )
{
	m_cPos = cPos;
}

IRect CursorOverlay::GetBounds() const
{
	if( m_pcImage == NULL )
		return ( IRect() );
	return ( IRect( 0, 0, m_pcImage->m_nWidth - 1, m_pcImage->m_nHeight - 1 ) + m_cPos - m_cHotSpot );
}

void CursorOverlay::Draw( SrvBitmap* pcDst, const IRect& cScreenClip, const IPoint& cDstOrigin )
{
	if( m_pcImage == NULL || pcDst == NULL || pcDst->m_pcDriver == NULL )
		return;
	const IRect cBounds = GetBounds();
	const IRect cDstBounds = pcDst->GetBounds() + cDstOrigin;	// in screen coordinates
	const IRect cDraw = cBounds & cScreenClip & cDstBounds;
	if( !cDraw.IsValid() )
		return;
	/* As SrvSprite::Draw(): DM_BLEND, which takes an RGB32 image's alpha
	   and a CMAP8 image's transparent index */
	pcDst->m_pcDriver->BltBitmap( pcDst, m_pcImage, cDraw - cBounds.LeftTop(), cDraw - cDstOrigin, DM_BLEND, 0xff );
}

SrvBitmap* CursorOverlay::GetScratch( SrvBitmap* pcScreen )
{
	if( m_pcImage == NULL || pcScreen == NULL )
		return ( NULL );
	if( m_pcScratch == NULL || m_pcScratch->m_eColorSpc != pcScreen->m_eColorSpc
		|| m_pcScratch->m_nWidth < m_pcImage->m_nWidth || m_pcScratch->m_nHeight < m_pcImage->m_nHeight )
	{
		if( m_pcScratch != NULL )
			m_pcScratch->Release();
		int nSize = 64;
		while( nSize < m_pcImage->m_nWidth || nSize < m_pcImage->m_nHeight )
			nSize *= 2;
		m_pcScratch = new SrvBitmap( nSize, nSize, pcScreen->m_eColorSpc );
		m_pcScratch->m_pcDriver = pcScreen->m_pcDriver;
		m_pcScratch->m_nFlags = pcScreen->m_nFlags;
	}
	return ( m_pcScratch );
}
