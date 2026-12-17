/*  libos - os::StackView, pages shown one at a time
 *  Copyright (C) 2026 The Pyro team
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 */

#include <algorithm>
#include <vector>
#include <gui/stackview.h>
#include <gui/animate.h>
#include <graphics/controllook.h>

using namespace os;

static const HandlerId FIRST_STACK_HANDLER = 0x51000000;

class StackView::Private
{
public:
	Private()
	{
		m_nCurrent = -1;
		m_nLeaving = -1;
		m_nNextId = FIRST_STACK_HANDLER;
	}
	std::vector<View*> m_cPages;
	std::vector<bool> m_cHiddenByUs;
	int m_nCurrent;
	int m_nLeaving;			// The page sliding or fading out, or -1
	Animation m_cIn, m_cOut;
	CallbackList<int, int> m_cChanged;
	HandlerId m_nNextId;

	void SetShown( int nIndex, bool bShown )
	{
		if( bShown == !m_cHiddenByUs[nIndex] )
			return;
		m_cPages[nIndex]->Show( bShown );
		m_cHiddenByUs[nIndex] = !bShown;
	}
};

StackView::StackView( const Rect& cFrame, const String& cName, uint32 nResizeMask, uint32 nFlags )
	: View( cFrame, cName, nResizeMask, nFlags )
{
	m = new Private;
}

StackView::~StackView()
{
	m->m_cIn.cancel();
	m->m_cOut.cancel();
	delete m;
}

int StackView::AddPage( View* pcPage )
{
	m->m_cPages.push_back( pcPage );
	m->m_cHiddenByUs.push_back( false );
	pcPage->SetResizeMask( CF_FOLLOW_ALL );
	pcPage->SetFrame( GetBounds() );
	AddChild( pcPage );
	const int nIndex = int( m->m_cPages.size() ) - 1;
	if( m->m_nCurrent < 0 )
	{
		m->m_nCurrent = nIndex;
		m->m_cChanged( -1, nIndex );
	}
	else
		m->SetShown( nIndex, false );
	return nIndex;
}

View* StackView::RemovePage( int nIndex )
{
	if( nIndex < 0 || nIndex >= int( m->m_cPages.size() ) )
		return NULL;
	_FinishTransition();
	View* pcPage = m->m_cPages[nIndex];
	m->SetShown( nIndex, true );
	RemoveChild( pcPage );
	m->m_cPages.erase( m->m_cPages.begin() + nIndex );
	m->m_cHiddenByUs.erase( m->m_cHiddenByUs.begin() + nIndex );
	if( m->m_nCurrent == nIndex )
	{
		m->m_nCurrent = m->m_cPages.empty() ? -1 : std::min( nIndex, int( m->m_cPages.size() ) - 1 );
		if( m->m_nCurrent >= 0 )
			m->SetShown( m->m_nCurrent, true );
	}
	else if( m->m_nCurrent > nIndex )
		m->m_nCurrent--;
	return pcPage;
}

int StackView::GetPageCount() const
{
	return int( m->m_cPages.size() );
}

View* StackView::GetPage( int nIndex ) const
{
	if( nIndex < 0 || nIndex >= int( m->m_cPages.size() ) )
		return NULL;
	return m->m_cPages[nIndex];
}

int StackView::IndexOf( const View* pcPage ) const
{
	for( size_t i = 0; i < m->m_cPages.size(); ++i )
		if( m->m_cPages[i] == pcPage )
			return int( i );
	return -1;
}

// Any page still moving goes to where it ends
void StackView::_FinishTransition()
{
	m->m_cIn.finish();
	m->m_cOut.finish();
}

void StackView::ShowPage( int nIndex, Transition eTransition, int nDirection )
{
	if( nIndex < 0 || nIndex >= int( m->m_cPages.size() ) || nIndex == m->m_nCurrent )
		return;
	_FinishTransition();
	const int nOld = m->m_nCurrent;
	m->m_nCurrent = nIndex;
	View* pcNew = m->m_cPages[nIndex];
	pcNew->SetFrame( GetBounds() );
	m->SetShown( nIndex, true );

	if( nOld < 0 || eTransition == TRANSITION_NONE || GetWindow() == NULL )
	{
		if( nOld >= 0 )
			m->SetShown( nOld, false );
	}
	else if( eTransition == TRANSITION_SLIDE )
	{
		// The new page in from one side as the old goes out the other
		View* pcOld = m->m_cPages[nOld];
		m->m_nLeaving = nOld;
		const Rect cBounds = GetBounds();
		m->m_cIn = animate( pcNew ).slide_in( nDirection >= 0 ? from::right : from::left, cBounds.Width() + 1.0f );
		m->m_cOut = animate( pcOld ).slide_out( nDirection >= 0 ? to::left : to::right, cBounds.Width() + 1.0f )
			.then( [this, nOld, pcOld, cBounds]() {
				if( nOld < int( m->m_cPages.size() ) && m->m_cPages[nOld] == pcOld && m->m_nCurrent != nOld )
					m->SetShown( nOld, false );
				pcOld->SetFrame( cBounds );
				m->m_nLeaving = -1;
			} );
	}
	else
	{
		// Out at once, the new one fading in
		m->SetShown( nOld, false );
		m->m_cIn = animate( pcNew ).fade_in();
	}
	Invalidate();
	Flush();
	m->m_cChanged( nOld, nIndex );
}

int StackView::GetCurrentPage() const
{
	return m->m_nCurrent;
}

View* StackView::GetCurrentView() const
{
	return GetPage( m->m_nCurrent );
}

HandlerId StackView::on_page_changed( std::function<void( int nFrom, int nTo )> fnHandler )
{
	return m->m_cChanged.Add( fnHandler, fnHandler ? m->m_nNextId++ : 0 );
}

bool StackView::remove_handler( HandlerId nId )
{
	return m->m_cChanged.Remove( nId ) || View::remove_handler( nId );
}

Point StackView::GetPreferredSize( bool bLargest ) const
{
	if( bLargest )
		return Point( COORD_MAX, COORD_MAX );
	Point cSize( 0.0f, 0.0f );
	for( size_t i = 0; i < m->m_cPages.size(); ++i )
	{
		Point c = m->m_cPages[i]->GetPreferredSize( false );
		cSize.x = std::max( cSize.x, c.x );
		cSize.y = std::max( cSize.y, c.y );
	}
	return cSize;
}

void StackView::FrameSized( const Point& cDelta )
{
	_FinishTransition();
	View::FrameSized( cDelta );
}

void StackView::Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics )
{
	graphics::ControlLook::Get()->DrawBackground( cGraphics, this, cUpdateRect, 0 );
}
