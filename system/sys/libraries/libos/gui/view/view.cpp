/*  libsyllable.so - the highlevel API library for Syllable
 *  Copyright (C) 1999 - 2001 Kurt Skauen
 *  Copyright (C) 2003 The Syllable Team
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
#include <cmath>
#include <string.h>
#include <stdio.h>
#include <atheos/types.h>

#include <gui/window.h>
#include <gui/view.h>
#include <gui/scrollbar.h>
#include <util/application.h>
#include <util/message.h>
#include <util/string.h>
#include <atheos/time.h>
#include <gui/stringview.h>
#include <gui/font.h>
#include <gui/bitmap.h>
#include <gui/tooltip.h>
#include <appserver/protocol.h>
#include <util/appserverconfig.h>
#include <macros.h>
#include <util/locker.h>

#include <map>
#include <memory>
#include <gui/animate.h>
#include <string>

using namespace os;
#include "view_private.h"


int View::s_nNextTabOrder = 0;


/**
 * View constructor
 *  \param	cFrame The frame rectangle in the parents coordinate system.
 *  \param	pzTitle The logical name of the view. This parameter is newer
 *	   	rendered anywhere, but is passed to the Handler::Handler()
 *		constructor to identify the view.
 *  \param	nResizeMask Flags defining how the views frame rectangle is
 *		affected if the parent view is resized.
 *  \param	nFlags Various flags to control the views behavour.
 *
 *  \sa AttachedToWindow(), AllAttached(), os::view_flags, os::view_resize_flags, Handler::Handler()
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

View::View( const Rect & cFrame, const String & cTitle, uint32 nResizeMask, uint32 nFlags ):Handler( cTitle )	//, m_cFrame( cFrame ), m_cTitle( cTitle ), m_nResizeMask( nResizeMask ), m_nFlags( nFlags )
{
	m = new Private;

	m->m_nNextHandlerId = 1;
	m->m_pbAlive = std::make_shared<bool>( true );


	// A frame of negative size, like the empty Rect() ((999999,999999) to
	// (-999999,-999999)) given to a view that a layout places later, starts
	// as an empty frame: its size of minus two million pixels would reach
	// the children as a resize of two million when the real frame comes
	m->m_cFrame = cFrame;
	if( !( m->m_cFrame.right >= m->m_cFrame.left - 1.0f ) )
	{
		if( !std::isfinite( m->m_cFrame.left ) || m->m_cFrame.left >= 999999.0f )
			m->m_cFrame.left = 0.0f;
		m->m_cFrame.right = m->m_cFrame.left - 1.0f;
	}
	if( !( m->m_cFrame.bottom >= m->m_cFrame.top - 1.0f ) )
	{
		if( !std::isfinite( m->m_cFrame.top ) || m->m_cFrame.top >= 999999.0f )
			m->m_cFrame.top = 0.0f;
		m->m_cFrame.bottom = m->m_cFrame.top - 1.0f;
	}
	m->m_cTitle = cTitle;
	m->m_nResizeMask = nResizeMask;
	m->m_nFlags = nFlags;

	m->m_pcParent = NULL;

	m->m_pcTopChild = NULL;
	m->m_pcBottomChild = NULL;

	m->m_pcLowerSibling = NULL;
	m->m_pcHigherSibling = NULL;

	m->m_pcFont = NULL;
	m->m_pcStyle = NULL;
	m->m_hViewHandle = -1;
	m->m_nBeginPaintCount = 0;

	m->m_sFgColor.red = 255;
	m->m_sFgColor.green = 255;
	m->m_sFgColor.blue = 255;

	m->m_nMouseMode = MOUSE_OUTSIDE;
	m->m_nMouseMoveRun = 0;
	m->m_nHideCount = 0;
	m->m_nOwnHides = 0;
	m->m_pcLayout = NULL;
	m->m_cExplicitMin = m->m_cExplicitMax = m->m_cExplicitPreferred = Point( SIZE_UNSET, SIZE_UNSET );
	m->m_bExplicitAlignment = false;
	m->m_bLayoutValid = false;
	m->m_bInLayout = false;

	m->m_pcHScrollBar = NULL;
	m->m_pcVScrollBar = NULL;
	m->m_eToolTipPlacement = TIP_AT_POINTER;
	m->m_eToolTipStyle = TIP_STYLE_PLAIN;
	m->m_nToolTipTimer = -1;

	m->m_nTabOrder = -1;
	m->m_sBgColor = get_default_color( COL_NORMAL );
	m->m_sEraseColor = get_default_color( COL_NORMAL );

	try
	{
		Font *pcFont = new Font( DEFAULT_FONT_REGULAR );

		SetFont( pcFont );
		pcFont->Release();
	} catch( ... )
	{
		dbprintf( "Error : View::View() unable to create font\n" );
	}

	Flush();
}

/** View destructor
 * \par Description:
 *	The destructor will release all resources used by the view
 *	itseld, and then recursively delete all child views.
 * \par
 *	To prevent a children to be deleted you must unlink it with
 *	View::RemoveChild() before deleting it's parent.
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

View::~View()
{
	View *pcChild;

	*m->m_pbAlive = false;	// a _Deliver*() running a handler that deleted us stops here
	// Out of the layout we are in; our own goes (its items, not the children)
	_LeaveParentLayout();
	{
		Layout* pcLayout = m->m_pcLayout;
		m->m_pcLayout = NULL;
		delete pcLayout;
	}
	os_priv::animations_view_gone( this );	// nothing animates a view that's gone

	if( m->m_pcVScrollBar != NULL )
	{
		m->m_pcVScrollBar->SetScrollTarget( NULL );
	}
	if( m->m_pcHScrollBar != NULL )
	{
		m->m_pcHScrollBar->SetScrollTarget( NULL );
	}

	Window *pcWnd = GetWindow();

	if( pcWnd != NULL )
	{
		pcWnd->_ViewDeleted( this );
	}
	_CancelToolTip();

	while( ( pcChild = m->m_pcTopChild ) /*  GetChildAt( 0 ) */  )
	{
		RemoveChild( pcChild );
		delete pcChild;
	}

	if( m->m_pcParent != NULL )
	{
		m->m_pcParent->RemoveChild( this );
	}
	_ReleaseFont();
	delete m->m_pcStyle;
	delete m;
}

/** Get the keybord manouvering order.
 * \par Description:
 *	This member is called by the system to decide which view to select next
 *	when the <TAB> key is pressed. The focus is given to the next view with
 *	higher or equal tab-order as the current. You can overload this member
 *	to decide the order whenever it is called, or rely on the default
 *	implementation that will return whatever was set by SetTabOrder().
 *	A negative return value means that the view should not be skipped when
 *	searching for the next view to activate.
 *
 * \return The views sorting order for keyboard manouvering.
 * \sa SetTabOrder()
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

int View::GetTabOrder() const
{
	return ( m->m_nTabOrder );
}

/** Set the keyboard manouvering sorting order.
 * \par Description:
 *	Set the value that will be returned by GetTabOrder().
 * \param nOrder - The sorting order.
 * \sa GetTabOrder()
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

void View::SetTabOrder( int nOrder )
{
	if( nOrder == NO_TAB_ORDER )
	{
		m->m_nTabOrder = NO_TAB_ORDER;
		return;
	}
	if( nOrder == NEXT_TAB_ORDER )
	{
		nOrder = s_nNextTabOrder;
	}

	m->m_nTabOrder = nOrder;
	s_nNextTabOrder = std::max( nOrder, s_nNextTabOrder ) + 1;
}


const ShortcutKey& View::GetShortcut() const
{
	return ( m->m_cKey );
}

/** Set keyboard shortcut.
 * \par Description:
 *	Sets a shortcut that activates the View. The exact behaviour of shortcuts
 * is defined in the various subclasses. For a Button, for instance, pressing
 * the associated key will "push" the button, releasing the associated key will
 * "release" the button and send the associated message. Pressing any other key
 * while the shortcut key is still held, will cancel the operation. Please note
 * that most widgets (including Button) will automatically extract keyboard
 * shortcuts from their labels.
 * \param cShortcut - key combination to activate View.
 * \sa Control::SetLabel(), GetShortcut(), SetShortcutFromLabel(), ShortcutKey
 * \author Henrik Isaksson (henrik@isaksson.tk)
 *****************************************************************************/
void View::SetShortcut( const ShortcutKey& cShortcut )
{
	if( m->m_cKey.IsValid() && GetWindow() ) {
		GetWindow()->RemoveShortcut( m->m_cKey );
	}
	m->m_cKey = cShortcut;
	if( m->m_cKey.IsValid() && GetWindow() ) {
		GetWindow()->AddShortcut( m->m_cKey, this );
	}
}

/** Set keyboard shortcut from Label.
 * \par Description:
 *	Like SetShortcut(), but the key is extracted from a text label. The
 * character following the first unescaped underscore character (_) is used.
 * \param cLabel - text string containing shortcut.
 * \sa GetShortcut(), SetShortcutFromLabel(), ShortcutKey
 * \author Henrik Isaksson (henrik@isaksson.tk)
 *****************************************************************************/
void View::SetShortcutFromLabel( const String& cLabel )
{
	if( m->m_cKey.IsValid() && GetWindow() ) {
		GetWindow()->RemoveShortcut( m->m_cKey );
	}
	m->m_cKey.SetFromLabel( cLabel );
	if( m->m_cKey.IsValid() && GetWindow() ) {
		GetWindow()->AddShortcut( m->m_cKey, this );
	}
}

/** \internal
 *****************************************************************************/

void View::_LinkChild( View * pcChild, bool bTopmost )
{
	if( NULL == pcChild->m->m_pcParent )
	{
		pcChild->m->m_pcParent = this;
		if( NULL == m->m_pcBottomChild && NULL == m->m_pcTopChild )
		{
			m->m_pcBottomChild = pcChild;
			m->m_pcTopChild = pcChild;
			pcChild->m->m_pcLowerSibling = NULL;
			pcChild->m->m_pcHigherSibling = NULL;
		}
		else
		{
			if( bTopmost )
			{
				if( NULL != m->m_pcTopChild )
				{
					m->m_pcTopChild->m->m_pcHigherSibling = pcChild;
				}

				pcChild->m->m_pcLowerSibling = m->m_pcTopChild;
				m->m_pcTopChild = pcChild;
				pcChild->m->m_pcHigherSibling = NULL;
			}
			else
			{
				if( NULL != m->m_pcBottomChild )
				{
					m->m_pcBottomChild->m->m_pcLowerSibling = pcChild;
				}
				pcChild->m->m_pcHigherSibling = m->m_pcBottomChild;
				m->m_pcBottomChild = pcChild;
				pcChild->m->m_pcLowerSibling = NULL;
			}
		}
	}
	else
	{
		dbprintf( "ERROR : Attempt to add an view already belonging to a window\n" );
	}
}

/** \internal
 *****************************************************************************/

void View::_UnlinkChild( View * pcChild )
{
	if( pcChild->m->m_pcParent == this )
	{
		pcChild->m->m_pcParent = NULL;

		if( pcChild == m->m_pcTopChild )
		{
			m->m_pcTopChild = pcChild->m->m_pcLowerSibling;
		}
		if( pcChild == m->m_pcBottomChild )
		{
			m->m_pcBottomChild = pcChild->m->m_pcHigherSibling;
		}

		if( NULL != pcChild->m->m_pcLowerSibling )
		{
			pcChild->m->m_pcLowerSibling->m->m_pcHigherSibling = pcChild->m->m_pcHigherSibling;
		}

		if( NULL != pcChild->m->m_pcHigherSibling )
		{
			pcChild->m->m_pcHigherSibling->m->m_pcLowerSibling = pcChild->m->m_pcLowerSibling;
		}

		pcChild->m->m_pcLowerSibling = NULL;
		pcChild->m->m_pcHigherSibling = NULL;
	}
	else
	{
		dbprintf( "ERROR : Attempt to remove a view (%s) not belonging to this window\n", pcChild->GetName().c_str() );
	}
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void View::SetFlags( uint32 nFlags )
{
	m->m_nFlags = nFlags;
	Window *pcWindow = GetWindow();

	if( pcWindow != NULL )
	{
		GRndSetFlags_s *psCmd = static_cast < GRndSetFlags_s * >( pcWindow->_AllocRenderCmd( DRC_SET_FLAGS, this, sizeof( GRndSetFlags_s ) ) );

		if( psCmd != NULL )
		{
			psCmd->nFlags = m->m_nFlags;
		}
		pcWindow->_PutRenderCmd();
	}
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

uint32 View::GetFlags( uint32 nMask ) const
{
	return ( m->m_nFlags & nMask );
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void View::SetResizeMask( uint32 nFlags )
{
	m->m_nResizeMask = nFlags;
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

uint32 View::GetResizeMask() const
{
	return ( m->m_nResizeMask );
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

Point View::GetPreferredSize( bool bLargest ) const
{
	// With a layout (SetLayout()), what its items need
	if( m->m_pcLayout != NULL )
		return bLargest ? m->m_pcLayout->GetLayoutMaxSize() : m->m_pcLayout->GetLayoutPreferredSize();
	if( bLargest ) {
		return Point( COORD_MAX, COORD_MAX );
	} else {
		return Point( 10.0f, 10.0f );
	}
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

View *View::GetParent( void ) const
{
	return ( m->m_pcParent );
}

/** \internal
 *****************************************************************************/

void View::_Attached( Window * pcWindow, View * pcParent, int hHandle, int nHideCount )
{
	m->m_nHideCount += nHideCount;
	if( pcParent == NULL )
		m->m_nOwnHides += nHideCount;	// A window's top view starts hidden: Window::Show() undoes that
	if( pcWindow != NULL )
	{
		pcWindow->Flush();
		pcWindow->AddHandler( this );

		if( hHandle != -1 )
		{
			m->m_hViewHandle = hHandle;
		}
		else
		{
			Message cReq( WR_CREATE_VIEW );

			cReq.AddInt32( "top_view", pcWindow->_GetTopView()->m->m_hViewHandle );
			cReq.AddInt32( "flags", m->m_nFlags );
			cReq.AddPointer( "user_object", this );
			cReq.AddString( "name", GetName().c_str(  ) );
			cReq.AddRect( "frame", GetFrame() );
			cReq.AddInt32( "parent_view", ( pcParent ) ? pcParent->m->m_hViewHandle : -1 );
			cReq.AddColor32( "fg_color", m->m_sFgColor );
			cReq.AddColor32( "bg_color", m->m_sBgColor );
			cReq.AddColor32( "er_color", m->m_sEraseColor );
			cReq.AddInt32( "hide_count", ( hHandle == -1 ) ? m->m_nHideCount : 0 );
			cReq.AddPoint( "scroll_offset", m->m_cScrollOffset );

			Message cReply;

			Messenger( pcWindow->_GetAppserverPort() ).SendMessage( &cReq, &cReply );

			cReply.FindInt( "handle", &m->m_hViewHandle );
		}
		SetNextHandler( pcParent );

		Font *pcFont;

		if( NULL != m->m_pcFont )
		{
			GRndSetFont_s *psCmd = static_cast < GRndSetFont_s * >( pcWindow->_AllocRenderCmd( DRC_SET_FONT, this, sizeof( GRndSetFont_s ) ) );

			if( psCmd != NULL )
			{
				psCmd->hFontID = m->m_pcFont->GetFontID();
			}
			pcWindow->_PutRenderCmd();
		}
		else
		{
			pcFont = new Font();
			pcFont->SetFamilyAndStyle( SYS_FONT_FAMILY, SYS_FONT_PLAIN );
			pcFont->SetProperties( 8.0f, 0.0f, 0.0f );
			SetFont( pcFont );
			pcFont->Release();
		}

		Flush();
		AttachedToWindow();
	}
	View *pcChild;

	for( pcChild = m->m_pcBottomChild; NULL != pcChild; pcChild = pcChild->m->m_pcHigherSibling )
	{
		pcChild->_Attached( pcWindow, this, -1, nHideCount );
	}
	if( pcWindow != NULL )
	{
		AllAttached();
	}
}

/** \internal
 *****************************************************************************/

void View::_Detached( bool bFirst, int nHideCount )
{
	View *pcChild;

	m->m_nHideCount -= nHideCount;

	Window *pcWindow = GetWindow();

	if( pcWindow != NULL )
	{
		os_priv::animations_view_gone( this );	// its window's clock is no longer its own
		DetachedFromWindow();
	}

	for( int i = 0; ( pcChild = GetChildAt( i ) ); ++i )
	{
		pcChild->_Detached( false, nHideCount );
	}

	if( pcWindow != NULL )
	{
		AllDetached();
	}

	if( pcWindow != NULL && m->m_hViewHandle != -1 )
	{
		pcWindow->Flush();
		pcWindow->_DeleteViewFromServer( this );
		m->m_hViewHandle = -1;
		if( pcWindow->RemoveHandler( this ) == false )
		{
			dbprintf( "View::_Detached() failed to remove view from Looper\n" );
		}
		pcWindow->_ViewDeleted( this );
	}

	if( bFirst )
	{
		m->m_pcParent = NULL;
	}
}

/** \internal
 *****************************************************************************/

void View::_WindowActivated( bool bIsActive )
{
	Window *pcWnd = GetWindow();
	View *pcChild;

	if( pcWnd != NULL ) {
		WindowActivated( bIsActive );
		if( pcWnd->GetFocusChild() == this )
		{
			_DeliverFocusChanged( bIsActive );
		}
	
		for( pcChild = m->m_pcBottomChild; NULL != pcChild; pcChild = pcChild->m->m_pcHigherSibling )
		{
			pcChild->_WindowActivated( bIsActive );
		}
	}
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void View::RemoveChild( View * pcChild )
{
	Window *pcWindow = GetWindow();

	pcChild->_LeaveParentLayout();

	_UnlinkChild( pcChild );

	if( NULL != pcWindow && -1 != m->m_hViewHandle )
	{
		pcChild->_Detached( true, m->m_nHideCount );
		pcWindow->Sync();
	}
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void View::RemoveThis( void )
{
	if( m->m_pcParent != NULL )
	{
		m->m_pcParent->RemoveChild( this );
	}
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void View::AddChild( View * pcChild, bool bAssignTabOrder )
{
	_LinkChild( pcChild, true );

	if( bAssignTabOrder )
	{
		pcChild->SetTabOrder( NEXT_TAB_ORDER );
	}

	pcChild->_Attached( GetWindow(), this, -1, m->m_nHideCount );
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

View *View::GetChildAt( const Point & cPos ) const
{
	View *pcChild;

	for( pcChild = m->m_pcTopChild; NULL != pcChild; pcChild = pcChild->m->m_pcLowerSibling )
	{
		if( pcChild->m->m_nHideCount > 0 )
		{
			continue;
		}
		if( !( ( cPos.x < pcChild->m->m_cFrame.left ) || ( cPos.x > pcChild->m->m_cFrame.right ) || ( cPos.y < pcChild->m->m_cFrame.top ) || ( cPos.y > pcChild->m->m_cFrame.bottom ) ) )
		{
			return ( pcChild );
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

View *View::GetChildAt( int nIndex ) const
{
	View *pcChild;

	if( nIndex >= 0 )
	{
		for( pcChild = m->m_pcTopChild; NULL != pcChild; pcChild = pcChild->m->m_pcLowerSibling )
		{
			if( 0 == nIndex )
			{
				return ( pcChild );
			}
			nIndex--;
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

ScrollBar *View::GetVScrollBar( void ) const
{
	return ( m->m_pcVScrollBar );
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

ScrollBar *View::GetHScrollBar( void ) const
{
	return ( m->m_pcHScrollBar );
}

/** \internal
 *****************************************************************************/

void View::_IncHideCount( bool bVisible )
{
	if( bVisible )
	{
		m->m_nHideCount--;
	}
	else
	{
		m->m_nHideCount++;
	}
	
	Window *pcWindow = GetWindow();
	if( pcWindow != NULL )
	{
		GRndShowView_s *psCmd;

		psCmd = ( GRndShowView_s * ) pcWindow->_AllocRenderCmd( DRC_SHOW_VIEW, this, sizeof( GRndShowView_s ) );

		if( psCmd != NULL )
		{
			psCmd->bVisible = bVisible;
		}
		pcWindow->_PutRenderCmd();
	}
	for( View * pcChild = m->m_pcBottomChild; pcChild != NULL; pcChild = pcChild->m->m_pcHigherSibling )
	{
		pcChild->_IncHideCount( bVisible );
	}
}

/** Show/hide a view and all it's children.
 * \par Description:
 *	Calling show with bVisible == false on a view have the same effect as
 *	unlinking it from it's parent, except that the view will remember it's
 *	entire state like the font, colors, position, depth, etc etc. A subsequent
 *	call to Show() with bVisible == true will restore the view compleatly.
 * \par
 *	Calls to Show() can be nested. If it is called twice with bVisible == false
 *	it must be called twice with bVisible == true before the view is made
 *	visible. It is safe to call Show(false) on a view before it is attached to a
 *	window. The view will then remember it's state and will not be visible
 *	when attached to a window later on.
 * \par
 *	A hidden view will not receive paint messages or input events from keybord
 *	or mouse. It will still receive messages targeted directly at the view.
 * \par
 *	Show(true) on a view that has not been hidden with Show(false) does
 *	nothing: it can not undo a hide inherited from a hidden parent, and
 *	it does not make a later Show(false) a no-op.
 * \param bVisible - A boolean telling if the view should be hidden or viewed.
 * \sa IsVisible(), Window::Show()
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

void View::Show( bool bVisible )
{
	if( bVisible )
	{
		if( m->m_nOwnHides == 0 )
			return;		// Not hidden by us: nothing to undo
		m->m_nOwnHides--;
		m->m_nHideCount--;
	}
	else
	{
		m->m_nOwnHides++;
		m->m_nHideCount++;
	}
	
	Window *pcWindow = GetWindow();

	if( pcWindow != NULL )
	{
		GRndShowView_s *psCmd;

		psCmd = ( GRndShowView_s * ) pcWindow->_AllocRenderCmd( DRC_SHOW_VIEW, this, sizeof( GRndShowView_s ) );
		if( psCmd != NULL )
		{
			psCmd->bVisible = bVisible;
		}
		pcWindow->_PutRenderCmd();
	}
	for( View * pcChild = m->m_pcBottomChild; pcChild != NULL; pcChild = pcChild->m->m_pcHigherSibling )
	{
		pcChild->_IncHideCount( bVisible );
	}
	// A hidden view takes no space in its parent's layout
	if( m->m_pcParent != NULL && m->m_pcParent->m->m_pcLayout != NULL && m->m_pcParent->m->m_pcLayout->FindView( this ) != NULL )
		m->m_pcParent->InvalidateLayout();
	Flush();
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

bool View::IsVisible() const
{
	return ( m->m_nHideCount == 0 );
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void View::MakeFocus( bool bFocus )
{
	Window *pcWindow = GetWindow();

	if( pcWindow != NULL )
	{
		if( false == bFocus )
		{
			if( pcWindow->GetFocusChild() == this )
			{
				pcWindow->SetFocusChild( NULL );
			}
		}
		else
		{
			pcWindow->SetFocusChild( this );
		}
	}
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

bool View::HasFocus( void ) const
{
	Window *pcWindow = GetWindow();

	if( NULL != pcWindow )
	{
		if( pcWindow->IsActive() == false )
		{
			return ( false );
		}
		View *pcFocus = pcWindow->GetFocusChild();

		return ( pcFocus == this );
	}
	else
	{
		return ( false );
	}
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

int View::ToggleDepth( void )
{
	Window *pcWindow = GetWindow();

	if( NULL != pcWindow )
	{
		Message cReq( WR_TOGGLE_VIEW_DEPTH );

		cReq.AddInt32( "top_view", pcWindow->_GetTopView()->m->m_hViewHandle );
		cReq.AddInt32( "view", m->m_hViewHandle );

		Message cReply;

		if( Messenger( pcWindow->_GetAppserverPort() ).SendMessage( &cReq, &cReply ) < 0 )
		{
			dbprintf( "Error: Window::ToggleDepth() failed to send WR_TOGGLE_VIEW_DEPTH request to the server\n" );
		}
	}

	if( NULL != m->m_pcParent )
	{
		if( m->m_pcParent->m->m_pcTopChild != this )
		{
			m->m_pcParent->_UnlinkChild( this );
			m->m_pcParent->_LinkChild( this, true );
		}
		else
		{
			m->m_pcParent->_UnlinkChild( this );
			m->m_pcParent->_LinkChild( this, false );
		}
	}
	return ( false );
}


/** Define a non-square shape for the view.
 * \par Description:
 *	Define a non-square shape for the view.
 * \par
 *	Normally a view's shape is defined by a simple rectangle but it is
 *	possible to define views with complex shapes and even with holes by
 *	restricting the shape using a clipping region. A clipping region
 *	(os::Region) is basically a list of non-overlapping visible rectangles.
 *	When adding a shape-defining clipping region to a view all areas not
 *	covered by a rectangle in the region will be transparent.
 * \par
 *	Note that defining complex shapes with many rectangles can quickly
 *	become expensive, espesially if multiple complexly shaped views
 *	are siblings.
 * \bug
 *	The region is sendt using the fixed size buffer which can only hold
 *	about 680 rectangles. Trying to set a region with to many rectangles
 *	will cause this member to silently fail. This limit will be removed
 *	in a later version.
 * \param cReg
 *	The region defining the new shape of the view. The rectangles in the
 *	region should be in the views own coordinate system.
 * \since 0.3.7
 * \sa ClearShapeRegion(), os::Window::SetShapeRegion()
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

void View::SetShapeRegion( const Region & cReg )
{
	int nCount = cReg.GetClipCount();
	int nPkgSize = sizeof( GRndRegion_s ) + sizeof( IRect ) * nCount;

	Window *pcWindow = GetWindow();

	if( pcWindow == NULL )
	{
		return;
	}
	GRndRegion_s *psCmd = static_cast < GRndRegion_s * >( pcWindow->_AllocRenderCmd( DRC_SET_SHAPE_REGION, this, nPkgSize ) );

	if( psCmd == NULL )
	{
		pcWindow->_PutRenderCmd();
		return;
	}
	psCmd->m_nClipCount = nCount;
	IRect *pasRects = reinterpret_cast < IRect * >( psCmd + 1 );
	ClipRect *pcClip = cReg.m_cRects.m_pcFirst;

	for( int i = 0; i < nCount; ++i )
	{
		pasRects[i] = pcClip->m_cBounds;
		pcClip = pcClip->m_pcNext;
	}
	pcWindow->_PutRenderCmd();
	Flush();
}

/** Remove any previously assigned shape region.
 * \par Description:
 *	Restore the view to it's normal rectangular shape as defined by
 *	it's frame rectangle.
 * \note
 *	Clearing the shape rectangle will automatically flush the render
 *	queue.
 * \sa SetShapeRegion(), os::Window::ClearShapeRegion()
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

void View::ClearShapeRegion()
{
	Window *pcWindow = GetWindow();

	if( pcWindow == NULL )
	{
		return;
	}
	GRndRegion_s *psCmd = static_cast < GRndRegion_s * >( pcWindow->_AllocRenderCmd( DRC_SET_SHAPE_REGION, this, sizeof( GRndRegion_s ) ) );

	if( psCmd == NULL )
	{
		pcWindow->_PutRenderCmd();
		return;
	}
	psCmd->m_nClipCount = -1;
	pcWindow->_PutRenderCmd();
	Flush();
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

String View::GetTitle() const
{
	return ( m->m_cTitle );
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void View::AttachedToWindow()
{
	if( m->m_cKey.IsValid() ) {
		GetWindow()->AddShortcut( m->m_cKey, this );
	}
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void View::AllAttached()
{
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void View::DetachedFromWindow()
{
	if( m->m_cKey.IsValid() ) {
		GetWindow()->RemoveShortcut( m->m_cKey );
	}
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void View::AllDetached()
{
}

/** Hook called when the view gain or loose focus.
 * \par Description:
 *	This is a callback member that can be overloaded by derived classes to
 *	learn when the view is activated and when it is deactivated. The
 *	bIsActive parameter tell whether the focus was lost or gained.
 * \par
 *	The view has focus when it is the active view in the active window.
 * \par Note:
 *	This is a hook function that is called by the system to notify about
 *	an event. You should never call this member yourself.
 *
 *	The window is locked when this member is called.
 * \param bIsActive - true if the view gain and false if it loose focus.
 * \sa MakeFocus(), WindowActivated()
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/


void View::Activated( bool bIsActive )
{
}

/** Hook called when the window hosting this view gain or loose focus.
 * \par Description:
 *	This is a callback member that can be overloaded by derived classes to
 *	learn when the window that this view is hosted by is activated and when
 *	it is deactivated. The bIsActive parameter tell whether the focus was
 *	lost or gained. This member is called whenever the window changes focus
 *	independent of whether the view is active or not.
 *	
 * \par Note:
 *	This is a hook function that is called by the system to notify about
 *	an event. You should never call this member yourself.
 *
 *	The window is locked when this member is called.
 * \param bIsActive - true if the window gain and false if it loose focus.
 * \sa MakeFocus(), Activated()
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

void View::WindowActivated( bool bIsActive )
{
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------


/** \internal
 *****************************************************************************/

int View::_GetHandle() const
{
	return ( m->m_hViewHandle );
}

/** \internal
 *****************************************************************************/

void View::_SetHScrollBar( ScrollBar * pcScrollBar )
{
	m->m_pcHScrollBar = pcScrollBar;
}

/** \internal
 *****************************************************************************/

void View::_SetVScrollBar( ScrollBar * pcScrollBar )
{
	m->m_pcVScrollBar = pcScrollBar;
}

void View::__VW_reserved2__()
{
}
void View::__VW_reserved3__()
{
}


