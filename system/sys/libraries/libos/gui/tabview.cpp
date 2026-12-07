/*  libsyllable.so - the highlevel API library for Syllable
 *  Copyright (C) 1999 - 2001 Kurt Skauen
 *  Copyright (C) 2003 - 2004 The Syllable Team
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
#include <stdio.h>
#include <gui/tabview.h>
#include <gui/stringview.h>
#include <gui/window.h>
#include <util/message.h>
#include <graphics/controllook.h>
#include <graphics/graphics.h>

using namespace os;

// The strip's padding around the tabs, the space between the strip and the
// page, and the page's padding around the current view
static const float STRIP_PADDING = 3.0f;
static const float PAGE_GAP = 6.0f;
static const float PAGE_PADDING = 6.0f;
// A header's padding beside its contents, and its narrowest
static const float HEADER_PADDING = 14.0f;
static const float HEADER_MIN_WIDTH = 56.0f;
// How far one wheel step scrolls the strip
static const float WHEEL_STEP = 40.0f;

// Handler ids for on_selection_changed(), above View's own
static const HandlerId FIRST_TABVIEW_HANDLER = 0x50000000;

//----------------------------------------------------------------------------
// TabView::Private
//----------------------------------------------------------------------------

class TabView::Private
{
public:
	Private()
	{
		m_nSelectedTab = 0;
		m_vScrollOffset = 0.0f;
		m_bDragging = false;
		m_bDragged = false;
		m_pcClip = NULL;
		m_pcStrip = NULL;
		m_nNextId = FIRST_TABVIEW_HANDLER;
	}

	float BarHeight( View* pcView ) const
	{
		return graphics::ControlLook::Get()->GetTabBarHeight( pcView );
	}

	Rect BarFrame( View* pcView ) const
	{
		Rect cBounds = pcView->GetNormalizedBounds();
		cBounds.Floor();
		return Rect( cBounds.left, cBounds.top, cBounds.right, cBounds.top + BarHeight( pcView ) - 1.0f );
	}

	Rect PageFrame( View* pcView ) const
	{
		Rect cBounds = pcView->GetNormalizedBounds();
		cBounds.Floor();
		cBounds.top += BarHeight( pcView ) + PAGE_GAP;
		return cBounds;
	}

	Rect ClientFrame( View* pcView ) const
	{
		Rect cClient = PageFrame( pcView );
		cClient.Resize( PAGE_PADDING, PAGE_PADDING, -PAGE_PADDING, -PAGE_PADDING );
		cClient.Floor();
		return cClient;
	}

	float TotalWidth() const
	{
		float vWidth = 0.0f;
		for( uint i = 0; i < m_cTabList.size(); ++i )
			vWidth += m_cTabList[i]->GetSize().x;
		return vWidth;
	}

	// Take the row out of the strip and delete it, but not the headers in
	// it: a layout node deletes its view, and the tabs own the headers
	void DeleteRow()
	{
		LayoutNode* pcOld = m_pcStrip->GetRoot();
		m_pcStrip->SetRoot( NULL );
		if( pcOld == NULL )
			return;
		const std::vector<LayoutNode*> cNodes = pcOld->GetChildList();
		for( uint i = 0; i < cNodes.size(); ++i )
			cNodes[i]->SetView( NULL );
		delete pcOld;
	}

	// Put the headers in a fresh row in the strip, in the tabs' order
	void Rebuild()
	{
		DeleteRow();

		HLayoutNode* pcRoot = new HLayoutNode( "tabs" );
		for( uint i = 0; i < m_cTabList.size(); ++i )
			pcRoot->AddChild( m_cTabList[i]->GetHeader(), 0.0f );
		pcRoot->AddChild( new HLayoutSpacer( "end" ) );
		m_pcStrip->SetRoot( pcRoot );
	}

	// Place the strip, scrolled by m_vScrollOffset, and the current view
	void Layout( TabView* pcView )
	{
		const Rect cBar = BarFrame( pcView );
		Rect cVisible = cBar;
		cVisible.Resize( STRIP_PADDING, STRIP_PADDING, -STRIP_PADDING, -STRIP_PADDING );
		const float vVisible = cVisible.Width() + 1.0f;
		const float vTotal = TotalWidth();

		m_vScrollOffset = std::min( 0.0f, std::max( m_vScrollOffset, vVisible - vTotal ) );
		m_pcClip->SetFrame( cVisible );
		m_pcStrip->SetFrame( Rect( m_vScrollOffset, 0.0f, m_vScrollOffset + std::max( vVisible, vTotal ) - 1.0f, cVisible.Height() ) );

		if( m_nSelectedTab < m_cTabList.size() )
		{
			View* pcPage = m_cTabList[m_nSelectedTab]->GetView();
			if( pcPage != NULL )
				pcPage->SetFrame( ClientFrame( pcView ) );
		}
	}

	// Scroll the strip so the current tab shows whole
	void ShowSelected( TabView* pcView )
	{
		if( m_nSelectedTab >= m_cTabList.size() )
		{
			Layout( pcView );
			return;
		}
		float vLeft = 0.0f;
		for( uint i = 0; i < m_nSelectedTab; ++i )
			vLeft += m_cTabList[i]->GetSize().x;
		const float vRight = vLeft + m_cTabList[m_nSelectedTab]->GetSize().x;
		const float vVisible = m_pcClip->GetBounds().Width() + 1.0f;
		if( vLeft + m_vScrollOffset < 0.0f )
			m_vScrollOffset = -vLeft;
		else if( vRight + m_vScrollOffset > vVisible )
			m_vScrollOffset = vVisible - vRight;
		Layout( pcView );
	}

	void RedrawHeaders()
	{
		for( uint i = 0; i < m_cTabList.size(); ++i )
		{
			View* pcHeader = m_cTabList[i]->GetHeader();
			if( pcHeader->GetParent() != NULL )
				pcHeader->Invalidate( true );
		}
	}

	HandlerId NextId()
	{
		return m_nNextId++;
	}

	uint m_nSelectedTab;
	float m_vScrollOffset;
	bool m_bDragging;		// The mouse is down in the strip
	bool m_bDragged;		// ...and has moved enough to scroll it
	Point m_cHitPos;
	std::vector<TabViewTab*> m_cTabList;
	View* m_pcClip;			// The strip's visible part
	LayoutView* m_pcStrip;	// The headers, in a row
	HandlerId m_nNextId;
	CallbackList<int> m_cSelectionHandlers;
};

//----------------------------------------------------------------------------
// TabHeader
//----------------------------------------------------------------------------

class TabHeader::Private
{
public:
	TabViewTab* m_pcTab;
	StringView* m_pcLabel;
	HLayoutNode* m_pcRoot;
	bool m_bHover;
	bool m_bPressed;
};

TabHeader::TabHeader( TabViewTab* pcTab )
	: LayoutView( Rect( 0, 0, 1, 1 ), "tab_header", NULL, CF_FOLLOW_NONE, WID_WILL_DRAW | WID_TRANSPARENT | WID_FULL_UPDATE_ON_RESIZE )
{
	m = new Private;
	m->m_pcTab = pcTab;
	m->m_bHover = false;
	m->m_bPressed = false;

	m->m_pcLabel = new StringView( Rect( 0, 0, 1, 1 ), "label", pcTab->GetLabel(), DTF_ALIGN_CENTER );
	m->m_pcLabel->SetAccelShown( true );
	m->m_pcRoot = new HLayoutNode( "content" );
	m->m_pcRoot->SetBorders( Rect( HEADER_PADDING, 0.0f, HEADER_PADDING, 0.0f ) );
	m->m_pcRoot->AddChild( m->m_pcLabel );
	SetRoot( m->m_pcRoot );
}

TabHeader::~TabHeader()
{
	delete m;
}

TabViewTab* TabHeader::GetTab() const
{
	return m->m_pcTab;
}

StringView* TabHeader::GetLabelView() const
{
	return m->m_pcLabel;
}

HLayoutNode* TabHeader::GetContentNode() const
{
	return m->m_pcRoot;
}

uint32 TabHeader::GetLookState() const
{
	uint32 nState = 0;
	TabView* pcOwner = m->m_pcTab->GetOwner();
	if( pcOwner != NULL && pcOwner->GetSelection() < uint( pcOwner->GetTabCount() ) && pcOwner->GetTab( pcOwner->GetSelection() ) == m->m_pcTab )
	{
		nState |= graphics::ControlLook::STATE_SELECTED;
		if( pcOwner->HasFocus() )
			nState |= graphics::ControlLook::STATE_FOCUSED;
	}
	if( m->m_bHover )
		nState |= graphics::ControlLook::STATE_HOVER;
	if( m->m_bPressed )
		nState |= graphics::ControlLook::STATE_ACTIVE;
	Window* pcWindow = GetWindow();
	if( pcWindow != NULL && !pcWindow->IsActive() )
		nState |= graphics::ControlLook::STATE_INACTIVE_WINDOW;
	return nState;
}

Point TabHeader::GetPreferredSize( bool bLargest ) const
{
	// As wide as its contents (never wider), as tall as the strip
	Point cSize = LayoutView::GetPreferredSize( false );
	cSize.x = ceil( std::max( cSize.x, HEADER_MIN_WIDTH ) );
	TabView* pcOwner = m->m_pcTab->GetOwner();
	View* pcLookView = pcOwner != NULL ? static_cast<View*>( pcOwner ) : const_cast<TabHeader*>( this );
	cSize.y = graphics::ControlLook::Get()->GetTabBarHeight( pcLookView ) - STRIP_PADDING * 2.0f;
	return cSize;
}

void TabHeader::MouseMove( const Point& cNewPos, int nCode, uint32 nButtons, Message* pcData )
{
	const bool bHover = nCode != MOUSE_EXITED && GetBounds().DoIntersect( cNewPos );
	if( bHover != m->m_bHover )
	{
		m->m_bHover = bHover;
		Invalidate();
		Flush();
	}
	LayoutView::MouseMove( cNewPos, nCode, nButtons, pcData );
}

void TabHeader::MouseDown( const Point& cPosition, uint32 nButtons )
{
	TabView* pcOwner = m->m_pcTab->GetOwner();
	if( nButtons != 1 || pcOwner == NULL )
	{
		LayoutView::MouseDown( cPosition, nButtons );
		return;
	}
	m->m_bPressed = true;
	Invalidate();
	pcOwner->MakeFocus( true );
	for( int i = 0; i < pcOwner->GetTabCount(); ++i )
	{
		if( pcOwner->GetTab( i ) == m->m_pcTab )
		{
			pcOwner->SetSelection( i );
			break;
		}
	}
	// Let the tab view start a drag of the strip
	pcOwner->MouseDown( pcOwner->ConvertFromScreen( ConvertToScreen( cPosition ) ), nButtons );
	Flush();
}

void TabHeader::MouseUp( const Point& cPosition, uint32 nButtons, Message* pcData )
{
	if( m->m_bPressed )
	{
		m->m_bPressed = false;
		Invalidate();
		Flush();
	}
	LayoutView::MouseUp( cPosition, nButtons, pcData );
}

void TabHeader::Paint( const Rect& cUpdateRect )
{
	// Drawn in Paint( const Rect&, graphics::Graphics& ), by the control look
}

void TabHeader::Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics )
{
	graphics::ControlLook* pcLook = graphics::ControlLook::Get();
	const uint32 nState = GetLookState();

	// Where it sits in the row.  A tab just before the current one counts
	// as last, so no divider is drawn against the raised card
	uint32 nPosition = graphics::ControlLook::TAB_MIDDLE;
	TabView* pcOwner = m->m_pcTab->GetOwner();
	if( pcOwner != NULL )
	{
		const int nCount = pcOwner->GetTabCount();
		for( int i = 0; i < nCount; ++i )
		{
			if( pcOwner->GetTab( i ) != m->m_pcTab )
				continue;
			if( i == 0 )
				nPosition |= graphics::ControlLook::TAB_FIRST;
			if( i == nCount - 1 || uint( i + 1 ) == pcOwner->GetSelection() )
				nPosition |= graphics::ControlLook::TAB_LAST;
			break;
		}
	}
	const Rect cBounds = GetBounds();
	pcLook->DrawTab( cGraphics, this, cBounds, nPosition, nState );
	if( nState & graphics::ControlLook::STATE_FOCUSED )
	{
		Rect cRing = cBounds;
		cRing.Resize( 2.0f, 2.0f, -2.0f, -2.0f );
		pcLook->DrawFocusRing( cGraphics, this, cRing, nState );
	}

	// The label: full strength on the current tab, quieter on the others
	const StringView::Style eStyle = ( nState & graphics::ControlLook::STATE_SELECTED ) ? StringView::STYLE_BODY : StringView::STYLE_SECONDARY;
	if( m->m_pcLabel->GetStyle() != eStyle )
		m->m_pcLabel->SetStyle( eStyle );
}

//----------------------------------------------------------------------------
// TabViewTab
//----------------------------------------------------------------------------

class TabViewTab::Private {
public:
	View* m_pcView;
	TabView* m_pcTabView;
	String m_cTitle;
	TabHeader* m_pcHeader;
};

TabViewTab::TabViewTab( const String& cTitle, View* pcView )
{
	m = new Private;
	m->m_cTitle = cTitle;
	m->m_pcView = pcView;
	m->m_pcTabView = NULL;
	m->m_pcHeader = new TabHeader( this );
}

TabViewTab::~TabViewTab()
{
	if( m->m_pcHeader->GetParent() != NULL )
		m->m_pcHeader->RemoveThis();
	delete m->m_pcHeader;
	delete m;
}

void TabViewTab::SetView( View* pcView )
{
	m->m_pcView = pcView;
}

View* TabViewTab::GetView() const
{
	return m->m_pcView;
}

void TabViewTab::SetOwner( TabView* pcView )
{
	m->m_pcTabView = pcView;
}

TabView* TabViewTab::GetOwner() const
{
	return m->m_pcTabView;
}

TabHeader* TabViewTab::GetHeader() const
{
	return m->m_pcHeader;
}

void TabViewTab::SetLabel( const String& cLabel )
{
	m->m_cTitle = cLabel;
	m->m_pcHeader->GetLabelView()->SetString( cLabel );
	if( m->m_pcTabView != NULL )
		m->m_pcTabView->InvalidateTabLayout();
}

const String& TabViewTab::GetLabel() const
{
	return m->m_cTitle;
}

Point TabViewTab::GetSize() const
{
	return m->m_pcHeader->GetPreferredSize( false );
}

void TabViewTab::Paint( View* pcView, const Rect& cTabFrame, int nIndex )
{
	// The header draws the tab now (TabHeader::Paint())
}

//----------------------------------------------------------------------------
// TabView
//----------------------------------------------------------------------------

/** Contruct the TabView
 * \par Description:
 *	All paramaters are sent to the View() constructor.  The view is drawn
 *	over its parent (WID_TRANSPARENT).
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/
TabView::TabView( const Rect & cFrame, const String& cName, uint32 nResizeMask, uint32 nFlags ):View( cFrame, cName, nResizeMask, ( nFlags | WID_TRANSPARENT | WID_FULL_UPDATE_ON_RESIZE ) & ~WID_CLEAR_BACKGROUND )
{
	m = new Private;
	m->m_pcClip = new View( Rect( 0, 0, 1, 1 ), "tab_clip", CF_FOLLOW_NONE, WID_TRANSPARENT );
	AddChild( m->m_pcClip );
	m->m_pcStrip = new LayoutView( Rect( 0, 0, 1, 1 ), "tab_strip", NULL, CF_FOLLOW_NONE, WID_TRANSPARENT );
	m->m_pcClip->AddChild( m->m_pcStrip );
	m->Rebuild();
	m->Layout( this );
}

TabView::~TabView()
{
	// The headers go with their tabs
	m->DeleteRow();
	for( uint i = 0; i < m->m_cTabList.size(); ++i )
		delete m->m_cTabList[i];
	delete m;
}

void TabView::FrameSized( const Point & cDelta )
{
	// Keep the current tab in view as the strip's width changes (and when
	// it gets its first real width, after a SetSelection() made earlier)
	m->Layout( this );
	m->ShowSelected( this );
	Invalidate();
	Flush();
}

/** 
 * \par Description:
 *	TabView overloades AllAttached to set the window as it's message target.
 * \sa Invoker::SetTarget(), Invoker::SetMessage(), View::AllAttached()
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/
void TabView::AllAttached()
{
	SetTarget( GetWindow() );
	View::AllAttached();
	m->Layout( this );
	m->ShowSelected( this );
}

/** Add a tab at the end of the list.
 * \par Description:
 *	Add a new tab to the TabView. The new tab will be appended to the list
 *	and will appear rightmost. Each tab is associated with title that is
 *	printed inside it, and a View that will be made visible when the tab
 *	is selected or hidden when the tab is inactive. If you want to use
 *	the TabView to something else than flipping between views, you can
 *	pass a NULL pointer, or you can pass the same ViewPointer for all tabs.
 *	Then you can associate a message with the TabView that will be sendt
 *	to it's target everytime the selection change.
 * \par Note:
 *	Views associated with tabs should *NOT* be attached to any other
 *	view when or after the tab is created. It will automatically be a
 *	child of the TabView when added to a tab.
 *
 *	When a view is associated with a tab, the view will be resized to
 *	fit the interiour of the TabView.
 *
 * \param pcTitle - The string that should appear inside the tab.
 * \param pcView  - The View to be accosiated with the tab, or NULL.
 *
 * \return The zero based index of the new tab.
 * \sa InsertTab(), DeleteTab(), Invoker::SetMessage(), Invoker::SetTarget()
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/
int TabView::AppendTab( const String& cTitle, View * pcView )
{
	return ( InsertTab( m->m_cTabList.size(), cTitle, pcView ) );
}

int TabView::AppendTab( TabViewTab* pcTab, View * pcView )
{
	return ( InsertTab( m->m_cTabList.size(), pcTab, pcView ) );
}

/** Insert tabs at a given position
 * \par Description:
 *	Same as AppendTab() except that InsertTab() accept a zero based index
 *	at which the tab will be inserted.
 * \par Warning:
 *	The index *MUST* be between 0 and the current number of tabs!
 * \return The zero based index of the new tab (Same as nIndex).
 * \sa AppendTab(), DeleteTab(), Invoker::SetMessage(), Invoker::SetTarget()
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/
int TabView::InsertTab( uint nIndex, const String& cTitle, View * pcView )
{
	return InsertTab( nIndex, new TabViewTab( cTitle ), pcView );
}

int TabView::InsertTab( uint nIndex, TabViewTab* pcTab, View * pcView )
{
	if( pcTab == NULL )
		return -1;
	nIndex = std::min( nIndex, uint( m->m_cTabList.size() ) );

	// The current page stays current
	if( !m->m_cTabList.empty() && nIndex <= m->m_nSelectedTab )
		m->m_nSelectedTab++;

	pcTab->SetView( pcView );
	pcTab->SetOwner( this );
	m->m_cTabList.insert( m->m_cTabList.begin() + nIndex, pcTab );
	if( pcView != NULL && pcView->GetParent() != this )
	{
		AddChild( pcView );
		pcView->SetFrame( m->ClientFrame( this ) );
		if( nIndex != m->m_nSelectedTab )
		{
			pcView->Show( false );
		}
	}
	m->Rebuild();
	m->Layout( this );
	m->RedrawHeaders();
	Flush();
	return ( nIndex );
}

/** Delete a given tab
 * \par Description:
 *	The tab at position nIndex is deleted, and the associated view is
 *	removed from the child list unless it is still associated with any
 *	of the remaining tabs. The view associated with the deleted tab
 *	is returned, and must be deleted by the caller if it is no longer
 *	needed.
 * \param nIndex - The zero based index of the tab to delete.
 * \return Pointer to the view associated with the deleted tab.
 * \sa AppendTab(), InsertTab(), GetTabView(), GetTabTitle()
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/
View *TabView::DeleteTab( uint nIndex )
{
	if( nIndex >= m->m_cTabList.size() )
	{
		return ( NULL );
	}
	uint nOldSelection = m->m_nSelectedTab;
	TabViewTab *pcTab = m->m_cTabList[nIndex];
	View *pcView = pcTab->GetView();
	View *pcPrevSelection = NULL;

	if( m->m_nSelectedTab < m->m_cTabList.size() && m->m_cTabList[m->m_nSelectedTab]->GetView() != NULL )
	{
		pcPrevSelection = m->m_cTabList[m->m_nSelectedTab]->GetView();
	}
	if( nIndex < m->m_nSelectedTab || ( nIndex == m->m_nSelectedTab && m->m_nSelectedTab == m->m_cTabList.size() - 1 ) )
	{
		if( m->m_nSelectedTab > 0 )
			m->m_nSelectedTab--;
	}

	m->m_cTabList.erase( m->m_cTabList.begin() + nIndex );
	m->Rebuild();
	pcTab->SetOwner( NULL );
	delete pcTab;

	bool bStillMember = false;
	for( uint i = 0; i < m->m_cTabList.size(); ++i )
	{
		if( m->m_cTabList[i]->GetView() == pcView )
		{
			bStillMember = true;
			break;
		}
	}
	if( pcView != NULL && bStillMember == false )
	{
		RemoveChild( pcView );
		if( nIndex != nOldSelection )
		{
			pcView->Show();	// Leave the view as we found it.
		}
	}
	if( m->m_cTabList.size() > 0 )
	{
		View *pcNewView = m->m_cTabList[m->m_nSelectedTab]->GetView();
		if( pcPrevSelection != pcNewView )
		{
			if( pcPrevSelection != NULL && pcPrevSelection != pcView )
			{
				pcPrevSelection->Hide();
			}
			if( pcNewView != NULL )
			{
				pcNewView->SetFrame( m->ClientFrame( this ) );
				pcNewView->Show( true );
				pcNewView->MakeFocus( true );
			}
		}
		if( nIndex == nOldSelection || m->m_nSelectedTab != nOldSelection )
		{
			Message *pcMsg = GetMessage();
			if( pcMsg != NULL )
			{
				Message cMsg( *pcMsg );
				cMsg.AddInt32( "selection", m->m_nSelectedTab );
				Invoke( &cMsg );
			}
			m->m_cSelectionHandlers( m->m_nSelectedTab );
		}
	}
	m->Layout( this );
	m->RedrawHeaders();
	Invalidate();
	Flush();
	return ( pcView );
}

/** Get the View associated with a given tab.
 * \param nIndex - The zero based index of the tab.
 * \return Pointer to the View associated with the tab.
 * \sa GetTabTitle(), AppendTab(), InsertTab()
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/
View *TabView::GetTabView( uint nIndex ) const
{
	return ( m->m_cTabList[nIndex]->GetView() );
}

/** Get a tab, and through it its header (TabViewTab::GetHeader()).
 * \return The tab, or NULL if nIndex is past the end.
 *****************************************************************************/
TabViewTab* TabView::GetTab( uint nIndex ) const
{
	return nIndex < m->m_cTabList.size() ? m->m_cTabList[nIndex] : NULL;
}

/** Get the title of a given tab.
 * \param nIndex - The zero based index of the tab.
 * \return const reference to a STL string containing the title.
 * \sa GetTabView(), AppendTab(), InsertTab()
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/
const String & TabView::GetTabTitle( uint nIndex ) const
{
	return ( m->m_cTabList[nIndex]->GetLabel() );
}

int TabView::SetTabTitle( uint nIndex, const String & cTitle )
{
	if( nIndex >= m->m_cTabList.size() )
		return -1;
	m->m_cTabList[nIndex]->SetLabel( cTitle );
	return ( 0 );
}

/** Get number of tabs currently added to the view.
 * \return Tab count
 * \sa AppendTab(), InsertTab(), DeleteTab()
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/
int TabView::GetTabCount() const
{
	return ( m->m_cTabList.size() );
}

/** Get the current selection
 * \par Description:
 *	Returns the zero based index of the selected tab.
 * \par Note:
 *	This index is also added to the notification sendt when the selection
 *	change. The selection is then added under the name "selection".
 * \return The zero based index of the selected tab.
 * \sa SetSelection(), Invoker::SetMessage(), Invoker::SetTarget()
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/
uint TabView::GetSelection() const
{
	return ( m->m_nSelectedTab );
}

/** Select a tab, and optionally notify the target.
 * \par Description:
 *	Selects the given tab. If bNotify is true, the Invoker message (if
 *	any) is sent to the target, and on_selection_changed() handlers run.
 * \param nIndex - The zero based index of the tab to select.
 * \param bNotify - Set to true if Invoker::Invoke() should be called.
 * \sa GetSelection(), Invoker::Invoke(), Invoker::SetMessage(), Invoker::SetTarget()
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/
void TabView::SetSelection( uint nIndex, bool bNotify )
{
	if( nIndex == m->m_nSelectedTab || nIndex >= m->m_cTabList.size() )
		return;

	if( m->m_nSelectedTab < m->m_cTabList.size() && m->m_cTabList[m->m_nSelectedTab]->GetView() != NULL )
	{
		m->m_cTabList[m->m_nSelectedTab]->GetView()->Show( false );
	}
	m->m_nSelectedTab = nIndex;
	View *pcView = m->m_cTabList[m->m_nSelectedTab]->GetView();
	if( pcView != NULL )
	{
		pcView->SetFrame( m->ClientFrame( this ) );
		pcView->Show( true );
		pcView->MakeFocus( true );
	}
	m->ShowSelected( this );
	m->RedrawHeaders();
	Flush();

	if( bNotify )
	{
		Message *pcMsg = GetMessage();
		if( pcMsg != NULL )
		{
			Message cMsg( *pcMsg );
			cMsg.AddInt32( "selection", nIndex );
			Invoke( &cMsg );
		}
		m->m_cSelectionHandlers( nIndex );
	}
}

LayoutView* TabView::GetTabStrip() const
{
	return m->m_pcStrip;
}

void TabView::InvalidateTabLayout()
{
	m->m_pcStrip->InvalidateLayout();
	m->Layout( this );
	m->RedrawHeaders();
	Flush();
}

HandlerId TabView::on_selection_changed( SelectionHandler fnHandler )
{
	return m->m_cSelectionHandlers.Add( fnHandler, fnHandler ? m->NextId() : 0 );
}

bool TabView::remove_handler( HandlerId nId )
{
	if( m->m_cSelectionHandlers.Remove( nId ) )
		return true;
	return View::remove_handler( nId );
}

void TabView::MouseDown( const Point & cPosition, uint32 nButtons )
{
	// A press in the strip may become a drag that scrolls it
	if( nButtons == 1 && cPosition.y < m->BarHeight( this ) )
	{
		m->m_bDragging = true;
		m->m_bDragged = false;
		m->m_cHitPos = cPosition;
		MakeFocus( true );
		return;
	}
	View::MouseDown( cPosition, nButtons );
}

void TabView::MouseUp( const Point & cPosition, uint32 nButtons, Message * pcData )
{
	m->m_bDragging = false;
	m->m_bDragged = false;
	View::MouseUp( cPosition, nButtons, pcData );
}

void TabView::MouseMove( const Point & cNewPos, int nCode, uint32 nButtons, Message * pcData )
{
	if( m->m_bDragging && ( nButtons & 0x01 ) )
	{
		const float vDelta = cNewPos.x - m->m_cHitPos.x;
		if( !m->m_bDragged && fabs( vDelta ) < 4.0f )
			return;
		m->m_bDragged = true;
		m->m_vScrollOffset += vDelta;
		m->m_cHitPos = cNewPos;
		m->Layout( this );
		Flush();
		return;
	}
	View::MouseMove( cNewPos, nCode, nButtons, pcData );
}

void TabView::WheelMoved( const Point & cDelta )
{
	// The wheel scrolls the strip when the tabs don't fit
	const float vOld = m->m_vScrollOffset;
	m->m_vScrollOffset -= ( cDelta.y != 0.0f ? cDelta.y : cDelta.x ) * WHEEL_STEP;
	m->Layout( this );
	if( m->m_vScrollOffset != vOld )
		Flush();
	else
		View::WheelMoved( cDelta );
}

void TabView::Activated( bool bIsActive )
{
	m->RedrawHeaders();
	Flush();
	View::Activated( bIsActive );
}

void TabView::KeyDown( const char *pzString, const char *pzRawString, uint32 nQualifiers )
{
	switch ( pzString[0] )
	{
	case VK_LEFT_ARROW:
		if( m->m_nSelectedTab > 0 )
		{
			SetSelection( m->m_nSelectedTab - 1 );
		}
		break;
	case VK_RIGHT_ARROW:
		if( m->m_nSelectedTab + 1 < m->m_cTabList.size() )
		{
			SetSelection( m->m_nSelectedTab + 1 );
		}
		break;
	case VK_HOME:
		SetSelection( 0 );
		break;
	case VK_END:
		if( !m->m_cTabList.empty() )
			SetSelection( m->m_cTabList.size() - 1 );
		break;
	default:
		View::KeyDown( pzString, pzRawString, nQualifiers );
		break;
	}
}

/** 
 * \par Description:
 *	TabView overloads GetPreferredSize() and return the largest size returned
 *	by any of the views associated with the different tabs, with room for
 *	the strip and the page around them.
 * \return The largest preffered size returned by it's childs.
 * \sa View::GetPreferredSize()
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/
Point TabView::GetPreferredSize( bool bLargest ) const
{
	Point cSize( 0.0f, 0.0f );
	for( uint i = 0; i < m->m_cTabList.size(); ++i )
	{
		if( m->m_cTabList[i]->GetView() != NULL )
		{
			Point cTmp = m->m_cTabList[i]->GetView()->GetPreferredSize( bLargest );
			cSize.x = std::max( cSize.x, cTmp.x );
			cSize.y = std::max( cSize.y, cTmp.y );
		}
	}
	if( bLargest && ( cSize.x >= COORD_MAX || cSize.y >= COORD_MAX ) )
		return Point( COORD_MAX, COORD_MAX );
	cSize.x += PAGE_PADDING * 2.0f;
	cSize.y += PAGE_PADDING * 2.0f + m->BarHeight( const_cast<TabView*>( this ) ) + PAGE_GAP;
	if( !bLargest )
		cSize.x = std::max( cSize.x, m->TotalWidth() + STRIP_PADDING * 2.0f );
	return ( cSize );
}

void TabView::Paint( const Rect & cUpdateRect )
{
	// Drawn in Paint( const Rect&, graphics::Graphics& ), by the control look
}

void TabView::Paint( const Rect & cUpdateRect, graphics::Graphics& cGraphics )
{
	graphics::ControlLook* pcLook = graphics::ControlLook::Get();
	pcLook->DrawTabBar( cGraphics, this, m->BarFrame( this ), 0 );
	pcLook->DrawTabPage( cGraphics, this, m->PageFrame( this ), 0 );
}

void TabView::__TABV_reserved1__()
{
}

void TabView::__TABV_reserved2__()
{
}

void TabView::__TABV_reserved3__()
{
}

void TabView::__TABV_reserved4__()
{
}

void TabView::__TABV_reserved5__()
{
}

void TabViewTab::__TABT_reserved1__()
{
}

void TabViewTab::__TABT_reserved2__()
{
}

void TabViewTab::__TABT_reserved3__()
{
}

void TabViewTab::__TABT_reserved4__()
{
}

void TabViewTab::__TABT_reserved5__()
{
}
