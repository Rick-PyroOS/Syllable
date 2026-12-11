/*  Splitter class
 *  Copyright (C) 2002 Sebastien Keim
 *  Copyright (C) 2003 - 2004 Syllable Team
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
 *
 *  You should have received a copy of the GNU Library General Public
 *  License along with this library; if not, write to the Free
 *  Software Foundation, Inc., 59 Temple Place - Suite 330, Boston,
 *  MA 02111-1307, USA
 */

#include <algorithm>
#include <math.h>
#include <gui/view.h>
#include <gui/rect.h>
#include <gui/splitter.h>
#include <gui/window.h>
#include <util/application.h>
#include <util/looper.h>
#include <util/message.h>
#include <graphics/controllook.h>
#include <graphics/graphics.h>
#include "themecursor.h"

using namespace os;

static const HandlerId FIRST_SPLITTER_HANDLER = 0x52000000;
// How far the arrow keys move the bar, and with Ctrl
static const float NUDGE = 10.0f;
static const float NUDGE_FINE = 1.0f;

namespace os_priv
{
	// The bar between the views: draws itself through the control look,
	// shows the two-way pointer, and passes presses, drags and keys to
	// the splitter
	class SplitterSeparator : public View
	{
	public:
		SplitterSeparator( const Rect& cFrame, const String& cName, Splitter* pcSplitter )
			: View( cFrame, cName, CF_FOLLOW_TOP | CF_FOLLOW_LEFT, WID_WILL_DRAW | WID_TRANSPARENT ),
			  m_eOrientation( HORIZONTAL ), m_pcSplitter( pcSplitter ), m_bHover( false ), m_bCursor( false ), m_bTracking( false ) {}
		~SplitterSeparator()
		{
			_PopCursor();
		}

		void Paint( const Rect& cUpdateRect ) {}
		void Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics );

		void SetOrientation( orientation eOrientation )
		{
			m_eOrientation = eOrientation;
			Invalidate();
		}
		bool IsHovered() const { return m_bHover; }
		bool IsTracking() const { return m_bTracking; }

		void MouseMove( const Point& cNewPos, int nCode, uint32 nButtons, Message* pcData );
		void MouseDown( const Point& cPosition, uint32 nButtons );
		void MouseUp( const Point& cPosition, uint32 nButtons, Message* pcData );
		void KeyDown( const char* pzString, const char* pzRawString, uint32 nQualifiers );
		void Activated( bool bIsActive ) { Invalidate(); Flush(); }
		void DetachedFromWindow()
		{
			_PopCursor();
			m_bHover = m_bTracking = false;
			View::DetachedFromWindow();
		}

	private:
		friend class os::Splitter;
		void _SetHover( bool bHover )
		{
			if( bHover == m_bHover )
				return;
			m_bHover = bHover;
			Invalidate();
			Flush();
		}
		void _PushCursor()
		{
			if( m_bCursor )
				return;
			// The theme's pointers: a level bar moves up and down, an
			// upright one left and right
			m_bCursor = os_priv::push_theme_cursor( m_eOrientation == HORIZONTAL ? "resize-ns" : "resize-ew" );
		}
		void _PopCursor()
		{
			if( !m_bCursor )
				return;
			m_bCursor = false;
			if( Application::GetInstance() != NULL )
				Application::GetInstance()->PopCursor();
		}
		// The pointer in the splitter's coordinates
		Point _InSplitter( const Point& cPos ) const
		{
			return cPos + GetFrame().LeftTop();
		}

		orientation m_eOrientation;
		Splitter* m_pcSplitter;
		bool m_bHover;
		bool m_bCursor;
		bool m_bTracking;
	};
}				//namespace os_priv

class Splitter::Private
{
public:
	View* m_pView1;
	View* m_pView2;
	float m_vLimit1;
	float m_vLimit2;
	Point m_OldPosition;
	float m_SeparatorWidth;
	float m_vSplitPos;
	orientation m_eOrientation;
	os_priv::SplitterSeparator* m_pSeparator;
	int m_nCollapsible;
	int m_nCollapsed;
	bool m_abHidden[2];
	HandlerId m_nNextId;
	CallbackList<float> m_cMovedHandlers;

	// Sizes along the split
	float Along( const Point& p ) const
	{
		return m_eOrientation == VERTICAL ? p.y : p.x;
	}
	float Length( const Rect& r ) const
	{
		return m_eOrientation == VERTICAL ? r.Height() + 1.0f : r.Width() + 1.0f;
	}
	float Limit1() const
	{
		return std::max( m_vLimit1, Along( m_pView1->GetPreferredSize( false ) ) );
	}
	float Limit2() const
	{
		return std::max( m_vLimit2, Along( m_pView2->GetPreferredSize( false ) ) );
	}
	// The room the two views share past their limits
	float Free( const Rect& cBounds ) const
	{
		return Length( cBounds ) - m_SeparatorWidth - Limit1() - Limit2();
	}
	// The first view's size for a ratio
	float SizeFor( const Rect& cBounds, float vRatio ) const
	{
		return floor( Limit1() + std::max( 0.0f, Free( cBounds ) ) * vRatio + 0.5f );
	}
	// The ratio for a first view of vSize, its limits kept
	float RatioFor( const Rect& cBounds, float vSize ) const
	{
		const float vFree = Free( cBounds );
		if( vFree <= 0.0f )
			return m_vSplitPos;
		return std::max( 0.0f, std::min( 1.0f, ( vSize - Limit1() ) / vFree ) );
	}
	void ShowView( int n, bool bShow )
	{
		View* pcView = n == 1 ? m_pView1 : m_pView2;
		bool& bHidden = m_abHidden[n - 1];
		if( bShow == !bHidden )
			return;
		bHidden = !bShow;
		pcView->Show( bShow );
	}
	// Lay the views and the bar out with the first view vSize long
	void Place( const Rect& r, float vSize )
	{
		vSize = std::max( 0.0f, std::min( floor( vSize ), Length( r ) - m_SeparatorWidth ) );
		Rect f1, rs, f2;
		if( m_eOrientation == VERTICAL )
		{
			f1 = Rect( r.left, r.top, r.right, r.top + vSize - 1.0f );
			rs = Rect( r.left, r.top + vSize, r.right, r.top + vSize + m_SeparatorWidth - 1.0f );
			f2 = Rect( r.left, rs.bottom + 1.0f, r.right, r.bottom );
		}
		else
		{
			f1 = Rect( r.left, r.top, r.left + vSize - 1.0f, r.bottom );
			rs = Rect( r.left + vSize, r.top, r.left + vSize + m_SeparatorWidth - 1.0f, r.bottom );
			f2 = Rect( rs.right + 1.0f, r.top, r.right, r.bottom );
		}
		ShowView( 1, m_nCollapsed != 1 );
		ShowView( 2, m_nCollapsed != 2 );
		m_pView1->SetFrame( f1.Floor() );
		m_pSeparator->SetFrame( rs.Floor() );
		m_pView2->SetFrame( f2.Floor() );
		// The bar is transparent: what the move copied with it is stale
		m_pSeparator->Invalidate();
	}
};

void os_priv::SplitterSeparator::Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics )
{
	graphics::ControlLook* pcLook = graphics::ControlLook::Get();
	uint32 nState = 0;
	if( m_bHover || m_bTracking )
		nState |= graphics::ControlLook::STATE_HOVER;
	if( m_bTracking )
		nState |= graphics::ControlLook::STATE_ACTIVE;
	if( HasFocus() )
		nState |= graphics::ControlLook::STATE_FOCUSED;
	pcLook->DrawSplitter( cGraphics, this, GetBounds(), m_eOrientation, nState );
}

void os_priv::SplitterSeparator::MouseMove( const Point& cNewPos, int nCode, uint32 nButtons, Message* pcData )
{
	const bool bOver = nCode == MOUSE_ENTERED || nCode == MOUSE_INSIDE;
	_SetHover( bOver );
	// The pointer stays a two-way arrow through a drag, wherever it goes
	if( bOver || m_bTracking )
		_PushCursor();
	else
		_PopCursor();
	if( m_bTracking )
	{
		if( nButtons & 1 )
			m_pcSplitter->_Track( _InSplitter( cNewPos ) );
		else
			MouseUp( cNewPos, 1, NULL );	// The release went elsewhere
	}
	View::MouseMove( cNewPos, nCode, nButtons, pcData );
}

void os_priv::SplitterSeparator::MouseDown( const Point& cPosition, uint32 nButtons )
{
	if( nButtons != 1 )
	{
		View::MouseDown( cPosition, nButtons );
		return;
	}
	MakeFocus();
	int32 nClicks = 1;
	Looper* pcLooper = GetLooper();
	Message* pcMsg = pcLooper != NULL ? pcLooper->GetCurrentMessage() : NULL;
	if( pcMsg == NULL || pcMsg->FindInt32( "_clicks", &nClicks ) != 0 )
		nClicks = 1;
	if( nClicks == 2 )
	{
		m_pcSplitter->ToggleCollapse();
		return;
	}
	m_bTracking = true;
	m_pcSplitter->StartTracking( _InSplitter( cPosition ) );
	Invalidate();
	Flush();
}

void os_priv::SplitterSeparator::MouseUp( const Point& cPosition, uint32 nButtons, Message* pcData )
{
	if( m_bTracking )
	{
		m_bTracking = false;
		if( !GetBounds().DoIntersect( cPosition ) )
		{
			_SetHover( false );
			_PopCursor();
		}
		Invalidate();
		Flush();
		return;
	}
	View::MouseUp( cPosition, nButtons, pcData );
}

void os_priv::SplitterSeparator::KeyDown( const char* pzString, const char* pzRawString, uint32 nQualifiers )
{
	if( nQualifiers & QUAL_ALT )
	{
		m_pcSplitter->KeyDown( pzString, pzRawString, nQualifiers );
		return;
	}
	const bool bLevel = m_eOrientation == HORIZONTAL;	// Stacked views
	const float vStep = ( nQualifiers & QUAL_CTRL ) ? NUDGE_FINE : NUDGE;
	float vBy = 0.0f;
	switch( pzString[0] )
	{
	case VK_LEFT_ARROW:
		if( !bLevel )
			vBy = -vStep;
		break;
	case VK_RIGHT_ARROW:
		if( !bLevel )
			vBy = vStep;
		break;
	case VK_UP_ARROW:
		if( bLevel )
			vBy = -vStep;
		break;
	case VK_DOWN_ARROW:
		if( bLevel )
			vBy = vStep;
		break;
	case VK_HOME:
		vBy = -1.0e6f;
		break;
	case VK_END:
		vBy = 1.0e6f;
		break;
	case VK_ENTER:
	case VK_SPACE:
		m_pcSplitter->ToggleCollapse();
		return;
	default:
		break;
	}
	if( vBy == 0.0f )
	{
		m_pcSplitter->KeyDown( pzString, pzRawString, nQualifiers );
		return;
	}
	m_pcSplitter->SplitBy( vBy );
	m_pcSplitter->_UserMoved();
}

/** Create a splitter
 * \param cFrame, cTitle, nResizeMask, nFlags: as for os::View
 * \param pView1, pView2: the views, the first at the left (or top); the
 *	splitter takes them as its children
 * \param eOrientation: HORIZONTAL for side by side, VERTICAL for stacked
 */
Splitter::Splitter( const Rect& cFrame, const String& cTitle, View* pView1, View* pView2, orientation eOrientation, uint32 nResizeMask, uint32 nFlags )
	// Transparent: what is behind shows round the bar, as for the
	// other controls
	: View( cFrame, cTitle, nResizeMask, ( nFlags | WID_TRANSPARENT ) & ~WID_CLEAR_BACKGROUND )
{
	m = new Private;
	m->m_pView1 = pView1;
	m->m_pView2 = pView2;
	m->m_vLimit1 = 0.0f;
	m->m_vLimit2 = 0.0f;
	m->m_vSplitPos = 0.5f;
	m->m_SeparatorWidth = graphics::ControlLook::Get()->GetSplitterThickness( this );
	m->m_eOrientation = eOrientation == VERTICAL ? HORIZONTAL : VERTICAL;	// So SetOrientation() sets it up
	m->m_nCollapsible = 1;
	m->m_nCollapsed = 0;
	m->m_abHidden[0] = m->m_abHidden[1] = false;
	m->m_nNextId = FIRST_SPLITTER_HANDLER;
	AddChild( m->m_pView1 );
	m->m_pSeparator = new os_priv::SplitterSeparator( Rect( 0, 0, 10, 10 ), "s", this );
	AddChild( m->m_pSeparator );
	AddChild( m->m_pView2 );
	SetOrientation( eOrientation );
}

Splitter::~Splitter()
{
	delete m;
}

/** Lay the views and the bar out for the splitter's size and the ratio */
void Splitter::AdjustLayout()
{
	const Rect r = GetBounds();
	float vSize;
	if( m->m_nCollapsed == 1 )
		vSize = 0.0f;
	else if( m->m_nCollapsed == 2 )
		vSize = m->Length( r ) - m->m_SeparatorWidth;
	else
		vSize = m->SizeFor( r, m->m_vSplitPos );
	m->Place( r, vSize );
}

void Splitter::SplitBy( float fValue )
{
	SplitTo( GetSplitPosition() + fValue );
}

void Splitter::SplitTo( float fValue )
{
	const Rect r = GetBounds();
	// A move brings a collapsed view back
	m->m_nCollapsed = 0;
	const float vMax = m->Length( r ) - m->m_SeparatorWidth - m->Limit2();
	const float vSize = std::max( m->Limit1(), std::min( vMax, floor( fValue + 0.5f ) ) );
	m->m_vSplitPos = m->RatioFor( r, vSize );
	m->Place( r, vSize );
	Flush();
}

void Splitter::SetOrientation( orientation eOrientation )
{
	if( eOrientation == m->m_eOrientation )
		return;
	m->m_eOrientation = eOrientation;
	if( eOrientation == HORIZONTAL )
	{
		m->m_pView1->SetResizeMask( CF_FOLLOW_LEFT | CF_FOLLOW_BOTTOM | CF_FOLLOW_TOP );
		m->m_pSeparator->SetOrientation( VERTICAL );
		m->m_pSeparator->SetResizeMask( CF_FOLLOW_LEFT | CF_FOLLOW_BOTTOM | CF_FOLLOW_TOP );
	}
	else
	{
		m->m_pView1->SetResizeMask( CF_FOLLOW_LEFT | CF_FOLLOW_RIGHT | CF_FOLLOW_TOP );
		m->m_pSeparator->SetOrientation( HORIZONTAL );
		m->m_pSeparator->SetResizeMask( CF_FOLLOW_LEFT | CF_FOLLOW_RIGHT | CF_FOLLOW_TOP );
	}
	m->m_pView2->SetResizeMask( CF_FOLLOW_ALL );
	AdjustLayout();
}

orientation Splitter::GetOrientation() const
{
	return m->m_eOrientation;
}

View* Splitter::SeparatorView() const
{
	return m->m_pSeparator;
}

float Splitter::GetSplitPosition() const
{
	if( m->m_abHidden[0] )
		return 0.0f;
	return m->Length( m->m_pView1->GetFrame() );
}

float Splitter::GetSeparatorWidth() const
{
	return m->m_SeparatorWidth;
}

void Splitter::SetSplitLimits( float fMinSize1, float fMinSize2 )
{
	m->m_vLimit1 = std::max( 0.0f, fMinSize1 );
	m->m_vLimit2 = std::max( 0.0f, fMinSize2 );
	AdjustLayout();
}

void Splitter::SetSeparatorWidth( float fWidth )
{
	m->m_SeparatorWidth = std::max( 1.0f, floor( fWidth ) );
	AdjustLayout();
}

void Splitter::SetCollapsible( int nView )
{
	m->m_nCollapsible = ( nView == 1 || nView == 2 ) ? nView : 0;
}

int Splitter::GetCollapsible() const
{
	return m->m_nCollapsible;
}

void Splitter::Collapse( int nView )
{
	if( ( nView != 1 && nView != 2 ) || m->m_nCollapsed == nView )
		return;
	// The ratio is kept for Restore()
	m->m_nCollapsed = nView;
	AdjustLayout();
	Flush();
}

void Splitter::Restore()
{
	if( m->m_nCollapsed == 0 )
		return;
	m->m_nCollapsed = 0;
	AdjustLayout();
	Flush();
}

int Splitter::GetCollapsed() const
{
	return m->m_nCollapsed;
}

void Splitter::ToggleCollapse()
{
	if( m->m_nCollapsed != 0 )
		Restore();
	else if( m->m_nCollapsible != 0 )
		Collapse( m->m_nCollapsible );
	else
		return;
	_UserMoved();
}

HandlerId Splitter::on_moved( MovedHandler fnHandler )
{
	if( !fnHandler )
		return 0;
	return m->m_cMovedHandlers.Add( fnHandler, m->m_nNextId++ );
}

bool Splitter::remove_handler( HandlerId nId )
{
	if( m->m_cMovedHandlers.Remove( nId ) )
		return true;
	return View::remove_handler( nId );
}

void Splitter::_UserMoved()
{
	SplitChanged();
	// A collapsed first view is at 0, a collapsed second at 1
	const float vRatio = m->m_nCollapsed == 1 ? 0.0f : ( m->m_nCollapsed == 2 ? 1.0f : m->m_vSplitPos );
	m->m_cMovedHandlers( vRatio );
}

/** Called after each change the user makes (a drag, a key, a double-click);
 *  the default does nothing */
void Splitter::SplitChanged()
{
}

void Splitter::FrameSized( const Point& cDelta )
{
	AdjustLayout();
	View::FrameSized( cDelta );
}

void Splitter::StartTracking( Point cPosition )
{
	m->m_OldPosition = cPosition;
}

// The bar is dragged to cNewPos, in the splitter's coordinates
void Splitter::_Track( const Point& cNewPos )
{
	{
		const float vDelta = m->Along( cNewPos ) - m->Along( m->m_OldPosition );
		if( vDelta != 0.0f )
		{
			const float vBefore = GetSplitPosition();
			const int nCollapsed = m->m_nCollapsed;
			SplitBy( vDelta );
			// Follow the bar, not the pointer, when a limit stops it
			Point cMoved = m->m_OldPosition;
			if( m->m_eOrientation == VERTICAL )
				cMoved.y += GetSplitPosition() - vBefore;
			else
				cMoved.x += GetSplitPosition() - vBefore;
			if( nCollapsed == 0 )
				m->m_OldPosition = cMoved;
			else
				m->m_OldPosition = cNewPos;
			if( GetSplitPosition() != vBefore || nCollapsed != 0 )
				_UserMoved();
		}
	}
}

// The drag is the bar's: it has the focus while dragged, so gets the moves
void Splitter::MouseMove( const Point& cNewPos, int nCode, uint32 nButtons, Message* pcData )
{
	View::MouseMove( cNewPos, nCode, nButtons, pcData );
}

void Splitter::MouseUp( const Point& cPosition, uint32 nButtons, Message* pcData )
{
	View::MouseUp( cPosition, nButtons, pcData );
}

Point Splitter::GetPreferredSize( bool bLargest ) const
{
	Point p1 = m->m_pView1->GetPreferredSize( bLargest );
	Point p2 = m->m_pView2->GetPreferredSize( bLargest );
	if( m->m_eOrientation == VERTICAL )
		return Point( std::max( p1.x, p2.x ), p1.y + p2.y + m->m_SeparatorWidth );
	else
		return Point( p1.x + p2.x + m->m_SeparatorWidth, std::max( p1.y, p2.y ) );
}

void Splitter::KeyDown( const char* pzString, const char* pzRawString, uint32 nQualifiers )
{
	switch( pzString[0] )
	{
	case VK_LEFT_ARROW:
	case VK_RIGHT_ARROW:
	case VK_UP_ARROW:
	case VK_DOWN_ARROW:
	case VK_HOME:
	case VK_END:
	case VK_PAGE_UP:
	case VK_PAGE_DOWN:
		if( nQualifiers & QUAL_ALT )
		{
			// Alt and a move key go to a view: the second if the
			// first has the focus, else the first
			View* v = m->m_pView1->HasFocus() ? m->m_pView2 : m->m_pView1;
			v->KeyDown( pzString, pzRawString, nQualifiers & ~QUAL_ALT );
			return;
		}
	default:
		break;
	}
	View::KeyDown( pzString, pzRawString, nQualifiers );
}

void Splitter::SetSplitRatio( float vRatio )
{
	m->m_vSplitPos = std::max( 0.0f, std::min( 1.0f, vRatio ) );
	m->m_nCollapsed = 0;
	AdjustLayout();
	Invalidate();
	Flush();
}

float Splitter::GetSplitRatio() const
{
	return m->m_vSplitPos;
}

void Splitter::__SS_reserved1__()
{
}

void Splitter::__SS_reserved2__()
{
}

void Splitter::__SS_reserved3__()
{
}

void Splitter::__SS_reserved4__()
{
}

void Splitter::__SS_reserved5__()
{
}
