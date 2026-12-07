/*  libsyllable.so - the highlevel API library for Syllable
 *  Copyright (C) 1999 - 2001 Kurt Skauen
 *  Copyright (C) 2003 - 2004 Syllable Team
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

#include <gui/dropdownmenu.h>
#include <gui/window.h>
#include <gui/desktop.h>
#include <gui/textfield.h>
#include <gui/itemlist.h>
#include <gui/itemmodel.h>
#include <util/message.h>
#include <util/shortcutkey.h>
#include <util/fuzzystring.h>
#include <graphics/controllook.h>
#include <graphics/graphics.h>
#include <graphics/textmetrics.h>

#include <math.h>
#include <algorithm>

using namespace os;

// The arrow's part of the field, and the popup's limits
static const float ARROW_WIDTH = 22.0f;
static const int MAX_VISIBLE_ROWS = 10;
// Lists longer than this get a search field in the popup
static const int SEARCH_THRESHOLD = 7;
static const float POPUP_PAD = 4.0f;

static const HandlerId FIRST_DROPDOWN_HANDLER = 0x50000000;

namespace os
{

/* The popup: a search field (for long lists) over an ItemList of the items
   that match it.  It runs in its own window, sharing the dropdown's looper
   lock, so it calls the dropdown directly. */
class DropdownMenu::DropdownView : public View
{
public:
	DropdownView( DropdownMenu* pcParent, const Rect& cFrame, bool bSearch );
	~DropdownView();

	virtual void Paint( const Rect& cUpdateRect );
	virtual void Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics );
	virtual void WindowActivated( bool bIsActive );
	virtual void KeyDown( const char* pzString, const char* pzRawString, uint32 nQualifiers );

	void Filter( const String& cPattern );
	void Choose( bool bFinal );
	void Cancel();
	ItemList* GetList() const { return m_pcList; }
	SearchField* GetSearch() const { return m_pcSearch; }

	DropdownMenu* m_pcParent;
	SearchField* m_pcSearch;
	ItemList* m_pcList;
	VectorItemModel m_cModel;
	std::vector<int> m_cMap;		// a row of the list -> the item's index
	bool m_bClosing;
};

}

class DropdownMenu::Private
{
public:
	Private() : m_pcMenuWindow( NULL ), m_pcPopup( NULL ), m_pcField( NULL ), m_pcSelectionMsg( NULL ), m_pcEditMsg( NULL ),
		m_nSelection( -1 ), m_bMenuOpen( false ), m_bSendIntermediateMsg( false ), m_bIsEnabled( true ), m_bReadOnly( false ),
		m_bHover( false ), m_bPressed( false ), m_nMinChars( 0 ), m_nMaxChars( 0 ), m_eSearch( SEARCH_AUTO ),
		m_nNextId( FIRST_DROPDOWN_HANDLER ) {}

	Window*			m_pcMenuWindow;
	DropdownView*	m_pcPopup;
	TextField*		m_pcField;		// the editable field; hidden when read-only
	std::vector<String> m_cStringList;
	Message*		m_pcSelectionMsg;
	Message*		m_pcEditMsg;
	int				m_nSelection;
	bool			m_bMenuOpen;
	bool			m_bSendIntermediateMsg;
	bool			m_bIsEnabled;
	bool			m_bReadOnly;
	bool			m_bHover;
	bool			m_bPressed;
	String			m_cText;		// a read-only dropdown's text
	int				m_nMinChars;
	int				m_nMaxChars;
	SearchMode		m_eSearch;
	HandlerId		m_nNextId;
	CallbackList<int, bool> m_cSelectionHandlers;
};

// ---------------------------------------------------------------------------
// The popup
// ---------------------------------------------------------------------------

DropdownMenu::DropdownView::DropdownView( DropdownMenu* pcParent, const Rect& cFrame, bool bSearch )
	: View( cFrame, "drop_down_view", CF_FOLLOW_ALL, WID_WILL_DRAW | WID_FULL_UPDATE_ON_RESIZE )
{
	m_pcParent = pcParent;
	m_bClosing = false;
	m_pcSearch = NULL;

	Rect cBounds = GetBounds();
	cBounds.Resize( POPUP_PAD, POPUP_PAD, -POPUP_PAD, -POPUP_PAD );
	Rect cListFrame = cBounds;
	if( bSearch )
	{
		m_pcSearch = new SearchField( Rect(), "search", NULL, CF_FOLLOW_LEFT | CF_FOLLOW_RIGHT | CF_FOLLOW_TOP );
		const float vHeight = m_pcSearch->GetPreferredSize( false ).y;
		m_pcSearch->SetFrame( Rect( cBounds.left, cBounds.top, cBounds.right, cBounds.top + vHeight - 1.0f ) );
		m_pcSearch->SetPlaceholder( "Search" );
		AddChild( m_pcSearch );
		cListFrame.top += vHeight + POPUP_PAD;
	}
	m_pcList = new ItemList( cListFrame, "list", NULL, CF_FOLLOW_ALL );
	AddChild( m_pcList );
	m_pcList->SetModel( &m_cModel );

	if( m_pcSearch != NULL )
	{
		m_pcSearch->SetKeyTarget( m_pcList );
		m_pcSearch->on_changed( [this]( const String& cText ) { Filter( cText ); } );
		m_pcSearch->on_cancel( [this]() { Cancel(); } );
		m_pcSearch->on_commit( [this]( const String& ) { Choose( true ); } );
	}
	// Moving through the list (keys, or dragging) is an intermediate
	// selection; a click or Enter chooses
	m_pcList->on_selection_changed( [this]() { Choose( false ); } );
	m_pcList->on_invoke( [this]( ItemIndex ) { Choose( true ); } );
	m_pcList->on_mouse_up( [this]( const MouseEvent& sEvent )
	{
		if( sEvent.nButton == 1 && m_pcList->IndexAt( sEvent.cPosition ) >= 0 )
			Choose( true );
	} );
	m_pcList->on_key_down( [this]( const KeyEvent& sEvent )
	{
		if( sEvent.pzString[0] == VK_ESCAPE && sEvent.pzString[1] == '\0' )
		{
			sEvent.Accept();
			Cancel();
		}
	} );
	Filter( "" );
}

DropdownMenu::DropdownView::~DropdownView()
{
	m_pcList->SetModel( NULL );
}

void DropdownMenu::DropdownView::Paint( const Rect& cUpdateRect )
{
}

void DropdownMenu::DropdownView::Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics )
{
	graphics::ControlLook::Get()->DrawMenuBackground( cGraphics, this, GetBounds(), 0 );
}

void DropdownMenu::DropdownView::Filter( const String& cPattern )
{
	const std::vector<String>& cItems = m_pcParent->m->m_cStringList;
	std::vector<ItemData> cRows;
	m_cMap.clear();
	FuzzyString cFuzzy( cPattern );
	if( cFuzzy.IsEmpty() )
	{
		for( size_t i = 0; i < cItems.size(); ++i )
			m_cMap.push_back( int( i ) );
	}
	else
	{
		// The best matches first
		std::vector<FuzzyString::Result> cResults = cFuzzy.Search( cItems );
		for( size_t i = 0; i < cResults.size(); ++i )
			m_cMap.push_back( cResults[i].nIndex );
	}
	for( size_t i = 0; i < m_cMap.size(); ++i )
	{
		ItemData sItem;
		sItem.cTitle = cItems[m_cMap[i]];
		cRows.push_back( sItem );
	}
	m_cModel.Assign( cRows );

	// Select the current item when it's there, else the best match
	ItemIndex nRow = 0;
	for( size_t i = 0; i < m_cMap.size(); ++i )
		if( m_cMap[i] == m_pcParent->m->m_nSelection && cFuzzy.IsEmpty() )
			nRow = ItemIndex( i );
	if( !m_cMap.empty() )
	{
		m_bClosing = true;		// no intermediate message for this
		m_pcList->Select( nRow );
		m_bClosing = false;
		m_pcList->ScrollToItem( nRow );
	}
}

void DropdownMenu::DropdownView::Choose( bool bFinal )
{
	if( m_bClosing )
		return;
	const ItemIndex nRow = m_pcList->GetSelected();
	if( nRow < 0 || nRow >= ItemIndex( m_cMap.size() ) )
	{
		if( bFinal )
			Cancel();
		return;
	}
	if( bFinal )
		m_bClosing = true;
	m_pcParent->_Chosen( m_cMap[nRow], bFinal );
}

void DropdownMenu::DropdownView::Cancel()
{
	if( m_bClosing && m_pcParent->m->m_pcPopup != this )
		return;
	m_bClosing = true;
	m_pcParent->_CloseMenu();
}

void DropdownMenu::DropdownView::WindowActivated( bool bIsActive )
{
	// Clicking anywhere else closes it
	if( !bIsActive && !m_bClosing )
		Cancel();
}

void DropdownMenu::DropdownView::KeyDown( const char* pzString, const char* pzRawString, uint32 nQualifiers )
{
	if( pzString[0] == VK_ESCAPE && pzString[1] == '\0' )
		Cancel();
	else
		View::KeyDown( pzString, pzRawString, nQualifiers );
}

// ---------------------------------------------------------------------------
// The dropdown
// ---------------------------------------------------------------------------

/** A dropdown: an editable field or a read-only choice, with a list.
 * \param cFrame - The frame.
 * \param cName - The name.
 *****************************************************************************/
DropdownMenu::DropdownMenu( const Rect & cFrame, const String & cName, uint32 nResizeMask, uint32 nFlags )
	: View( cFrame, cName, nResizeMask, ( nFlags | WID_TRANSPARENT | WID_FULL_UPDATE_ON_RESIZE ) & ~WID_CLEAR_BACKGROUND )
{
	m = new Private;
	m->m_pcField = new TextField( Rect(), "text_view", "", NULL, CF_FOLLOW_ALL );
	m->m_pcField->SetFrameless( true );
	AddChild( m->m_pcField );
	m->m_pcField->on_changed( [this]( const String& ) { _EditChanged( false ); } );
	m->m_pcField->on_commit( [this]( const String& ) { _EditChanged( true ); } );
	FrameSized( Point( 0.0f, 0.0f ) );
}

DropdownMenu::~DropdownMenu()
{
	_CloseMenu();
	delete m->m_pcSelectionMsg;
	delete m->m_pcEditMsg;
	delete m;
}

void DropdownMenu::AllAttached()
{
	View::AllAttached();
}

void DropdownMenu::_EditChanged( bool bFinal )
{
	if( m->m_pcEditMsg == NULL )
		return;
	if( bFinal || m->m_bSendIntermediateMsg )
	{
		Message cMsg( *m->m_pcEditMsg );
		cMsg.AddBool( "final", bFinal );
		Invoke( &cMsg );
	}
}

void DropdownMenu::_Chosen( int nItem, bool bFinal )
{
	if( nItem < 0 || nItem >= int( m->m_cStringList.size() ) )
		return;
	const bool bChanged = nItem != m->m_nSelection;
	m->m_nSelection = nItem;
	if( bFinal )
		_SetText( m->m_cStringList[nItem] );
	if( ( bChanged || bFinal ) && ( m->m_bSendIntermediateMsg || bFinal ) )
	{
		if( m->m_pcSelectionMsg != NULL )
		{
			Message cMsg( *m->m_pcSelectionMsg );
			cMsg.AddBool( "final", bFinal );
			cMsg.AddInt32( "selection", m->m_nSelection );
			Invoke( &cMsg );
		}
		m->m_cSelectionHandlers( m->m_nSelection, bFinal );
	}
	if( bFinal )
		_CloseMenu();
}

void DropdownMenu::_SetText( const String& cText )
{
	m->m_cText = cText;
	m->m_pcField->SetText( cText );
	Invalidate();
	Flush();
}

void DropdownMenu::SetEnable( bool bEnable )
{
	m->m_bIsEnabled = bEnable;
	m->m_pcField->SetEnable( bEnable );
	if( !bEnable )
		_CloseMenu();
	Invalidate();
	Flush();
}

bool DropdownMenu::IsEnabled() const
{
	return m->m_bIsEnabled;
}

void DropdownMenu::SetReadOnly( bool bFlag )
{
	m->m_bReadOnly = bFlag;
	if( bFlag )
		m->m_pcField->Hide();
	else
		m->m_pcField->Show();
	View::SetTabOrder( bFlag ? m->m_pcField->GetTabOrder() : NO_TAB_ORDER );
	Invalidate();
	Flush();
}

bool DropdownMenu::GetReadOnly() const
{
	return m->m_bReadOnly;
}

void DropdownMenu::SetSearchMode( SearchMode eMode )
{
	m->m_eSearch = eMode;
}

DropdownMenu::SearchMode DropdownMenu::GetSearchMode() const
{
	return m->m_eSearch;
}

void DropdownMenu::AppendItem( const String & cString )
{
	m->m_cStringList.push_back( cString );
}

void DropdownMenu::InsertItem( int nPosition, const String & cString )
{
	if( nPosition < 0 || nPosition > int( m->m_cStringList.size() ) )
		nPosition = m->m_cStringList.size();
	m->m_cStringList.insert( m->m_cStringList.begin() + nPosition, cString );
	if( m->m_nSelection >= nPosition )
		m->m_nSelection++;
}

bool DropdownMenu::DeleteItem( int nPosition )
{
	if( nPosition < 0 || nPosition >= int( m->m_cStringList.size() ) )
		return false;
	m->m_cStringList.erase( m->m_cStringList.begin() + nPosition );
	if( m->m_nSelection == nPosition )
		m->m_nSelection = -1;
	else if( m->m_nSelection > nPosition )
		m->m_nSelection--;
	return true;
}

int DropdownMenu::GetItemCount() const
{
	return m->m_cStringList.size();
}

void DropdownMenu::Clear()
{
	m->m_cStringList.clear();
	m->m_nSelection = -1;
}

const String & DropdownMenu::GetItem( int nItem ) const
{
	static String cEmpty;
	if( nItem < 0 || nItem >= int( m->m_cStringList.size() ) )
		return cEmpty;
	return m->m_cStringList[nItem];
}

int DropdownMenu::GetSelection() const
{
	return m->m_nSelection;
}

void DropdownMenu::SetSelection( int nItem, bool bNotify )
{
	if( nItem < 0 || nItem >= int( m->m_cStringList.size() ) )
		return;
	_SetText( m->m_cStringList[nItem] );
	if( nItem == m->m_nSelection )
		return;
	m->m_nSelection = nItem;
	if( bNotify )
	{
		if( m->m_pcSelectionMsg != NULL )
		{
			Message cMsg( *m->m_pcSelectionMsg );
			cMsg.AddBool( "final", true );
			cMsg.AddInt32( "selection", m->m_nSelection );
			Invoke( &cMsg );
		}
		m->m_cSelectionHandlers( m->m_nSelection, true );
	}
}

const String & DropdownMenu::GetCurrentString() const
{
	if( !m->m_bReadOnly )
		m->m_cText = m->m_pcField->GetText();
	return m->m_cText;
}

void DropdownMenu::SetCurrentString( const String & cString )
{
	_SetText( cString );
}

void DropdownMenu::SetMinPreferredSize( int nWidthChars )
{
	m->m_nMinChars = nWidthChars;
}

int DropdownMenu::GetMinPreferredSize() const
{
	return m->m_nMinChars;
}

void DropdownMenu::SetMaxPreferredSize( int nWidthChars )
{
	m->m_nMaxChars = nWidthChars;
}

int DropdownMenu::GetMaxPreferredSize() const
{
	return m->m_nMaxChars;
}

void DropdownMenu::SetSelectionMessage( Message * pcMsg )
{
	if( pcMsg != m->m_pcSelectionMsg )
	{
		delete m->m_pcSelectionMsg;
		m->m_pcSelectionMsg = pcMsg;
	}
}

Message *DropdownMenu::GetSelectionMessage() const
{
	return m->m_pcSelectionMsg;
}

void DropdownMenu::SetSendIntermediateMsg( bool bFlag )
{
	m->m_bSendIntermediateMsg = bFlag;
}

bool DropdownMenu::GetSendIntermediateMsg() const
{
	return m->m_bSendIntermediateMsg;
}

void DropdownMenu::SetEditMessage( Message * pcMsg )
{
	if( pcMsg != m->m_pcEditMsg )
	{
		delete m->m_pcEditMsg;
		m->m_pcEditMsg = pcMsg;
	}
}

Message *DropdownMenu::GetEditMessage() const
{
	return m->m_pcEditMsg;
}

HandlerId DropdownMenu::on_selection_changed( SelectionHandler fnHandler )
{
	if( !fnHandler )
		return 0;
	return m->m_cSelectionHandlers.Add( fnHandler, m->m_nNextId++ );
}

bool DropdownMenu::remove_handler( HandlerId nId )
{
	if( m->m_cSelectionHandlers.Remove( nId ) )
		return true;
	return View::remove_handler( nId );
}

bool DropdownMenu::IsMenuOpen() const
{
	return m->m_bMenuOpen;
}

void DropdownMenu::HandleMessage( Message * pcMessage )
{
	switch( pcMessage->GetCode() )
	{
		case ID_MENU_CLOSED:
			if( m->m_pcMenuWindow != NULL )
			{
				m->m_pcMenuWindow->PostMessage( M_QUIT );
				m->m_pcMenuWindow = NULL;
				m->m_pcPopup = NULL;
			}
			m->m_bMenuOpen = false;
			if( !m->m_bReadOnly )
				m->m_pcField->MakeFocus();
			else
				MakeFocus();
			Invalidate();
			Flush();
			break;
		default:
			View::HandleMessage( pcMessage );
			break;
	}
}

void DropdownMenu::_CloseMenu()
{
	if( m->m_pcMenuWindow == NULL || GetWindow() == NULL )
		return;
	// The popup is closed from its own handlers: let them return first
	GetWindow()->PostMessage( ID_MENU_CLOSED, this );
}

/* The field's frame, and the arrow at its right */
Rect DropdownMenu::_ArrowRect() const
{
	const Rect cBounds = GetBounds();
	return Rect( cBounds.right - ARROW_WIDTH + 1.0f, cBounds.top, cBounds.right, cBounds.bottom );
}

void DropdownMenu::FrameSized( const Point & cDelta )
{
	Rect cContent = graphics::ControlLook::Get()->GetTextFieldContentRect( this, GetBounds(), 0 );
	cContent.right = _ArrowRect().left - 1.0f;
	m->m_pcField->SetFrame( cContent );
	Invalidate();
	Flush();
}

Point DropdownMenu::GetPreferredSize( bool bLargest ) const
{
	graphics::ControlLook* pcLook = graphics::ControlLook::Get();
	const Point cField = m->m_pcField->GetPreferredSize( false );
	const Rect cBox( 0.0f, 0.0f, 100.0f, 100.0f );
	const Rect cContent = pcLook->GetTextFieldContentRect( const_cast<DropdownMenu*>( this ), cBox, 0 );
	const float vFrameX = ( cBox.Width() - cContent.Width() );
	const float vFrameY = ( cBox.Height() - cContent.Height() );
	float vWidest = 0.0f;
	for( size_t i = 0; i < m->m_cStringList.size(); ++i )
		vWidest = std::max( vWidest, graphics::MeasureText( m->m_cStringList[i], false ).x );
	const float vEm = graphics::MeasureText( "M", false ).x;
	if( m->m_nMinChars > 0 )
		vWidest = std::max( vWidest, vEm * m->m_nMinChars );
	if( m->m_nMaxChars > 0 )
		vWidest = std::min( vWidest, vEm * m->m_nMaxChars );
	const float vHeight = ceil( std::max( cField.y, graphics::MeasureText( "Ag", false ).y + vFrameY ) );
	if( bLargest )
		return Point( COORD_MAX, vHeight );
	return Point( ceil( std::max( 80.0f, vWidest + vFrameX + ARROW_WIDTH + 8.0f ) ), vHeight );
}

uint32 DropdownMenu::GetLookState() const
{
	uint32 nState = 0;
	if( !m->m_bIsEnabled )
		return graphics::ControlLook::STATE_DISABLED;
	if( m->m_bHover )
		nState |= graphics::ControlLook::STATE_HOVER;
	if( m->m_bMenuOpen )
		nState |= graphics::ControlLook::STATE_ACTIVE;
	if( HasFocus() || m->m_pcField->HasFocus() || m->m_bMenuOpen )
		nState |= graphics::ControlLook::STATE_FOCUSED;
	if( GetWindow() != NULL && !GetWindow()->IsActive() )
		nState |= graphics::ControlLook::STATE_INACTIVE_WINDOW;
	return nState;
}

void DropdownMenu::Paint( const Rect & cUpdateRect )
{
	// Drawn in Paint( const Rect&, graphics::Graphics& ), by the control look
}

void DropdownMenu::Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics )
{
	graphics::ControlLook* pcLook = graphics::ControlLook::Get();
	const Rect cBounds = GetBounds();
	const uint32 nState = GetLookState();

	pcLook->DrawTextField( cGraphics, this, cBounds, nState );
	if( m->m_bReadOnly )
	{
		Rect cText = pcLook->GetTextFieldContentRect( this, cBounds, 0 );
		cText.right = _ArrowRect().left - 1.0f;
		pcLook->DrawLabel( cGraphics, this, cText, m->m_cText, nState & graphics::ControlLook::STATE_DISABLED,
						   graphics::TEXTLAYOUT_ALIGN_LEFT, graphics::TEXTLAYOUT_ALIGN_MIDDLE );
	}
	pcLook->DrawDropdownButton( cGraphics, this, _ArrowRect(), nState );
}

void DropdownMenu::MouseMove( const Point& cPosition, int nCode, uint32 nButtons, Message* pcData )
{
	const bool bOver = m->m_bIsEnabled && ( nCode == MOUSE_INSIDE || nCode == MOUSE_ENTERED );
	if( bOver != m->m_bHover )
	{
		m->m_bHover = bOver;
		Invalidate();
		Flush();
	}
	View::MouseMove( cPosition, nCode, nButtons, pcData );
}

void DropdownMenu::MouseDown( const Point & cPosition, uint32 nButton )
{
	if( !m->m_bIsEnabled || nButton != 1 )
	{
		View::MouseDown( cPosition, nButton );
		return;
	}
	// The arrow (or anywhere on a read-only one) opens the list
	if( m->m_bReadOnly || _ArrowRect().DoIntersect( cPosition ) )
	{
		if( m->m_bMenuOpen )
			_CloseMenu();
		else
			OpenMenu();
	}
}

void DropdownMenu::KeyDown( const char *pzString, const char *pzRawString, uint32 nQualifiers )
{
	if( !m->m_bIsEnabled )
	{
		View::KeyDown( pzString, pzRawString, nQualifiers );
		return;
	}
	const bool bOne = pzString[0] != '\0' && pzString[1] == '\0';
	if( ( bOne && ( pzString[0] == VK_ENTER || pzString[0] == ' ' || pzString[0] == VK_DOWN_ARROW ) ) ||
		( GetShortcut() == ShortcutKey( pzRawString, nQualifiers ) ) )
	{
		OpenMenu();
	}
	else if( bOne && pzString[0] == VK_UP_ARROW && m->m_nSelection > 0 )
		SetSelection( m->m_nSelection - 1 );
	else
		View::KeyDown( pzString, pzRawString, nQualifiers );
}

void DropdownMenu::WheelMoved( const Point& cDelta )
{
	if( !m->m_bIsEnabled || m->m_bMenuOpen || m->m_cStringList.empty() )
	{
		View::WheelMoved( cDelta );
		return;
	}
	// The wheel steps through the items without opening the list
	int nNew = m->m_nSelection + ( cDelta.y > 0.0f ? 1 : -1 );
	nNew = std::max( 0, std::min( int( m->m_cStringList.size() ) - 1, nNew ) );
	if( nNew != m->m_nSelection )
		SetSelection( nNew );
}

void DropdownMenu::Activated( bool bIsActive )
{
	Invalidate();
	Flush();
}

void DropdownMenu::SetTabOrder( int nOrder )
{
	if( m->m_bReadOnly )
		View::SetTabOrder( nOrder );
	else
		m->m_pcField->SetTabOrder( nOrder );
}

int DropdownMenu::GetTabOrder() const
{
	return m->m_bReadOnly ? View::GetTabOrder() : m->m_pcField->GetTabOrder();
}

void DropdownMenu::FontChanged( Font* pcNewFont )
{
}

void DropdownMenu::OpenMenu()
{
	if( m->m_bMenuOpen || m->m_cStringList.empty() || GetWindow() == NULL )
		return;

	const bool bSearch = m->m_eSearch == SEARCH_ALWAYS ||
		( m->m_eSearch == SEARCH_AUTO && int( m->m_cStringList.size() ) > SEARCH_THRESHOLD );

	// As wide as the dropdown, or the widest item; as tall as the items,
	// up to MAX_VISIBLE_ROWS of them
	const Rect cBounds = GetBounds();
	float vWidest = 0.0f;
	for( size_t i = 0; i < m->m_cStringList.size(); ++i )
		vWidest = std::max( vWidest, graphics::MeasureText( m->m_cStringList[i], false ).x );
	const float vWidth = ceil( std::max( cBounds.Width() + 1.0f, vWidest + 48.0f + POPUP_PAD * 2.0f ) );

	m->m_pcMenuWindow = new Window( Rect( 0, 0, vWidth - 1.0f, 99.0f ), "dropdown", "dropdown", WND_NO_BORDER | WND_SYSTEM );
	Locker* pcMutex = GetLooper()->GetMutex();
	pcMutex->Lock();
	m->m_pcMenuWindow->SetMutex( pcMutex );

	m->m_pcPopup = new DropdownView( this, Rect( 0, 0, vWidth - 1.0f, 99.0f ), bSearch );
	m->m_pcMenuWindow->AddChild( m->m_pcPopup );

	// The rows' height, from the list
	ItemList* pcList = m->m_pcPopup->GetList();
	float vRow = pcList->GetItemRect( 0 ).Height() + 1.0f;
	if( vRow < 10.0f )
		vRow = 24.0f;
	const int nRows = std::min( MAX_VISIBLE_ROWS, int( m->m_cStringList.size() ) );
	float vHeight = nRows * vRow + POPUP_PAD * 2.0f;
	if( bSearch )
		vHeight += m->m_pcPopup->GetSearch()->GetFrame().Height() + 1.0f + POPUP_PAD;

	// Under the dropdown; above it if there is no room below
	const IPoint cScreen = Desktop().GetResolution();
	Point cPos = ConvertToScreen( Point( cBounds.left, cBounds.bottom + 2.0f ) );
	if( cPos.y + vHeight > cScreen.y )
		cPos.y = ConvertToScreen( Point( cBounds.left, cBounds.top ) ).y - vHeight - 2.0f;
	if( cPos.x + vWidth > cScreen.x )
		cPos.x = cScreen.x - vWidth;
	m->m_pcMenuWindow->SetFrame( Rect( cPos.x, cPos.y, cPos.x + vWidth - 1.0f, cPos.y + vHeight - 1.0f ) );
	m->m_pcPopup->SetFrame( Rect( 0, 0, vWidth - 1.0f, vHeight - 1.0f ) );
	pcList->ScrollToItem( pcList->GetSelected() );

	m->m_pcMenuWindow->SetDefaultWheelView( pcList );
	if( bSearch )
		m->m_pcPopup->GetSearch()->MakeFocus();
	else
		pcList->MakeFocus();
	m->m_bMenuOpen = true;
	m->m_pcMenuWindow->Show();
	m->m_pcMenuWindow->MakeFocus();
	pcMutex->Unlock();
	Invalidate();
	Flush();
}
