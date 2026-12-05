
/*  libatheos.so - the highlevel API library for AtheOS
 *  Copyright (C) 1999 - 2001 Kurt Skauen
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

#include <stdio.h>
#include <errno.h>
#include <string.h>
#include <assert.h>

#include <gui/region.h>
#include <gui/bitmap.h>
#include <math.h>

#include <vector>
#include <algorithm>

using namespace os;

void **Region::s_pFirstClip = NULL;
Locker Region::s_cClipListMutex( "region_cliplist_lock" );


ClipRectList::ClipRectList()
{
	m_pcFirst = NULL;
	m_pcLast = NULL;
	m_nCount = 0;
}

ClipRectList::~ClipRectList()
{
	while( m_pcFirst != NULL )
	{
		ClipRect *pcRect = m_pcFirst;

		m_pcFirst = pcRect->m_pcNext;
		Region::FreeClipRect( pcRect );
	}
}

void ClipRectList::Clear()
{
	while( m_pcFirst != NULL )
	{
		ClipRect *pcRect = m_pcFirst;

		m_pcFirst = pcRect->m_pcNext;
		Region::FreeClipRect( pcRect );
	}
	m_pcLast = NULL;
	m_nCount = 0;
}

void ClipRectList::AddRect( ClipRect * pcRect )
{
	pcRect->m_pcPrev = NULL;
	pcRect->m_pcNext = m_pcFirst;
	if( m_pcFirst != NULL )
	{
		m_pcFirst->m_pcPrev = pcRect;
	}
	m_pcFirst = pcRect;
	if( m_pcLast == NULL )
	{
		m_pcLast = pcRect;
	}
	m_nCount++;
}

void ClipRectList::RemoveRect( ClipRect * pcRect )
{
	if( pcRect->m_pcPrev != NULL )
	{
		pcRect->m_pcPrev->m_pcNext = pcRect->m_pcNext;
	}
	else
	{
		m_pcFirst = pcRect->m_pcNext;
	}
	if( pcRect->m_pcNext != NULL )
	{
		pcRect->m_pcNext->m_pcPrev = pcRect->m_pcPrev;
	}
	else
	{
		m_pcLast = pcRect->m_pcPrev;
	}
	m_nCount--;
}

ClipRect *ClipRectList::RemoveHead()
{
	if( m_nCount == 0 )
	{
		return ( NULL );
	}
	ClipRect *pcClip = m_pcFirst;

	m_pcFirst = pcClip->m_pcNext;
	if( m_pcFirst == NULL )
	{
		m_pcLast = NULL;
	}
	m_nCount--;
	return ( pcClip );
}

void ClipRectList::StealRects( ClipRectList * pcList )
{
	if( pcList->m_pcFirst == NULL )
	{
		assert( pcList->m_pcLast == NULL );
		return;
	}

	if( m_pcFirst == NULL )
	{
		assert( m_pcLast == NULL );
		m_pcFirst = pcList->m_pcFirst;
		m_pcLast = pcList->m_pcLast;
	}
	else
	{
		m_pcLast->m_pcNext = pcList->m_pcFirst;
		pcList->m_pcFirst->m_pcPrev = m_pcLast;
		m_pcLast = pcList->m_pcLast;
	}
	m_nCount += pcList->m_nCount;

	pcList->m_pcFirst = NULL;
	pcList->m_pcLast = NULL;
	pcList->m_nCount = 0;
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

Region::Region()
{
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

Region::Region( const IRect & cRect )
{
	AddRect( cRect );
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

Region::Region( const Region & cReg )
{
	Set( cReg );
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

Region::Region( const Region & cReg, const IRect & cRectangle, bool bNormalize )
{
	ClipRect *pcOldClip;

	IPoint cLefTop = cRectangle.LeftTop();

	ENUMCLIPLIST( &cReg.m_cRects, pcOldClip )
	{
		IRect cRect;
		ClipRect *pcNewClip;

		cRect = pcOldClip->m_cBounds & cRectangle;

		if( cRect.IsValid() )
		{
			pcNewClip = AllocClipRect();
			if( pcNewClip != NULL )
			{
				if( bNormalize )
				{
					cRect -= cLefTop;
				}
				pcNewClip->m_cBounds = cRect;
				m_cRects.AddRect( pcNewClip );
			}
		}
	}
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

Region::~Region()
{
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

ClipRect *Region::AllocClipRect()
{
	int nError;

	while( ( nError = s_cClipListMutex.Lock() ) < 0 )
	{
		dbprintf( "Region::AllocClipRect failed to lock list : %s (%d)\n", strerror( errno ), nError );
		if( EINTR != errno )
		{
			return ( NULL );
		}
	}
	if( s_pFirstClip == NULL )
	{
		s_cClipListMutex.Unlock();
		return ( new ClipRect );
	}

	void **pHeader = s_pFirstClip;

	s_pFirstClip = ( void ** )pHeader[0];

	s_cClipListMutex.Unlock();

	return ( ( ClipRect * ) pHeader );
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void Region::FreeClipRect( ClipRect * pcRect )
{
	int nError;

	while( ( nError = s_cClipListMutex.Lock() ) < 0 )
	{
		dbprintf( "Region::FreeClipRect failed to lock list : %s (%d)\n", strerror( errno ), nError );
		if( EINTR != errno )
		{
			return;
		}
	}

	( ( void ** )pcRect )[0] = s_pFirstClip;
	s_pFirstClip = ( void ** )pcRect;

	s_cClipListMutex.Unlock();
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void Region::Set( const IRect & cRect )
{
	Clear();
	AddRect( cRect );
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void Region::Set( const Region & cReg )
{
	ClipRect *pcClip;

	Clear();

	ENUMCLIPLIST( &cReg.m_cRects, pcClip )
	{
		AddRect( pcClip->m_cBounds );
	}
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void Region::Clear( void )
{
	m_cRects.Clear();
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

ClipRect *Region::AddRect( const IRect & cRect )
{
	ClipRect *pcClipRect;

	pcClipRect = AllocClipRect();

	if( pcClipRect != NULL )
	{
		pcClipRect->m_cBounds = cRect;
		m_cRects.AddRect( pcClipRect );
		return ( pcClipRect );
	}
	return ( NULL );
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void Region::Include( const IRect & cRect )
{
	ClipRect *DClip;
	Region cTmpReg( cRect );


	ENUMCLIPLIST( &m_cRects, DClip )
	{			/* remove all areas already present in drawlist */
		cTmpReg.Exclude( DClip->m_cBounds );
	}
	m_cRects.StealRects( &cTmpReg.m_cRects );
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void Region::Exclude( const IRect & cRect )
{
	ClipRectList cNewList;
	ClipRect *pcClip;
	IRect cNew[4];

	while( m_cRects.m_pcFirst != NULL )
	{
		pcClip = m_cRects.RemoveHead();

		IRect cHide = cRect & pcClip->m_cBounds;

		if( cHide.IsValid() == false )
		{
			cNewList.AddRect( pcClip );
			continue;
		}

	  /*** boundaries of the four possible rectangles surounding the one to remove.	***/

		cNew[3] = IRect( pcClip->m_cBounds.left, pcClip->m_cBounds.top, pcClip->m_cBounds.right, cHide.top - 1 );
		cNew[2] = IRect( pcClip->m_cBounds.left, cHide.bottom + 1, pcClip->m_cBounds.right, pcClip->m_cBounds.bottom );
		cNew[0] = IRect( pcClip->m_cBounds.left, cHide.top, cHide.left - 1, cHide.bottom );
		cNew[1] = IRect( cHide.right + 1, cHide.top, pcClip->m_cBounds.right, cHide.bottom );

		FreeClipRect( pcClip );

		for( int i = 0; i < 4; ++i )
		{		// Create clip rects for the remainding areas.
			if( cNew[i].IsValid() )
			{
				ClipRect *pcNewClip;

				pcNewClip = AllocClipRect();

				if( pcNewClip != NULL )
				{
					pcNewClip->m_cBounds = cNew[i];
					cNewList.AddRect( pcNewClip );
				}
			}
		}
	}
	m_cRects.m_pcLast = NULL;
	m_cRects.StealRects( &cNewList );
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void Region::Exclude( const Region & cReg )
{
	ClipRect *pcClip;

	ENUMCLIPLIST( &cReg.m_cRects, pcClip )
	{
		Exclude( pcClip->m_cBounds );
	}
}

/** 
 * \par Description:
 * \par Note:
 * \par Warning:
 * \return
 * \par Error codes:
 * \since 0.3.7
 * \sa
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

void Region::Exclude( const Region & cReg, const IPoint & cOffset )
{
	ClipRect *pcClip;

	ENUMCLIPLIST( &cReg.m_cRects, pcClip )
	{
		Exclude( pcClip->m_cBounds + cOffset );
	}
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void Region::Intersect( const Region & cReg )
{
	ClipRect *pcVClip;
	ClipRect *pcHClip;

	ClipRectList cList;

	ENUMCLIPLIST( &cReg.m_cRects, pcVClip )
	{
		ENUMCLIPLIST( &m_cRects, pcHClip )
		{
			IRect cRect = pcVClip->m_cBounds & pcHClip->m_cBounds;

			if( cRect.IsValid() )
			{
				ClipRect *pcNewClip = AllocClipRect();

				if( pcNewClip != NULL )
				{
					pcNewClip->m_cBounds = cRect;
					cList.AddRect( pcNewClip );
				}
			}
		}
	}

	Clear();

	m_cRects.StealRects( &cList );
}

/** 
 * \par Description:
 * \par Note:
 * \par Warning:
 * \return
 * \par Error codes:
 * \since 0.3.7
 * \sa
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

void Region::Intersect( const Region & cReg, const IPoint & cOffset )
{
	ClipRect *pcVClip;
	ClipRect *pcHClip;

	ClipRectList cList;

	ENUMCLIPLIST( &cReg.m_cRects, pcVClip )
	{
		ENUMCLIPLIST( &m_cRects, pcHClip )
		{
			IRect cRect = ( pcVClip->m_cBounds + cOffset ) & pcHClip->m_cBounds;

			if( cRect.IsValid() )
			{
				ClipRect *pcNewClip = AllocClipRect();

				if( pcNewClip != NULL )
				{
					pcNewClip->m_cBounds = cRect;
					cList.AddRect( pcNewClip );
				}
			}
		}
	}

	Clear();

	m_cRects.StealRects( &cList );
}


//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

IRect Region::GetBounds() const
{
	IRect cBounds( 999999, 999999, -999999, -999999 );
	ClipRect *pcClip;

	ENUMCLIPLIST( &m_cRects, pcClip )
	{
		cBounds |= pcClip->m_cBounds;
	}
	return ( cBounds );
}


class HSortCmp
{
      public:
	bool operator() ( const ClipRect * pcRect1, ClipRect * pcRect2 )
	{
		return ( pcRect1->m_cBounds.left < pcRect2->m_cBounds.left );
	}
};

class VSortCmp
{
      public:
	bool operator() ( const ClipRect * pcRect1, ClipRect * pcRect2 )
	{
		return ( pcRect1->m_cBounds.top < pcRect2->m_cBounds.top );
	}
};

void Region::Optimize()
{
	std::vector < ClipRect * >cList;

	if( m_cRects.GetCount() <= 1 )
	{
		return;
	}
	cList.reserve( m_cRects.GetCount() );

	ClipRect *pcClip;

	ENUMCLIPLIST( &m_cRects, pcClip )
	{
		cList.push_back( pcClip );
	}
	bool bSomeRemoved = true;

	while( cList.size() > 1 && bSomeRemoved )
	{
		bSomeRemoved = false;
		std::sort( cList.begin(), cList.end(  ), HSortCmp(  ) );
		for( int i = 0; i < int ( cList.size() ) - 1; )
		{
			if( cList[i]->m_cBounds.right == cList[i + 1]->m_cBounds.left - 1 && cList[i]->m_cBounds.top == cList[i + 1]->m_cBounds.top && cList[i]->m_cBounds.bottom == cList[i + 1]->m_cBounds.bottom )
			{
				cList[i]->m_cBounds.right = cList[i + 1]->m_cBounds.right;
				m_cRects.RemoveRect( cList[i + 1] );
				Region::FreeClipRect( cList[i + 1] );
				cList.erase( cList.begin() + i + 1 );
				bSomeRemoved = true;
			}
			else
			{
				++i;
			}
		}
		if( cList.size() <= 1 )
		{
			break;
		}
		std::sort( cList.begin(), cList.end(  ), VSortCmp(  ) );
		for( int i = 0; i < int ( cList.size() ) - 1; )
		{
			if( cList[i]->m_cBounds.bottom == cList[i + 1]->m_cBounds.top - 1 && cList[i]->m_cBounds.left == cList[i + 1]->m_cBounds.left && cList[i]->m_cBounds.right == cList[i + 1]->m_cBounds.right )
			{
				cList[i]->m_cBounds.bottom = cList[i + 1]->m_cBounds.bottom;
				m_cRects.RemoveRect( cList[i + 1] );
				Region::FreeClipRect( cList[i + 1] );
				cList.erase( cList.begin() + i + 1 );
				bSomeRemoved = true;
			}
			else
			{
				++i;
			}
		}
	}
}

//----------------------------------------------------------------------------
// Shapes, operators and queries (Pyro)
//----------------------------------------------------------------------------

/* One row's run of pixels, x0 to x1, if there is one */
static void add_run( Region* pcReg, int x0, int x1, int y )
{
	if( x1 >= x0 )
		pcReg->AddRect( IRect( x0, y, x1, y ) );
}

/** A rectangle with rounded corners.
 * \par Description:
 *	Each chosen corner is cut to a quarter circle of radius nRadius; a pixel
 *	is in the region when its centre is inside the curve.  The radius is
 *	limited to half the rectangle's smaller side.
 * \param cRect The rectangle.
 * \param nRadius The corners' radius in pixels; 0 gives the plain rectangle.
 * \param nCorners Which corners to round: CORNER_ALL, or CORNER_TOP_LEFT and
 *	the others ORed together (CORNER_TOP and the like name two).
 * \since Pyro
 *****************************************************************************/
Region Region::RoundedRect( const IRect & cRect, int nRadius, uint32 nCorners )
{
	Region cReg;

	if( !cRect.IsValid() )
		return ( cReg );

	const int nWidth = cRect.Width() + 1;
	const int nHeight = cRect.Height() + 1;
	nRadius = std::min( nRadius, std::min( nWidth, nHeight ) / 2 );
	if( nRadius <= 0 || ( nCorners & CORNER_ALL ) == 0 )
	{
		cReg.AddRect( cRect );
		return ( cReg );
	}

	for( int i = 0; i < nRadius; ++i )
	{
		// How far row i from the top (or bottom) edge is cut in
		const double vDy = nRadius - ( i + 0.5 );
		const int nInset = std::max( 0, int ( ceil( nRadius - sqrt( double ( nRadius * nRadius ) - vDy * vDy ) - 0.5 ) ) );

		add_run( &cReg, cRect.left + ( ( nCorners & CORNER_TOP_LEFT ) ? nInset : 0 ),
			 cRect.right - ( ( nCorners & CORNER_TOP_RIGHT ) ? nInset : 0 ), cRect.top + i );
		add_run( &cReg, cRect.left + ( ( nCorners & CORNER_BOTTOM_LEFT ) ? nInset : 0 ),
			 cRect.right - ( ( nCorners & CORNER_BOTTOM_RIGHT ) ? nInset : 0 ), cRect.bottom - i );
	}
	if( nHeight > 2 * nRadius )
		cReg.AddRect( IRect( cRect.left, cRect.top + nRadius, cRect.right, cRect.bottom - nRadius ) );
	cReg.Optimize();
	return ( cReg );
}

/** The ellipse that fits in a rectangle (a circle in a square).
 * \since Pyro
 *****************************************************************************/
Region Region::Ellipse( const IRect & cBounds )
{
	Region cReg;

	if( !cBounds.IsValid() )
		return ( cReg );

	const double vRx = ( cBounds.Width() + 1 ) / 2.0;
	const double vRy = ( cBounds.Height() + 1 ) / 2.0;
	const double vCx = cBounds.left + vRx;
	const double vCy = cBounds.top + vRy;

	for( int y = cBounds.top; y <= cBounds.bottom; ++y )
	{
		const double vNy = ( y + 0.5 - vCy ) / vRy;
		if( vNy * vNy > 1.0 )
			continue;
		const double vHalf = vRx * sqrt( 1.0 - vNy * vNy );
		add_run( &cReg, std::max( cBounds.left, int ( ceil( vCx - vHalf - 0.5 ) ) ),
			 std::min( cBounds.right, int ( floor( vCx + vHalf - 0.5 ) ) ), y );
	}
	cReg.Optimize();
	return ( cReg );
}

/** A slice of the ellipse that fits in a rectangle: a pie wedge, or with an
 *  inner ratio a piece of a ring.
 * \par Description:
 *	Angles are in degrees, clockwise from straight up (12 o'clock), so a
 *	pie menu's first item can be Sector( cBounds, -22.5f, 22.5f, 0.3f ).
 *	The slice runs clockwise from vStartAngle to vEndAngle; a sweep of 360
 *	degrees or more is the whole ellipse (or ring).  On an ellipse that
 *	isn't a circle the angles are those of the circle it is stretched from.
 *
 *	Hit-test a menu with Contains() on each item's sector.
 * \param cBounds The rectangle the whole ellipse fits in.
 * \param vStartAngle Where the slice starts.
 * \param vEndAngle Where it ends.
 * \param vInnerRatio The hole in the middle, as a fraction (0 to 1) of the
 *	ellipse's size: 0 for a pie wedge, 0.5 for a ring half as wide.
 * \since Pyro
 *****************************************************************************/
Region Region::Sector( const IRect & cBounds, float vStartAngle, float vEndAngle, float vInnerRatio )
{
	Region cReg;

	if( !cBounds.IsValid() || vEndAngle <= vStartAngle )
		return ( cReg );

	const double vRx = ( cBounds.Width() + 1 ) / 2.0;
	const double vRy = ( cBounds.Height() + 1 ) / 2.0;
	const double vCx = cBounds.left + vRx;
	const double vCy = cBounds.top + vRy;
	const double vInner2 = double ( vInnerRatio ) * vInnerRatio;
	const double vSweep = vEndAngle - vStartAngle;
	const bool bFull = vSweep >= 360.0;
	const double vStart = fmod( fmod( double ( vStartAngle ), 360.0 ) + 360.0, 360.0 );

	for( int y = cBounds.top; y <= cBounds.bottom; ++y )
	{
		const double vNy = ( y + 0.5 - vCy ) / vRy;
		int nRun = -1;

		for( int x = cBounds.left; x <= cBounds.right + 1; ++x )
		{
			bool bIn = false;
			if( x <= cBounds.right )
			{
				const double vNx = ( x + 0.5 - vCx ) / vRx;
				const double vD2 = vNx * vNx + vNy * vNy;
				if( vD2 <= 1.0 && vD2 >= vInner2 )
				{
					if( bFull )
						bIn = true;
					else
					{
						// Clockwise from up: up is -y on the screen
						double vAngle = atan2( vNx, -vNy ) * 180.0 / M_PI - vStart;
						vAngle = fmod( vAngle + 720.0, 360.0 );
						bIn = vAngle < vSweep;
					}
				}
			}
			if( bIn && nRun < 0 )
				nRun = x;
			else if( !bIn && nRun >= 0 )
			{
				add_run( &cReg, nRun, x - 1, y );
				nRun = -1;
			}
		}
	}
	cReg.Optimize();
	return ( cReg );
}

/** The pixels of a bitmap whose alpha reaches a threshold.
 * \par Description:
 *	For shapes drawn as images: the bitmap's alpha channel (CS_RGBA32, or
 *	CS_RGB32 with alpha) gives the shape, in the bitmap's own coordinates.
 *	A bitmap without alpha, or whose raster can't be read (no
 *	SHARE_FRAMEBUFFER), gives its whole rectangle.
 *
 *	A region has no soft edges.  For a window shaped by an image with
 *	antialiased edges, use os::Window::SetShapeMask() instead, which keeps
 *	the partly transparent pixels.
 * \param pcMask The image.
 * \param nThreshold The least alpha (1 to 255) a pixel needs to be in.
 * \since Pyro
 *****************************************************************************/
Region Region::FromAlpha( const Bitmap * pcMask, uint8 nThreshold )
{
	Region cReg;

	if( pcMask == NULL )
		return ( cReg );

	const IRect cBounds( pcMask->GetBounds() );
	Bitmap* pcBitmap = const_cast < Bitmap * >( pcMask );
	const uint8* pRaster = pcBitmap->LockRaster();
	const color_space eSpace = pcMask->GetColorSpace();

	if( pRaster == NULL || ( eSpace != CS_RGBA32 && eSpace != CS_RGB32 ) )
	{
		cReg.AddRect( cBounds );
		return ( cReg );
	}
	if( nThreshold == 0 )
		nThreshold = 1;

	const int nBytesPerRow = pcMask->GetBytesPerRow();
	for( int y = 0; y <= cBounds.Height(); ++y )
	{
		const uint32* pRow = reinterpret_cast < const uint32 * >( pRaster + y * nBytesPerRow );
		int nRun = -1;
		for( int x = 0; x <= cBounds.Width() + 1; ++x )
		{
			const bool bIn = x <= cBounds.Width() && ( pRow[x] >> 24 ) >= nThreshold;
			if( bIn && nRun < 0 )
				nRun = x;
			else if( !bIn && nRun >= 0 )
			{
				add_run( &cReg, nRun, x - 1, y );
				nRun = -1;
			}
		}
	}
	cReg.Optimize();
	return ( cReg );
}

Region & Region::operator=( const Region & cReg )
{
	if( &cReg != this )
		Set( cReg );
	return ( *this );
}

/** Union: add every pixel of cReg. \since Pyro */
Region & Region::operator|=( const Region & cReg )
{
	if( &cReg == this )
		return ( *this );
	ClipRect *pcClip;
	ENUMCLIPLIST( &cReg.m_cRects, pcClip )
		Include( pcClip->m_cBounds );
	return ( *this );
}

/** Intersection: keep only the pixels also in cReg. \since Pyro */
Region & Region::operator&=( const Region & cReg )
{
	if( &cReg != this )
		Intersect( cReg );
	return ( *this );
}

/** Difference: take away every pixel of cReg. \since Pyro */
Region & Region::operator-=( const Region & cReg )
{
	if( &cReg == this )
		Clear();
	else
		Exclude( cReg );
	return ( *this );
}

Region Region::operator|( const Region & cReg ) const
{
	Region cResult( *this );
	cResult |= cReg;
	return ( cResult );
}

Region Region::operator&( const Region & cReg ) const
{
	Region cResult( *this );
	cResult &= cReg;
	return ( cResult );
}

Region Region::operator-( const Region & cReg ) const
{
	Region cResult( *this );
	cResult -= cReg;
	return ( cResult );
}

/** Whether the pixel is in the region. \since Pyro */
bool Region::Contains( const IPoint & cPos ) const
{
	ClipRect *pcClip;
	ENUMCLIPLIST( &m_cRects, pcClip )
	{
		if( pcClip->m_cBounds.DoIntersect( cPos ) )
			return ( true );
	}
	return ( false );
}

/** Whether the point (a view's mouse position) is in the region: the pixel
 *  it falls on. \since Pyro */
bool Region::Contains( const Point & cPos ) const
{
	return ( Contains( IPoint( int ( floor( cPos.x ) ), int ( floor( cPos.y ) ) ) ) );
}

/** Whether any of the rectangle is in the region. \since Pyro */
bool Region::Intersects( const IRect & cRect ) const
{
	ClipRect *pcClip;
	ENUMCLIPLIST( &m_cRects, pcClip )
	{
		if( pcClip->m_cBounds.DoIntersect( cRect ) )
			return ( true );
	}
	return ( false );
}

/** Move the whole region by an offset. \since Pyro */
void Region::Translate( const IPoint & cOffset )
{
	ClipRect *pcClip;
	ENUMCLIPLIST( &m_cRects, pcClip )
		pcClip->m_cBounds += cOffset;
}
