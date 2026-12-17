
/*
 *  The AtheOS application server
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
#include <string.h>
#include <algorithm>
#include <atheos/types.h>
#include <atheos/time.h>

#include <macros.h>

#include "ddriver.h"
#include "server.h"
#include "layer.h"
#include "swindow.h"
#include "sfont.h"
#include "bitmap.h"
#include "config.h"

#include <gui/view.h>
#include <gui/guidefines.h>
#include <gui/font.h>
#include <util/locker.h>
#include <util/messenger.h>
#include <util/message.h>
#include <graphics/graphics.h>

using namespace os;
using namespace graphics;

LayerGate g_cLayerGate( "layer_gate" );


//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void Layer::Init()
{
	m_pcDrawConstrainReg = NULL;
	m_pcShapeConstrainReg = NULL;
	m_pcTranslucentReg = NULL;
	m_eKeptShape = KEPT_NONE;
	m_nCornerRadius = 0;
	m_nCorners = 0x0f;
	m_cShapeMaskSize = IPoint( 0, 0 );
	m_cEdgeSize = IPoint( 0, 0 );
	m_pcDrawReg = NULL;
	m_pcDamageReg = NULL;
	m_pcActiveDamageReg = NULL;
	m_pcBitmapReg = NULL;
	m_pcBitmapFullReg = NULL;
	m_pcPrevBitmapReg = NULL;
	m_pcPrevBitmapFullReg = NULL;
	m_bIsUpdating = false;
	m_bHasInvalidRegs = true;
	m_nLevel = 0;
	m_bIsAddedToFont = false;

	m_nHideCount = 0;

	m_pcLowerSibling = m_pcHigherSibling = NULL;
	m_pcTopChild = m_pcBottomChild = NULL;

	m_pcBitmap = ( NULL == m_pcParent ) ? NULL : m_pcParent->m_pcBitmap;

	m_pcFont = NULL;
	m_nDrawingMode = DM_COPY;
	m_sFgColor.red = 255;
	m_sFgColor.green = 255;
	m_sFgColor.blue = 255;

	m_sBgColor.red = 170;
	m_sBgColor.green = 170;
	m_sBgColor.blue = 170;

	m_bFontPalletteValid = false;
	m_hHandle = g_pcLayers->Insert( this );
	m_bBackdrop = false;
	m_bFrontmost = false;

	m_bNeedsRedraw = false;	
	m_pcBackbuffer = NULL;
	m_pcVisibleFullReg = NULL;
	m_pcPrevVisibleFullReg = NULL;
	m_pcVisibleDamageReg = NULL;
	m_bForceRedraw = false;

	m_pcGraphicsCairo = new GraphicsCairo( this );

	memset( m_asFontPallette, 255, sizeof( m_asFontPallette ) );
	memset( m_anFontPalletteConverted, NUM_FONT_GRAYS, sizeof( uint32 ) );
}

//----------------------------------------------------------------------------
// NAME:
// DESC:        Class constructor. Used for initializing of normal widgets.
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

Layer::Layer( SrvWindow * pcWindow, Layer * pcParent, const char *pzName, const Rect & cFrame, int nFlags, void *pUserObj ):m_cName( pzName ), m_cFrame( cFrame ), m_cIFrame( cFrame )
{
	m_pcWindow = pcWindow;
	m_pcParent = pcParent;
	m_pUserObject = pUserObj;
	m_nFlags = nFlags;

	Init();

	if( NULL != pcParent )
	{
		pcParent->AddChild( this, true );
	}
}

//----------------------------------------------------------------------------
// NAME:
// DESC: Class constructor. Used for initializing of the screens top widget.
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

Layer::Layer( SrvBitmap * pcBitmap ):m_cName( "bitmap_layer" )
{
	m_pcWindow = NULL;
	m_cIFrame = IRect( 0, 0, pcBitmap->m_nWidth - 1, pcBitmap->m_nHeight - 1 );
	m_cFrame = static_cast < Rect > ( m_cIFrame );
	m_pcParent = NULL;
	m_nFlags = 0;
	Init();
	SetBitmap( pcBitmap );
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

Layer::~Layer()
{
	Layer *pcChild;
	Layer *pcNext;

	for( pcChild = m_pcTopChild; NULL != pcChild; pcChild = pcNext )
	{
		pcNext = pcChild->m_pcLowerSibling;
		delete pcChild;
	}
	g_pcLayers->Remove( m_hHandle );
	DeleteRegions();

	delete m_pcDrawConstrainReg;
	delete m_pcShapeConstrainReg;
	delete m_pcTranslucentReg;

	if( m_pcFont != NULL )
	{
		if( m_bIsAddedToFont )
		{
			m_pcFont->RemoveDependency( m_cFontViewListIterator );
		}
		m_pcFont->Release();
	}
	if( m_pcBackbuffer != NULL )
	{
		m_pcBackbuffer->Release();
		m_pcBackbuffer = NULL;
	}

	delete m_pcGraphicsCairo;
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void Layer::Show( bool bFlag )
{
	if( m_pcParent == NULL || m_pcWindow == NULL )
	{
		dbprintf( "Error: Layer::Show() attempt to hide root layer\n" );
		return;
	}
	const bool bWasVisible = m_nHideCount == 0;
	if( bFlag )
	{
		m_nHideCount--;
	}
	else
	{
		m_nHideCount++;
	}
	if( ( m_nHideCount == 0 ) != bWasVisible )
	{
		InvalidateUnderTransparent();
	}
	
	m_cDeltaSize = IPoint( 0, 0 );
	m_cDeltaMove = IPoint( 0, 0 );
	
	SetParentRegsDirty();
	SetDirtyRegFlags();

	Layer *pcSibling;

	for( pcSibling = m_pcParent->m_pcBottomChild; pcSibling != NULL; pcSibling = pcSibling->m_pcHigherSibling )
	{
		if( pcSibling->m_cIFrame.DoIntersect( m_cIFrame ) )
		{
			pcSibling->SetDirtyRegFlags( m_cIFrame - pcSibling->m_cIFrame.LeftTop() );
		}
	}

	Layer *pcChild;

	for( pcChild = m_pcTopChild; NULL != pcChild; pcChild = pcChild->m_pcLowerSibling )
	{
		pcChild->Show( bFlag );
	}
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void Layer::SetWindow( SrvWindow * pcWindow )
{
	m_pcWindow = pcWindow;
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void Layer::AddChild( Layer * pcChild, bool bTopmost )
{
	if( NULL == m_pcBottomChild && NULL == m_pcTopChild )
	{
		m_pcBottomChild = pcChild;
		m_pcTopChild = pcChild;
		pcChild->m_pcLowerSibling = NULL;
		pcChild->m_pcHigherSibling = NULL;
	}
	else
	{
		// A child that isn't frontmost goes under the frontmost ones (windows
		// with WND_FRONTMOST: toasts stay over the window brought forward)
		Layer *pcFront = NULL;
		if( bTopmost && pcChild->m_bBackdrop == false && pcChild->m_bFrontmost == false )
		{
			for( Layer *pcTmp = m_pcTopChild; pcTmp != NULL && pcTmp->m_bFrontmost; pcTmp = pcTmp->m_pcLowerSibling )
				pcFront = pcTmp;
		}
		if( pcFront != NULL )
		{
			pcChild->m_pcHigherSibling = pcFront;
			pcChild->m_pcLowerSibling = pcFront->m_pcLowerSibling;
			pcFront->m_pcLowerSibling = pcChild;
			if( pcChild->m_pcLowerSibling != NULL )
				pcChild->m_pcLowerSibling->m_pcHigherSibling = pcChild;
			else
				m_pcBottomChild = pcChild;
		}
		else if( bTopmost )
		{
			if( pcChild->m_bBackdrop == false )
			{
				if( NULL != m_pcTopChild )
				{
					m_pcTopChild->m_pcHigherSibling = pcChild;
				}
				__assertw( m_pcTopChild != NULL );
				pcChild->m_pcLowerSibling = m_pcTopChild;
				m_pcTopChild = pcChild;
				pcChild->m_pcHigherSibling = NULL;
			}
			else
			{
				Layer *pcTmp;

				for( pcTmp = m_pcBottomChild; pcTmp != NULL; pcTmp = pcTmp->m_pcHigherSibling )
				{
					if( pcTmp->m_bBackdrop == false )
					{
						break;
					}
				}
				if( pcTmp != NULL )
				{
					pcChild->m_pcHigherSibling = pcTmp;
					pcChild->m_pcLowerSibling = pcTmp->m_pcLowerSibling;
					pcTmp->m_pcLowerSibling = pcChild;
					if( pcChild->m_pcLowerSibling != NULL )
					{
						pcChild->m_pcLowerSibling->m_pcHigherSibling = pcChild;
					}
					else
					{
						m_pcBottomChild = pcChild;
					}
				}
				else
				{
					m_pcTopChild->m_pcHigherSibling = pcChild;
					pcChild->m_pcLowerSibling = m_pcTopChild;
					m_pcTopChild = pcChild;
					pcChild->m_pcHigherSibling = NULL;
				}
			}
		}
		else
		{
			if( pcChild->m_bBackdrop )
			{
				if( NULL != m_pcBottomChild )
				{
					m_pcBottomChild->m_pcLowerSibling = pcChild;
				}
				__assertw( m_pcBottomChild != NULL );
				pcChild->m_pcHigherSibling = m_pcBottomChild;
				m_pcBottomChild = pcChild;
				pcChild->m_pcLowerSibling = NULL;
			}
			else
			{
				Layer *pcTmp;

				for( pcTmp = m_pcBottomChild; pcTmp != NULL; pcTmp = pcTmp->m_pcHigherSibling )
				{
					if( pcTmp->m_bBackdrop == false )
					{
						break;
					}
				}
				if( pcTmp != NULL )
				{
					pcChild->m_pcHigherSibling = pcTmp;
					pcChild->m_pcLowerSibling = pcTmp->m_pcLowerSibling;
					pcTmp->m_pcLowerSibling = pcChild;
					if( pcChild->m_pcLowerSibling != NULL )
					{
						pcChild->m_pcLowerSibling->m_pcHigherSibling = pcChild;
					}
					else
					{
						m_pcBottomChild = pcChild;
					}
				}
				else
				{
					m_pcTopChild->m_pcHigherSibling = pcChild;
					pcChild->m_pcLowerSibling = m_pcTopChild;
					m_pcTopChild = pcChild;
					pcChild->m_pcHigherSibling = NULL;
				}
			}
		}
	}
	pcChild->SetBitmap( m_pcBitmap );
	pcChild->m_pcParent = this;

	pcChild->Added( m_nHideCount );	// Alloc clipping regions
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void Layer::RemoveChild( Layer * pcChild )
{
	__assertw( pcChild->m_pcParent == this );

	if( pcChild == m_pcTopChild )
	{
		m_pcTopChild = pcChild->m_pcLowerSibling;
	}
	if( pcChild == m_pcBottomChild )
	{
		m_pcBottomChild = pcChild->m_pcHigherSibling;
	}
	if( NULL != pcChild->m_pcLowerSibling )
	{
		pcChild->m_pcLowerSibling->m_pcHigherSibling = pcChild->m_pcHigherSibling;
	}
	if( NULL != pcChild->m_pcHigherSibling )
	{
		pcChild->m_pcHigherSibling->m_pcLowerSibling = pcChild->m_pcLowerSibling;
	}
	pcChild->SetBitmap( NULL );
	pcChild->m_pcLowerSibling = NULL;
	pcChild->m_pcHigherSibling = NULL;
	pcChild->m_pcParent = NULL;
	pcChild->m_cDeltaSize = IPoint( 0, 0 );
	pcChild->m_cDeltaMove = IPoint( 0, 0 );
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void Layer::Added( int nHideCount )
{
	Layer *pcChild;

	m_nHideCount += nHideCount;
	if( m_pcParent != NULL )
	{
		m_nLevel = m_pcParent->m_nLevel + 1;
	}
	for( pcChild = m_pcTopChild; NULL != pcChild; pcChild = pcChild->m_pcLowerSibling )
	{
		pcChild->Added( nHideCount );
	}
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void Layer::DeleteRegions()
{
	__assertw( m_pcPrevBitmapReg == NULL );
	__assertw( m_pcPrevBitmapFullReg == NULL );

	delete m_pcBitmapReg;
	delete m_pcBitmapFullReg;
	delete m_pcDamageReg;
	delete m_pcActiveDamageReg;
	delete m_pcDrawReg;

	m_pcBitmapReg = NULL;
	m_pcBitmapFullReg = NULL;
	m_pcDrawReg = NULL;
	m_pcDamageReg = NULL;
	m_pcActiveDamageReg = NULL;
	m_pcDrawReg = NULL;

	Layer *pcChild;

	for( pcChild = m_pcTopChild; NULL != pcChild; pcChild = pcChild->m_pcLowerSibling )
	{
		pcChild->DeleteRegions();
	}
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void Layer::RemoveThis()
{
	Layer *pcParent = GetParent();

	if( pcParent != NULL )
	{
		pcParent->RemoveChild( this );
	}
}


//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

Layer* Layer::GetNonTransparentParent( os::IRect& cFrame )
{
	if( !( m_nFlags & WID_TRANSPARENT ) || ( m_pcParent == NULL ) )
		return( this );
	cFrame += m_cIFrame.LeftTop();
	return( m_pcParent->GetNonTransparentParent( cFrame ) );
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

Layer *Layer::GetChildAt( Point cPos )
{
	Layer *pcChild;

	for( pcChild = m_pcTopChild; NULL != pcChild; pcChild = pcChild->m_pcLowerSibling )
	{
		if( pcChild->m_nHideCount > 0 )
		{
			continue;
		}
		if( !( ( cPos.x < pcChild->m_cFrame.left ) || ( cPos.x > pcChild->m_cFrame.right ) || ( cPos.y < pcChild->m_cFrame.top ) || ( cPos.y > pcChild->m_cFrame.bottom ) ) )
		{
			// A shaped layer (rounded corners, a ring): the mouse in what its
			// shape cuts away goes to what is below
			if( pcChild->m_pcShapeConstrainReg != NULL &&
				!pcChild->m_pcShapeConstrainReg->Contains( Point( cPos.x - pcChild->m_cFrame.left, cPos.y - pcChild->m_cFrame.top ) ) )
				continue;
			return ( pcChild );	// May ask the child to hit test first ???
		}
	}
	return ( NULL );
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void Layer::UpdateIfNeeded()
{
	Layer *pcChild;

	if( m_nHideCount > 0 )
	{
		return;
	}
	if( m_pcWindow != NULL && ( ( m_pcWindow->GetDesktopMask() & ( 1 << get_active_desktop(  ) ) ) == 0 || m_pcWindow->HasPendingSizeEvents( this ) ) )
	{
		return;
	}
	
	if( m_pcDamageReg != NULL )
	{
		if( m_pcActiveDamageReg == NULL )
		{
		/* If this is a transparent layer and one of the parent layers has a damage region
		   we do not send the paint message here. Once the parent layer has finished drawing
		   the code in swindow.cpp will call UpdateIfNeeded() again which will send our paint message. */
			if( m_nFlags & os::WID_TRANSPARENT )
			{
				Layer* pcParent = m_pcParent;
				while( pcParent != NULL )
				{
					if( pcParent->m_pcDamageReg != NULL )
						goto next;
					pcParent = pcParent->m_pcParent;
					if( pcParent != NULL && !( pcParent->m_nFlags & os::WID_TRANSPARENT ) )
						break;
				}
			}
			m_pcActiveDamageReg = m_pcDamageReg;
			m_pcDamageReg = NULL;
			m_pcActiveDamageReg->Optimize();
			Paint( static_cast < Rect > ( m_pcActiveDamageReg->GetBounds() ), true );
		}
	}
next:	
	
	for( pcChild = m_pcBottomChild; NULL != pcChild; pcChild = pcChild->m_pcHigherSibling )
	{
		pcChild->UpdateIfNeeded();
	}
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void Layer::SetBitmap( SrvBitmap * pcBitmap )
{
	Layer *pcChild;
	
	m_bFontPalletteValid = false;
	
	m_pcBitmap = pcBitmap;

	for( pcChild = m_pcTopChild; NULL != pcChild; pcChild = pcChild->m_pcLowerSibling )
	{
		pcChild->SetBitmap( pcBitmap );
	}
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

int Layer::ToggleDepth()
{
	if( m_pcParent != NULL )
	{
		Layer *pcParent = m_pcParent;

		if( pcParent->m_pcTopChild == this )
		{
			pcParent->RemoveChild( this );
			pcParent->AddChild( this, false );
		}
		else
		{
			pcParent->RemoveChild( this );
			pcParent->AddChild( this, true );
		}

		SetParentRegsDirty();
		SetDirtyRegFlags();

		Layer *pcSibling;

		for( pcSibling = m_pcParent->m_pcBottomChild; pcSibling != NULL; pcSibling = pcSibling->m_pcHigherSibling )
		{
			if( pcSibling->m_cIFrame.DoIntersect( m_cIFrame ) )
			{
				pcSibling->SetDirtyRegFlags( m_cIFrame - pcSibling->m_cIFrame.LeftTop() );
			}
		}
	}
	return ( false );
}

void Layer::MoveToFront()
{
	if( m_pcParent == NULL )
	{
		return;
	}
	Layer *pcParent = m_pcParent;

	if( pcParent->m_pcTopChild == this )
	{
		return;
	}
	pcParent->RemoveChild( this );
	pcParent->AddChild( this, true );


	SetParentRegsDirty();
	SetDirtyRegFlags();

	Layer *pcSibling;

	for( pcSibling = m_pcParent->m_pcBottomChild; pcSibling != NULL; pcSibling = pcSibling->m_pcHigherSibling )
	{
		if( pcSibling->m_cIFrame.DoIntersect( m_cIFrame ) )
		{
			pcSibling->SetDirtyRegFlags( m_cIFrame - pcSibling->m_cIFrame.LeftTop() );
		}
	}
}

void Layer::MoveToBack()
{
	if( m_pcParent == NULL )
	{
		return;
	}
	Layer *pcParent = m_pcParent;

	if( pcParent->m_pcBottomChild == this )
	{
		return;
	}
	pcParent->RemoveChild( this );
	pcParent->AddChild( this, false );


	SetParentRegsDirty();
	SetDirtyRegFlags();

	Layer *pcSibling;

	for( pcSibling = m_pcParent->m_pcBottomChild; pcSibling != NULL; pcSibling = pcSibling->m_pcHigherSibling )
	{
		if( pcSibling->m_cIFrame.DoIntersect( m_cIFrame ) )
		{
			pcSibling->SetDirtyRegFlags( m_cIFrame - pcSibling->m_cIFrame.LeftTop() );
		}
	}
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
//		Mark the clipping region for ourself modified if we intersect the given
//		rectangle. Mark the children if we do not have a backbuffer.
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void Layer::SetDirtyRegFlags( const os::IRect& cRect )
{
	if( GetBounds().DoIntersect( cRect ) )
	{
		m_bHasInvalidRegs = true;

		if( m_pcBackbuffer == NULL )
		{
			Layer *pcChild;

			for( pcChild = m_pcBottomChild; NULL != pcChild; pcChild = pcChild->m_pcHigherSibling )
			{
				pcChild->SetDirtyRegFlags( cRect - pcChild->m_cIFrame.LeftTop() );
			}
		}
	}
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
//      Mark the clipping region for ourself and all our childs as modified.
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void Layer::SetDirtyRegFlags()
{
	m_bHasInvalidRegs = true;

	Layer *pcChild;

	for( pcChild = m_pcBottomChild; NULL != pcChild; pcChild = pcChild->m_pcHigherSibling )
	{
		pcChild->SetDirtyRegFlags();
	}
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

int SortCmp( const void *pNode1, const void *pNode2 )
{
	ClipRect *pcClip1 = *( ( ClipRect ** ) pNode1 );
	ClipRect *pcClip2 = *( ( ClipRect ** ) pNode2 );


	if( pcClip1->m_cBounds.left > pcClip2->m_cBounds.right || pcClip1->m_cBounds.right < pcClip2->m_cBounds.left )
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

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void Layer::ScrollBy( const Point & cOffset )
{
	if( m_pcParent == NULL )
	{
		return;
	}
	IPoint cOldOffset = m_cIScrollOffset;

	m_cScrollOffset += cOffset;
	m_cIScrollOffset = static_cast < IPoint > ( m_cScrollOffset );

	if( m_cIScrollOffset == cOldOffset )
	{
		return;
	}

	IPoint cIOffset = m_cIScrollOffset - cOldOffset;

	Layer *pcChild;

	for( pcChild = m_pcBottomChild; NULL != pcChild; pcChild = pcChild->m_pcHigherSibling )
	{
		pcChild->m_cIFrame += cIOffset;
		pcChild->m_cFrame += static_cast < Point > ( cIOffset );
	}
	if( m_nHideCount > 0 )
	{
		return;
	}
	
	RebuildRegion( m_pcBottomChild != NULL );
	MoveChilds();
	InvalidateNewAreas();
	SrvWindow::HandleMouseTransaction();

	if( NULL == m_pcBitmapFullReg || m_pcBitmap == NULL )
	{
		UpdateIfNeeded();
		ClearDirtyRegFlags();
		return;
	}
	
	if( m_nFlags & os::WID_TRANSPARENT )
	{
		/* If we scroll a transparent layer we need to redraw everything */
		os::IRect cBounds = GetIBounds();		
		Layer* pcParent = GetNonTransparentParent( cBounds );
		pcParent->Invalidate( cBounds, true );
		pcParent->UpdateIfNeeded();
		ClearDirtyRegFlags();
		return;
	}

	Rect cBounds = GetBounds();
	IRect cIBounds( cBounds );
	ClipRect *pcSrcClip;
	ClipRect *pcDstClip;
	ClipRectList cBltList;
	Region cDamage( *m_pcBitmapReg );

	ENUMCLIPLIST( &m_pcBitmapFullReg->m_cRects, pcSrcClip )
	{

	  /***	Clip to source rectangle	***/
		IRect cSRect = cIBounds & pcSrcClip->m_cBounds;

	  /***	Transform into destination space	***/

		if( cSRect.IsValid() == false )
		{
			continue;
		}
		cSRect += cIOffset;

		ENUMCLIPLIST( &m_pcBitmapFullReg->m_cRects, pcDstClip )
		{
			IRect cDRect = cSRect & pcDstClip->m_cBounds;

			if( cDRect.IsValid() == false )
			{
				continue;
			}
			cDamage.Exclude( cDRect );

			ClipRect *pcClips = Region::AllocClipRect();

			pcClips->m_cBounds = cDRect;
			pcClips->m_cMove = cIOffset;

			cBltList.AddRect( pcClips );
		}
	}

	int nCount = cBltList.GetCount();

	if( nCount == 0 )
	{
		Invalidate( cIBounds );
		UpdateIfNeeded();
		ClearDirtyRegFlags();
		return;
	}
	IPoint cTopLeft( ConvertToBitmap( Point( 0, 0 ) ) );

	ClipRect **apsClips = new ClipRect *[nCount];

	for( int i = 0; i < nCount; ++i )
	{
		apsClips[i] = cBltList.RemoveHead();
		__assertw( apsClips[i] != NULL );
	}
	qsort( apsClips, nCount, sizeof( ClipRect * ), SortCmp );

	for( int i = 0; i < nCount; ++i )
	{
		ClipRect *pcClip = apsClips[i];
		
		pcClip->m_cBounds += cTopLeft;	// Convert into screen space

		m_pcBitmap->m_pcDriver->BltBitmap( m_pcBitmap, m_pcBitmap, pcClip->m_cBounds - pcClip->m_cMove, pcClip->m_cBounds, DM_COPY, 0xff );
		Region::FreeClipRect( pcClip );
	}
	delete[]apsClips;

	if( m_pcDamageReg != NULL )
	{
		ENUMCLIPLIST( &m_pcDamageReg->m_cRects, pcDstClip )
		{
			pcDstClip->m_cBounds += cIOffset;
		}
	}

	if( m_pcActiveDamageReg != NULL )
	{
		ENUMCLIPLIST( &m_pcActiveDamageReg->m_cRects, pcDstClip )
		{
			pcDstClip->m_cBounds += cIOffset;
		}
	}
	ENUMCLIPLIST( &cDamage.m_cRects, pcDstClip )
	{
		Invalidate( pcDstClip->m_cBounds );
	}
	UpdateIfNeeded();
	ClearDirtyRegFlags();
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void Layer::SetFrame( const Rect & cRect )
{
	IRect cIRect( cRect );

	m_cFrame = cRect;

	if( m_nHideCount == 0 )
	{
		if( m_cIFrame == cIRect )
		{
			return;
		}
		m_cDeltaMove += IPoint( cIRect.left, cIRect.top ) - IPoint( m_cIFrame.left, m_cIFrame.top );
		m_cDeltaSize += IPoint( cIRect.Width(), cIRect.Height(  ) ) - IPoint( m_cIFrame.Width(  ), m_cIFrame.Height(  ) );

		if( m_pcParent != NULL )
		{
			SetParentRegsDirty();
		}

		SetDirtyRegFlags();
		Layer *pcSibling;

		for( pcSibling = m_pcLowerSibling; pcSibling != NULL; pcSibling = pcSibling->m_pcLowerSibling )
		{
			if( pcSibling->m_cIFrame.DoIntersect( m_cIFrame ) || pcSibling->m_cIFrame.DoIntersect( cIRect ) )
			{
				pcSibling->SetDirtyRegFlags( m_cIFrame - pcSibling->m_cIFrame.LeftTop() );
				pcSibling->SetDirtyRegFlags( cIRect - pcSibling->m_cIFrame.LeftTop() );
			}
		}
	}
	m_cIFrame = cIRect;
	if( m_pcParent == NULL )
	{
		Invalidate();
	}
}

void Layer::SetDrawRegion( Region * pcReg )
{
	delete m_pcDrawConstrainReg;

	m_pcDrawConstrainReg = pcReg;

	if( m_nHideCount == 0 )
	{
		m_bHasInvalidRegs = true;
	}
	delete m_pcDrawReg;

	m_pcDrawReg = NULL;
}

void Layer::SetTranslucentRegion( Region * pcReg )
{
	delete m_pcTranslucentReg;
	m_pcTranslucentReg = pcReg;
	// What the windows below show changes as the shape's does
	_MarkShapeChanged();
}

void Layer::SetShapeRegion( Region * pcReg )
{
	delete m_pcShapeConstrainReg;

	m_pcShapeConstrainReg = pcReg;
	_MarkShapeChanged();
}

void Layer::_MarkShapeChanged()
{

	if( m_nHideCount == 0 )
	{
		if( m_pcParent != NULL )
		{
			SetParentRegsDirty();
		}
		SetDirtyRegFlags();
		Layer *pcSibling;

		for( pcSibling = m_pcLowerSibling; pcSibling != NULL; pcSibling = pcSibling->m_pcLowerSibling )
		{
			if( pcSibling->m_cIFrame.DoIntersect( m_cIFrame ) )
			{
				pcSibling->SetDirtyRegFlags( m_cIFrame - pcSibling->m_cIFrame.LeftTop() );
			}
		}
	}
}

/* Shapes kept by the server (os::Window::SetCornerRadius(),
   os::Window::SetShapeMask()) */

enum { CORNER_SAMPLES = 4, CORNER_FULL = CORNER_SAMPLES * CORNER_SAMPLES };
enum { KEPT_CORNER_TOP_LEFT = 0x01, KEPT_CORNER_TOP_RIGHT = 0x02, KEPT_CORNER_BOTTOM_LEFT = 0x04, KEPT_CORNER_BOTTOM_RIGHT = 0x08 };	// as os::Region::CORNER_*

/* How much of pixel (x, y) of a top left corner of radius nRadius is inside
   the curve: 0 to CORNER_FULL, from 4 x 4 samples */
static int corner_coverage( int x, int y, int nRadius )
{
	int nInside = 0;
	for( int j = 0; j < CORNER_SAMPLES; ++j )
	{
		const double vDy = nRadius - ( y + ( j + 0.5 ) / CORNER_SAMPLES );
		for( int i = 0; i < CORNER_SAMPLES; ++i )
		{
			const double vDx = nRadius - ( x + ( i + 0.5 ) / CORNER_SAMPLES );
			if( vDx * vDx + vDy * vDy <= double( nRadius * nRadius ) )
				nInside++;
		}
	}
	return ( nInside );
}

static bool has_alpha_backbuffer( SrvBitmap* pcBitmap )
{
	return ( pcBitmap != NULL && pcBitmap->m_pRaster != NULL &&
		( pcBitmap->m_eColorSpc == CS_RGB32 || pcBitmap->m_eColorSpc == CS_RGBA32 ) );
}

bool Layer::CanBlendEdges() const
{
	AppserverConfig* pcConfig = AppserverConfig::GetInstance();
	return ( has_alpha_backbuffer( m_pcBackbuffer ) && ( pcConfig == NULL || pcConfig->GetCompositing() ) );
}

void Layer::ClearKeptShape()
{
	if( m_eKeptShape == KEPT_NONE )
		return;		// leave any other shape alone
	m_eKeptShape = KEPT_NONE;
	m_nCornerRadius = 0;
	m_cShapeMask.clear();
	m_cShapeMaskSize = IPoint( 0, 0 );
	m_cEdgeAlpha.clear();
	m_cEdgeSize = IPoint( 0, 0 );
	SetTranslucentRegion( NULL );
	SetShapeRegion( NULL );
}

void Layer::SetCornerRadius( int nRadius, uint32 nCorners )
{
	if( nRadius <= 0 || ( nCorners & 0x0f ) == 0 )
	{
		if( m_eKeptShape == KEPT_CORNERS )
			ClearKeptShape();
		return;
	}
	m_cShapeMask.clear();
	m_cShapeMaskSize = IPoint( 0, 0 );
	m_eKeptShape = KEPT_CORNERS;
	m_nCornerRadius = nRadius;
	m_nCorners = nCorners;
	UpdateKeptShape();
}

void Layer::SetShapeMask( const uint8* pAlpha, int nWidth, int nHeight, int nBytesPerRow )
{
	if( pAlpha == NULL || nWidth <= 0 || nHeight <= 0 )
	{
		if( m_eKeptShape == KEPT_MASK )
			ClearKeptShape();
		return;
	}
	// The alpha channel of 32-bit pixels, copied: the app may change or free
	// its bitmap, and the shape is rebuilt from it later
	m_cShapeMask.resize( nWidth * nHeight );
	for( int y = 0; y < nHeight; ++y )
	{
		const uint32* pRow = reinterpret_cast < const uint32 * >( pAlpha + y * nBytesPerRow );
		for( int x = 0; x < nWidth; ++x )
			m_cShapeMask[y * nWidth + x] = pRow[x] >> 24;
	}
	m_cShapeMaskSize = IPoint( nWidth, nHeight );
	m_nCornerRadius = 0;
	m_eKeptShape = KEPT_MASK;
	UpdateKeptShape();
}

/* Rebuilds the kept shape for the layer's size and backbuffer: with a 32-bit
   backbuffer every pixel covered at all is in the shape and those covered
   only partly are translucent (their alpha in m_cEdgeAlpha), otherwise only
   those covered more than half are in */
void Layer::UpdateKeptShape()
{
	if( m_eKeptShape == KEPT_NONE )
		return;

	const int nWidth = m_cIFrame.Width() + 1;
	const int nHeight = m_cIFrame.Height() + 1;
	if( nWidth <= 0 || nHeight <= 0 )
		return;

	const bool bSmooth = CanBlendEdges();
	Region* pcShape = new Region();
	Region* pcTranslucent = bSmooth ? new Region() : NULL;
	m_cEdgeAlpha.clear();

	if( m_eKeptShape == KEPT_CORNERS )
	{
		const int nRadius = std::min( m_nCornerRadius, std::min( nWidth, nHeight ) / 2 );
		const int nShapeCoverage = bSmooth ? 1 : CORNER_FULL / 2;
		std::vector<uint8> cCoverage( std::max( nRadius, 0 ) * std::max( nRadius, 0 ) );
		for( int y = 0; y < nRadius; ++y )
			for( int x = 0; x < nRadius; ++x )
				cCoverage[y * nRadius + x] = corner_coverage( x, y, nRadius );

		for( int y = 0; y < nRadius; ++y )
		{
			// The row's first pixel in the shape, and its first one fully covered
			int nInset = nRadius, nFull = nRadius;
			for( int x = nRadius - 1; x >= 0; --x )
			{
				const int nCov = cCoverage[y * nRadius + x];
				if( nCov >= nShapeCoverage )
					nInset = x;
				if( nCov >= CORNER_FULL )
					nFull = x;
			}
			const int ay[2] = { y, nHeight - 1 - y };
			const uint32 anLeft[2] = { KEPT_CORNER_TOP_LEFT, KEPT_CORNER_BOTTOM_LEFT };
			const uint32 anRight[2] = { KEPT_CORNER_TOP_RIGHT, KEPT_CORNER_BOTTOM_RIGHT };
			for( int k = 0; k < 2; ++k )
			{
				const bool bLeft = m_nCorners & anLeft[k];
				const bool bRight = m_nCorners & anRight[k];
				pcShape->AddRect( IRect( bLeft ? nInset : 0, ay[k], nWidth - 1 - ( bRight ? nInset : 0 ), ay[k] ) );
				if( pcTranslucent == NULL || nFull <= nInset )
					continue;
				for( int x = nInset; x < nFull; ++x )
				{
					const uint8 nAlpha = cCoverage[y * nRadius + x] * 255 / CORNER_FULL;
					if( bLeft )
					{
						EdgeAlpha_s sPixel = { int16( x ), int16( ay[k] ), nAlpha };
						m_cEdgeAlpha.push_back( sPixel );
					}
					if( bRight )
					{
						EdgeAlpha_s sPixel = { int16( nWidth - 1 - x ), int16( ay[k] ), nAlpha };
						m_cEdgeAlpha.push_back( sPixel );
					}
				}
				if( bLeft )
					pcTranslucent->AddRect( IRect( nInset, ay[k], nFull - 1, ay[k] ) );
				if( bRight )
					pcTranslucent->AddRect( IRect( nWidth - nFull, ay[k], nWidth - 1 - nInset, ay[k] ) );
			}
		}
		if( nHeight - 2 * nRadius > 0 )
			pcShape->AddRect( IRect( 0, std::max( nRadius, 0 ), nWidth - 1, nHeight - 1 - std::max( nRadius, 0 ) ) );
	}
	else
	{
		// The mask at the layer's top left; the layer beyond it is cut away
		const int nMaskW = std::min( m_cShapeMaskSize.x, nWidth );
		const int nMaskH = std::min( m_cShapeMaskSize.y, nHeight );
		const int nThreshold = bSmooth ? 1 : 128;
		for( int y = 0; y < nMaskH; ++y )
		{
			const uint8* pRow = &m_cShapeMask[y * m_cShapeMaskSize.x];
			int nRun = -1, nEdgeRun = -1;
			for( int x = 0; x <= nMaskW; ++x )
			{
				const int nAlpha = x < nMaskW ? pRow[x] : 0;
				const bool bIn = nAlpha >= nThreshold;
				const bool bEdge = bSmooth && bIn && nAlpha < 255;
				if( bIn && nRun < 0 )
					nRun = x;
				else if( !bIn && nRun >= 0 )
				{
					pcShape->AddRect( IRect( nRun, y, x - 1, y ) );
					nRun = -1;
				}
				if( bEdge )
				{
					EdgeAlpha_s sPixel = { int16( x ), int16( y ), uint8( nAlpha ) };
					m_cEdgeAlpha.push_back( sPixel );
					if( nEdgeRun < 0 )
						nEdgeRun = x;
				}
				else if( nEdgeRun >= 0 )
				{
					pcTranslucent->AddRect( IRect( nEdgeRun, y, x - 1, y ) );
					nEdgeRun = -1;
				}
			}
		}
	}

	pcShape->Optimize();
	if( pcTranslucent != NULL )
	{
		pcTranslucent->Optimize();
		if( pcTranslucent->IsEmpty() )
		{
			delete pcTranslucent;
			pcTranslucent = NULL;
		}
	}
	m_cEdgeSize = IPoint( nWidth, nHeight );

	SetShapeRegion( pcShape );	// the layer owns them
	SetTranslucentRegion( pcTranslucent );
}

/* The translucent pixels' alpha into the backbuffer (not premultiplied, as
   DM_BLEND takes it), over whatever the window drew there: called before
   they are blended, so the window draws as if it were square */
void Layer::ApplyEdgeAlpha()
{
	if( m_cEdgeAlpha.empty() || !has_alpha_backbuffer( m_pcBackbuffer ) ||
		m_cEdgeSize != IPoint( m_cIFrame.Width() + 1, m_cIFrame.Height() + 1 ) )
		return;

	const IPoint cTopLeft( ConvertToBitmap( Point( 0, 0 ) ) );
	SrvBitmap* pcBitmap = m_pcBackbuffer;
	for( size_t i = 0; i < m_cEdgeAlpha.size(); ++i )
	{
		const EdgeAlpha_s& sPixel = m_cEdgeAlpha[i];
		const int bx = cTopLeft.x + sPixel.x;
		const int by = cTopLeft.y + sPixel.y;
		if( bx < 0 || by < 0 || bx >= pcBitmap->m_nWidth || by >= pcBitmap->m_nHeight )
			continue;
		uint32* pPixel = (uint32*)( pcBitmap->m_pRaster + by * pcBitmap->m_nBytesPerLine ) + bx;
		*pPixel = ( *pPixel & 0x00ffffff ) | ( uint32( sPixel.nAlpha ) << 24 );
	}
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE: The region gate must be closed prior to calling this function
// SEE ALSO:
//----------------------------------------------------------------------------

void Layer::Invalidate( const IRect & cRect, bool bRecursive )
{
	if( m_nHideCount == 0 )
	{
		if( m_pcDamageReg == NULL )
		{
			m_pcDamageReg = new Region( cRect );
		}
		else
		{
			m_pcDamageReg->Include( cRect );
		}
		if( bRecursive )
		{
			for( Layer * pcChild = m_pcBottomChild; NULL != pcChild; pcChild = pcChild->m_pcHigherSibling )
			{
				pcChild->Invalidate( cRect - pcChild->GetIFrame().LeftTop(), true );
			}
		}
	}
}

void Layer::Invalidate( bool bRecursive )
{
	if( m_nHideCount == 0 )
	{
		delete m_pcDamageReg;

		m_pcDamageReg = new Region( static_cast < IRect > ( GetBounds() ) );
		if( bRecursive )
		{
			for( Layer * pcChild = m_pcBottomChild; NULL != pcChild; pcChild = pcChild->m_pcHigherSibling )
			{
				pcChild->Invalidate( true );
			}
		}
	}
}

/** Called when the screenmode has changed.
 * \par
 * \sa
 * \author	Arno Klenke (arno_klenke@yahoo.de)
 *****************************************************************************/
void Layer::ScreenModeChanged()
{
	m_bFontPalletteValid = false;

	for( Layer * pcChild = m_pcBottomChild; NULL != pcChild; pcChild = pcChild->m_pcHigherSibling )
	{
		pcChild->ScreenModeChanged();
	}
}


//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

//----------------------------------------------------------------------------
// NAME:
// DESC:
//		Damage, in every visible transparent child (and through it, its own
//		transparent children), what of cDamage (in our coordinates) it
//		covers: when we paint an area, what is transparent over it must be
//		painted again after us, else our drawing is left over it.
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void Layer::InvalidateTransparentChildren( const Region& cDamage )
{
	for( Layer* pcChild = m_pcBottomChild; NULL != pcChild; pcChild = pcChild->m_pcHigherSibling )
	{
		if( pcChild->m_nHideCount > 0 || ( pcChild->m_nFlags & WID_TRANSPARENT ) == 0 )
		{
			continue;
		}
		const IRect& cFrame = pcChild->m_cIFrame;
		Region cChildDamage;
		ClipRect* pcClip;

		ENUMCLIPLIST( &cDamage.m_cRects, pcClip )
		{
			const IRect cRect = pcClip->m_cBounds & cFrame;
			if( cRect.IsValid() )
			{
				cChildDamage.Include( cRect - cFrame.LeftTop() );
			}
		}
		if( cChildDamage.IsEmpty() )
		{
			continue;
		}
		ENUMCLIPLIST( &cChildDamage.m_cRects, pcClip )
		{
			pcChild->Invalidate( pcClip->m_cBounds, false );
		}
		pcChild->InvalidateTransparentChildren( cChildDamage );
	}
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
//		A transparent layer was just shown or hidden: have what is under it
//		painted again.  Our visibility doesn't change the regions of the
//		layers under us (a transparent layer cuts nothing out of them), so
//		InvalidateNewAreas() finds nothing new there: without this, hiding
//		us leaves our drawing on screen, and showing us draws us over
//		whatever was there before (a tab view's pages, switched, end up
//		drawn over each other).  The nearest layer under us that is not
//		transparent paints the area, then what is transparent over it.
// NOTE:
//		Only the layer whose own visibility flipped does this: in Show()'s
//		recursion into our children their parent is already hidden, and
//		when they are shown again our own area covers theirs.
// SEE ALSO:
//----------------------------------------------------------------------------

void Layer::InvalidateUnderTransparent()
{
	if( ( m_nFlags & WID_TRANSPARENT ) == 0 || m_pcParent == NULL || m_pcParent->m_nHideCount > 0 )
	{
		return;
	}
	IRect cRect = m_cIFrame;
	Layer* pcUnder = m_pcParent;
	while( ( pcUnder->m_nFlags & WID_TRANSPARENT ) && pcUnder->m_pcParent != NULL )
	{
		cRect = ( cRect & pcUnder->GetIBounds() ) + pcUnder->m_cIFrame.LeftTop();
		pcUnder = pcUnder->m_pcParent;
	}
	cRect = cRect & pcUnder->GetIBounds();
	if( !cRect.IsValid() )
	{
		return;
	}
	pcUnder->Invalidate( cRect );
	pcUnder->InvalidateTransparentChildren( Region( cRect ) );
}

void Layer::InvalidateNewAreas( void )
{
	Region *pcRegion;

	if( m_nHideCount > 0 )
	{
		return;
	}
	if( m_pcWindow != NULL && ( m_pcWindow->GetDesktopMask() & ( 1 << get_active_desktop(  ) ) ) == 0 )
	{
		return;
	}

	if( m_bHasInvalidRegs )
	{
		if( ( ( m_nFlags & WID_FULL_UPDATE_ON_H_RESIZE ) && m_cDeltaSize.x != 0 ) || ( ( m_nFlags & WID_FULL_UPDATE_ON_V_RESIZE ) && m_cDeltaSize.y != 0 ) )
		{
			Invalidate( false );
			InvalidateTransparentChildren( Region( GetIBounds() ) );
		}
		else
		{
			
			if( m_pcBitmapReg != NULL )
			{
				pcRegion = new Region( *m_pcBitmapReg );

				if( pcRegion != NULL )
				{
					if( m_pcPrevBitmapReg != NULL )
					{
						pcRegion->Exclude( *m_pcPrevBitmapReg );
					}
					// We paint the new area under what is transparent in it
					InvalidateTransparentChildren( *pcRegion );
					if( m_pcDamageReg == NULL )
					{
						if( pcRegion->IsEmpty() == false )
						{
							m_pcDamageReg = pcRegion;
						}
						else
						{
							delete pcRegion;
						}
					}
					else
					{
						ClipRect *pcClip;

						ENUMCLIPLIST( &pcRegion->m_cRects, pcClip )
						{
							Invalidate( pcClip->m_cBounds );
						}
						delete pcRegion;
					}
				}
			}
		}
		delete m_pcPrevBitmapReg;

		m_pcPrevBitmapReg = NULL;

		m_cDeltaSize = IPoint( 0, 0 );
		m_cDeltaMove = IPoint( 0, 0 );
	}

	for( Layer * pcChild = m_pcBottomChild; NULL != pcChild; pcChild = pcChild->m_pcHigherSibling )
	{
		pcChild->InvalidateNewAreas();
	}
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void Layer::MoveChilds()
{
	if( m_nHideCount > 0 || NULL == m_pcBitmap )
	{
		return;
	}
	if( m_pcWindow != NULL && ( m_pcWindow->GetDesktopMask() & ( 1 << get_active_desktop(  ) ) ) == 0 )
	{
		return;
	}

	Layer *pcChild;

	if( m_bHasInvalidRegs )
	{
		Rect cBounds = GetBounds();
		IRect cIBounds( cBounds );

		for( pcChild = m_pcBottomChild; NULL != pcChild; pcChild = pcChild->m_pcHigherSibling )
		{
			if( pcChild->m_cDeltaMove.x == 0.0f && pcChild->m_cDeltaMove.y == 0.0f )
			{
				continue;
			}
			if( pcChild->m_pcBitmapFullReg == NULL || pcChild->m_pcPrevBitmapFullReg == NULL )
			{
				continue;
			}
			
			Region *pcRegion = new Region( *pcChild->m_pcPrevBitmapFullReg );

			pcRegion->Intersect( *pcChild->m_pcBitmapFullReg );

			ClipRect *pcClip;
			int nCount = 0;

			IPoint cTopLeft( ConvertToBitmap( Point( 0, 0 ) ) );

			IPoint cChildOffset( IPoint( pcChild->m_cIFrame.left, pcChild->m_cIFrame.top ) + cTopLeft );
			IPoint cChildMove( pcChild->m_cDeltaMove );

			ENUMCLIPLIST( &pcRegion->m_cRects, pcClip )
			{
				// Transform into parents coordinate system
				pcClip->m_cBounds += cChildOffset;
				pcClip->m_cMove = cChildMove;
				nCount++;
				__assertw( pcClip->m_cBounds.IsValid() );
			}
			if( nCount == 0 )
			{
				delete pcRegion;

				continue;
			}

			ClipRect **apsClips = new ClipRect *[nCount];

			for( int i = 0; i < nCount; ++i )
			{
				apsClips[i] = pcRegion->m_cRects.RemoveHead();
				__assertw( apsClips[i] != NULL );
			}
			qsort( apsClips, nCount, sizeof( ClipRect * ), SortCmp );

			for( int i = 0; i < nCount; ++i )
			{
				ClipRect *pcClip = apsClips[i];

				m_pcBitmap->m_pcDriver->BltBitmap( m_pcBitmap, m_pcBitmap, pcClip->m_cBounds - pcClip->m_cMove, pcClip->m_cBounds, DM_COPY, 0xff );
				Region::FreeClipRect( pcClip );
			}
			delete[]apsClips;
			delete pcRegion;
		}
		/*    Since the parent window is shrinked before the childs is moved
		 *    we may need to redraw the right and bottom edges.
		 */
		if( NULL != m_pcParent && ( m_cDeltaMove.x != 0.0f || m_cDeltaMove.y != 0.0f ) )
		{
			if( m_pcParent->m_cDeltaSize.x < 0 )
			{
				IRect cRect = cIBounds;

				cRect.left = cRect.right + int ( m_pcParent->m_cDeltaSize.x + m_pcParent->m_cIFrame.right - m_pcParent->m_cIFrame.left - m_cIFrame.right );

				if( cRect.IsValid() )
				{
					Invalidate( cRect );
				}
			}
			if( m_pcParent->m_cDeltaSize.y < 0 )
			{
				IRect cRect = cIBounds;

				cRect.top = cRect.bottom + int ( m_pcParent->m_cDeltaSize.y + m_pcParent->m_cIFrame.bottom - m_pcParent->m_cIFrame.top - m_cIFrame.bottom );

				if( cRect.IsValid() )
				{
					Invalidate( cRect );
				}
			}
		}
		delete m_pcPrevBitmapFullReg;

		m_pcPrevBitmapFullReg = NULL;
	}
	for( pcChild = m_pcBottomChild; NULL != pcChild; pcChild = pcChild->m_pcHigherSibling )
	{
		pcChild->MoveChilds();
	}
}


//----------------------------------------------------------------------------
// NAME:
// DESC:
//		Mark our parent's clipping region modified, and, through transparent
//		parents, each layer above whose region we cut (see
//		ExcludeOpaqueChildren()), up to the first one that isn't transparent.
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void Layer::SetParentRegsDirty()
{
	for( Layer* pcParent = m_pcParent; pcParent != NULL; pcParent = pcParent->m_pcParent )
	{
		pcParent->m_bHasInvalidRegs = true;
		if( ( pcParent->m_nFlags & WID_TRANSPARENT ) == 0 )
		{
			break;
		}
	}
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
//		Remove from pcReg (in this layer's coordinates, cOffset being where
//		this layer's own origin is in them) every visible child that draws
//		all of its frame: those that are not transparent.  A transparent
//		child draws on top of us, so it stays in the region, but what it
//		holds that is not transparent is looked for in turn: else a view
//		that isn't transparent, under a transparent one, would be painted
//		over by this layer whenever this layer paints after it (as when it
//		is added after the window has opened).  cClip is the part of pcReg
//		the children can show in: a child shows only inside its parent.
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void Layer::ExcludeOpaqueChildren( Region* pcReg, const IPoint& cOffset, const IRect& cClip )
{
	for( Layer* pcChild = m_pcBottomChild; NULL != pcChild; pcChild = pcChild->m_pcHigherSibling )
	{
		if( pcChild->m_nHideCount > 0 )
		{
			continue;
		}
		const IRect cFrame = pcChild->m_cIFrame + cOffset;
		if( ( pcChild->m_nFlags & WID_TRANSPARENT ) == 0 )
		{
			if( pcChild->m_pcShapeConstrainReg == NULL )
			{
				const IRect cShown = cFrame & cClip;
				if( cShown.IsValid() )
				{
					pcReg->Exclude( cShown );
				}
			}
			else
			{
				pcReg->Exclude( *pcChild->m_pcShapeConstrainReg, cFrame.LeftTop() );
			}
		}
		else if( pcChild->m_pcBottomChild != NULL && pcChild->m_pcBackbuffer == NULL && cFrame.DoIntersect( cClip ) )
		{
			// (A child with its own backbuffer: what is in it draws there,
			// not in our bitmap)
			pcChild->ExcludeOpaqueChildren( pcReg, cFrame.LeftTop(), cFrame & cClip );
		}
	}
}

void Layer::RebuildRegion( bool bForce )
{
	Layer *pcSibling;
	Layer *pcChild;

	if( m_pcWindow != NULL && ( m_pcWindow->GetDesktopMask() & ( 1 << get_active_desktop(  ) ) ) == 0 )
	{
		return;
	}

	if( m_nHideCount > 0 )
	{
		if( m_pcBitmapReg != NULL )
		{
			DeleteRegions();
		}
		return;
	}

	if( bForce )
	{
		m_bHasInvalidRegs = true;
	}

	if( m_bHasInvalidRegs )
	{
		delete m_pcDrawReg;

		m_pcDrawReg = NULL;

		__assertw( m_pcPrevBitmapReg == NULL );
		__assertw( m_pcPrevBitmapFullReg == NULL );
		
		if( m_pcPrevBitmapFullReg != NULL )
			dbprintf( "%x %x\n", this, g_pcTopView );

		m_pcPrevBitmapReg = m_pcBitmapReg;
		m_pcPrevBitmapFullReg = m_pcBitmapFullReg;

		if( m_pcParent == NULL )
		{
			m_pcBitmapFullReg = new Region( GetIBounds() );
		}
		else
		{
			__assertw( m_pcParent->m_pcBitmapFullReg != NULL );
			if( m_pcParent->m_pcBitmapFullReg == NULL  )
			{
				m_pcBitmapFullReg = new Region( GetIBounds() );
			}
			else
			{
				if( m_pcBackbuffer != NULL ) {
					m_pcBitmapFullReg = new Region( GetIBounds() );
				} else {
					m_pcBitmapFullReg = new Region( *m_pcParent->m_pcBitmapFullReg, m_cIFrame, true );
				}
				}
			if( m_pcShapeConstrainReg != NULL )
			{
				m_pcBitmapFullReg->Intersect( *m_pcShapeConstrainReg );
			}
		}

		IPoint cLeftTop( m_cIFrame.LeftTop() );

		if( m_pcBackbuffer == NULL )
		{
			for( pcSibling = m_pcHigherSibling; NULL != pcSibling; pcSibling = pcSibling->m_pcHigherSibling )
			{
				/***	Remove siblings from region	***/
				if( pcSibling->m_nHideCount == 0 && ( pcSibling->m_nFlags & WID_TRANSPARENT ) == 0 )
				{
					if( pcSibling->m_cIFrame.DoIntersect( m_cIFrame ) )
					{
						if( pcSibling->m_pcShapeConstrainReg == NULL )
						{
							m_pcBitmapFullReg->Exclude( pcSibling->m_cIFrame - cLeftTop );
						}
						else
						{
							m_pcBitmapFullReg->Exclude( *pcSibling->m_pcShapeConstrainReg, pcSibling->m_cIFrame.LeftTop() - cLeftTop );
						}
					}
				}
			}
		}

		m_pcBitmapFullReg->Optimize();
		
		m_pcBitmapReg = new Region( *m_pcBitmapFullReg );		
		
		if( ( m_nFlags & WID_DRAW_ON_CHILDREN ) == 0 )
		{
		
			ExcludeOpaqueChildren( m_pcBitmapReg, IPoint( 0, 0 ), GetIBounds() );
			m_pcBitmapReg->Optimize();
		}
	}
	for( pcChild = m_pcBottomChild; NULL != pcChild; pcChild = pcChild->m_pcHigherSibling )
	{
		pcChild->RebuildRegion( bForce );
	}
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void Layer::ClearDirtyRegFlags()
{
	m_bHasInvalidRegs = false;
	for( Layer * pcChild = m_pcBottomChild; NULL != pcChild; pcChild = pcChild->m_pcHigherSibling )
	{
		pcChild->ClearDirtyRegFlags();
	}
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void Layer::UpdateRegions( bool bForce )
{
	RebuildRegion( bForce );
	MoveChilds();
	InvalidateNewAreas();

	UpdateIfNeeded();
	ClearDirtyRegFlags();
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void Layer::RebuildRedrawRegion( Layer* pcBackbufferedLayer, bool bClearRedrawFlagOnly )
{
	ClipRect* pcLayerClip;
	ClipRect* pcVisibleClip;
	
	if( m_nHideCount > 0 || m_pcBitmapReg == NULL ) 
		return;
	
	if( pcBackbufferedLayer->m_pcBackbuffer == NULL )
		return;
				
	IPoint cTopLeft = IPoint( ConvertToRoot( Point( 0, 0 ) ) );
		

	__assertw( m_pcBitmap != NULL );
	
	/* Intersect the visible region of the directly connected layer with the frame of the layer */		
	if( !bClearRedrawFlagOnly && m_bNeedsRedraw )
	{
		ENUMCLIPLIST( &m_pcBitmapFullReg->m_cRects, pcLayerClip )
		{
			IRect cDstRect = ( ( pcBackbufferedLayer->m_cIFrame ) & ( pcLayerClip->m_cBounds + cTopLeft ) ) - pcBackbufferedLayer->GetIFrame().LeftTop();
		
			if( cDstRect.IsValid() )
			{
				if( pcBackbufferedLayer->m_pcVisibleDamageReg == NULL )
					pcBackbufferedLayer->m_pcVisibleDamageReg = new Region( cDstRect );
				else {
					bool bFound = false;
					ENUMCLIPLIST( ( &pcBackbufferedLayer->m_pcVisibleDamageReg->m_cRects ), pcVisibleClip )
					{
						/* Check if this cliprect is already covered in the damage list */
						if( pcVisibleClip->m_cBounds.Includes( cDstRect ) ) {
							bFound = true;
							break;
						}
						else if( cDstRect.Includes( pcVisibleClip->m_cBounds ) )
						{
							if( !bFound ) {
								pcVisibleClip->m_cBounds = cDstRect;
							}
							else {
								os::ClipRect* pcOldClip = pcVisibleClip;
								pcVisibleClip = pcOldClip->m_pcPrev;
								pcBackbufferedLayer->m_pcVisibleDamageReg->m_cRects.RemoveRect( pcOldClip );
							}
							bFound = true;						
						}
					}
					if( !bFound )
						pcBackbufferedLayer->m_pcVisibleDamageReg->AddRect( cDstRect );
				}
			}
		}
	}
	
	for( Layer * pcChild = m_pcBottomChild; NULL != pcChild; pcChild = pcChild->m_pcHigherSibling )
	{
		/* If m_bNeedRedraw is set then we have already added the damage region of all children */
		pcChild->RebuildRedrawRegion( pcBackbufferedLayer, bClearRedrawFlagOnly || m_bNeedsRedraw );
	}
	
	m_bNeedsRedraw = false;
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

Region *Layer::GetRegion()
{
	if( m_nHideCount > 0 )
	{
		return ( NULL );
	}
	if( m_bIsUpdating && m_pcActiveDamageReg == NULL )
	{
		return ( NULL );
	}

	if( m_bIsUpdating == false )
	{
		if( m_pcDrawConstrainReg == NULL )
		{
			return ( m_pcBitmapReg );
		}
		else
		{
			if( m_pcDrawReg == NULL )
			{
				m_pcDrawReg = new Region( *m_pcBitmapReg );
				m_pcDrawReg->Intersect( *m_pcDrawConstrainReg );
			}
		}
	}
	else if( m_pcDrawReg == NULL && m_pcBitmapReg != NULL )
	{

		m_pcDrawReg = new Region( *m_pcBitmapReg );

		__assertw( m_pcActiveDamageReg != NULL );

		m_pcDrawReg->Intersect( *m_pcActiveDamageReg );
		if( m_pcDrawConstrainReg != NULL )
		{
			m_pcDrawReg->Intersect( *m_pcDrawConstrainReg );
		}
		m_pcDrawReg->Optimize();
	}
	__assertw( NULL != m_pcDrawReg );
	return ( m_pcDrawReg );
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void Layer::PutRegion( Region * pcReg )
{
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void Layer::BeginUpdate()
{
	if( m_pcBitmapReg != NULL )
	{
		m_bIsUpdating = true;
	}
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void Layer::EndUpdate( void )
{
	delete m_pcActiveDamageReg;

	m_pcActiveDamageReg = NULL;
	delete m_pcDrawReg;

	m_pcDrawReg = NULL;
	m_bIsUpdating = false;

	/* Do not send the paint message until the resize has been finished */
	if( m_pcWindow != NULL && m_pcWindow->HasPendingSizeEvents( this ) )
		return;
		
	if( m_pcDamageReg != NULL )
	{
		/* If this is a transparent layer and one of the parent layers has a damage region
		   we do not send the paint message here. Once the parent layer has finished drawing
		   the code in swindow.cpp will call UpdateIfNeeded() which will send our paint message. */
		if( m_nFlags & os::WID_TRANSPARENT )
		{
			Layer* pcParent = m_pcParent;
			while( pcParent != NULL )
			{
				if( pcParent->m_pcDamageReg != NULL )
					return;
				pcParent = pcParent->m_pcParent;
				if( pcParent != NULL && !( pcParent->m_nFlags & os::WID_TRANSPARENT ) )
					break;
			}
		}
		m_pcActiveDamageReg = m_pcDamageReg;
		m_pcDamageReg = NULL;
		Paint( static_cast < Rect > ( m_pcActiveDamageReg->GetBounds() ), true );
	}
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void Layer::SetFont( FontNode * pcFont )
{
	if( pcFont == m_pcFont )
	{
		return;
	}
	if( pcFont != NULL )
	{
		pcFont->AddRef();
		if( m_pcFont != NULL )
		{
			if( m_bIsAddedToFont )
			{
				m_pcFont->RemoveDependency( m_cFontViewListIterator );
				m_bIsAddedToFont = false;
			}
			m_pcFont->Release();
		}
		m_pcFont = pcFont;
		if( m_pUserObject != NULL && m_pcWindow != NULL && m_pcWindow->GetAppTarget() != NULL )
		{
			m_cFontViewListIterator = m_pcFont->AddDependency( m_pcWindow->GetAppTarget(), m_pUserObject );
			m_bIsAddedToFont = true;
		}
	}
	else
	{
		dbprintf( "ERROR : Layer::SetFont() called with NULL pointer\n" );
	}
}

font_height Layer::GetFontHeight() const
{
	if( m_pcFont != NULL )
	{
		SFontInstance *pcFontInst = m_pcFont->GetInstance();

		if( pcFontInst != NULL )
		{
			font_height sHeight;

			sHeight.ascender = pcFontInst->GetAscender();
			sHeight.descender = -pcFontInst->GetDescender();
			sHeight.line_gap = pcFontInst->GetLineGap();
			return ( sHeight );
		}
	}
	font_height sHeight;

	sHeight.ascender = 0;
	sHeight.descender = 0;
	sHeight.line_gap = 0;
	return ( sHeight );
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void Layer::SetFgColor( int nRed, int nGreen, int nBlue, int nAlpha )
{
	m_sFgColor.red = nRed;
	m_sFgColor.green = nGreen;
	m_sFgColor.blue = nBlue;
	m_sFgColor.alpha = nAlpha;
	m_bFontPalletteValid = false;
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void Layer::SetFgColor( Color32_s sColor )
{
	m_sFgColor = sColor;
	m_bFontPalletteValid = false;
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void Layer::SetBgColor( int nRed, int nGreen, int nBlue, int nAlpha )
{
	m_sBgColor.red = nRed;
	m_sBgColor.green = nGreen;
	m_sBgColor.blue = nBlue;
	m_sBgColor.alpha = nAlpha;
	m_bFontPalletteValid = false;
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void Layer::SetBgColor( Color32_s sColor )
{
	m_sBgColor = sColor;
	m_bFontPalletteValid = false;
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void Layer::SetEraseColor( int nRed, int nGreen, int nBlue, int nAlpha )
{
	m_sEraseColor.red = nRed;
	m_sEraseColor.green = nGreen;
	m_sEraseColor.blue = nBlue;
	m_sEraseColor.alpha = nAlpha;
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void Layer::SetEraseColor( Color32_s sColor )
{
	m_sEraseColor = sColor;
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void Layer::Paint( const IRect & cUpdateRect, bool bUpdate )
{
	if( m_nHideCount > 0 || m_bIsUpdating == true || NULL == m_pUserObject )
	{
		return;
	}
	Messenger *pcTarget = m_pcWindow->GetAppTarget();
	
	if( NULL != pcTarget )
	{
		Message cMsg( M_PAINT );

		cMsg.AddPointer( "_widget", GetUserObject() );
		if( cUpdateRect.IsValid() )
			cMsg.AddRect( "_rect", cUpdateRect - m_cIScrollOffset );
		else {
			delete( m_pcActiveDamageReg );
			m_pcActiveDamageReg = NULL;
			return;
		}

		if( pcTarget->SendMessage( &cMsg ) < 0 )
		{
			dbprintf( "Layer::Paint() failed to send M_PAINT message to %s\n", m_cName.c_str() );
		} else {
			m_pcWindow->IncPaintCounter();
		}
	}
}


//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

Layer *FindLayer( int nToken )
{
	Layer *pcLayer = g_pcLayers->GetObj( nToken );

	return ( pcLayer );
}


