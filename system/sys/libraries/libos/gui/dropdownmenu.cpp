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
#include <gui/vectorimage.h>
#include <util/message.h>
#include <util/shortcutkey.h>
#include <util/fuzzystring.h>
#include <graphics/controllook.h>
#include <graphics/graphics.h>
#include <graphics/textmetrics.h>

#include <gui/bitmap.h>
#include <util/looper.h>

#include <math.h>
#include <string.h>
#include <algorithm>
#include <memory>
#include <atheos/threads.h>

using namespace os;

// The arrow's part of the field, and the popup's limits
static const float ARROW_WIDTH = 22.0f;
static const int MAX_VISIBLE_ROWS = 10;
// Lists longer than this get a search field in the popup
static const int SEARCH_THRESHOLD = 7;
static const float POPUP_PAD = 4.0f;
// The search delay with a search provider, by default (milliseconds)
static const int PROVIDER_SEARCH_DELAY = 150;
// Icons in the list, and in a read-only field
static const float LIST_ICON_SIZE = 20.0f;
static const float FIELD_ICON_SIZE = 16.0f;

static const HandlerId FIRST_DROPDOWN_HANDLER = 0x50000000;

// The dropdown whose list is open, if any: opening another closes it
static DropdownMenu* g_pcOpenDropdown = NULL;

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

	virtual void Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics );
	virtual void WindowActivated( bool bIsActive );
	virtual void KeyDown( const char* pzString, const char* pzRawString, uint32 nQualifiers );

	void Filter( const String& cPattern );
	// Filter after the search delay (now, with none)
	void FilterSoon( const String& cPattern );
	// Run a pending delayed filter now
	void FlushFilter();
	// Show the parent's items in m_cMap's order, or cMessage alone
	void ShowRows( bool bSelectCurrent );
	void ShowMessage( const String& cMessage );
	void Choose( bool bFinal );
	void Cancel();
	ItemList* GetList() const { return m_pcList; }
	SearchField* GetSearch() const { return m_pcSearch; }

	DropdownMenu* m_pcParent;
	SearchField* m_pcSearch;
	ItemList* m_pcList;
	VectorItemModel m_cModel;
	std::vector<int> m_cMap;		// a row of the list -> the item's index (-1: a message row)
	bool m_bClosing;
	int32 m_nFilterTimer;			// a delayed Filter(), or -1
	String m_cPendingPattern;
};

}

class DropdownMenu::Private
{
public:
	Private() : m_pcMenuWindow( NULL ), m_pcPopup( NULL ), m_pcField( NULL ), m_pcSelectionMsg( NULL ), m_pcEditMsg( NULL ),
		m_nSelection( -1 ), m_bMenuOpen( false ), m_bClosing( false ), m_bSendIntermediateMsg( false ), m_bIsEnabled( true ), m_bReadOnly( false ),
		m_bHover( false ), m_bPressed( false ), m_nMinChars( 0 ), m_nMaxChars( 0 ), m_eSearch( SEARCH_AUTO ),
		m_nNextId( FIRST_DROPDOWN_HANDLER ), m_nSearchDelay( -1 ), m_nQuery( 0 ), m_pcAlive( std::make_shared<int>( 0 ) ) {}

	// Ask the provider about cQuery; its answer goes to ApplyResults()
	void Search( DropdownMenu* pcOwner, const String& cQuery );
	void ApplyResults( DropdownMenu* pcOwner, int nQuery, const std::vector<ItemData>& cResults );
	int SearchDelay() const
	{
		if( m_nSearchDelay >= 0 )
			return m_nSearchDelay;
		return m_fnProvider ? PROVIDER_SEARCH_DELAY : 0;
	}
	bool HasIcons() const
	{
		for( size_t i = 0; i < m_cItems.size(); ++i )
			if( m_cItems[i].pcIcon != NULL || m_cItems[i].pcImage != NULL )
				return true;
		return false;
	}

	// The item's icon, if the dropdown owns it, goes
	void ReleaseImage( Image* pcImage )
	{
		std::vector<Image*>::iterator i = std::find( m_cOwnedImages.begin(), m_cOwnedImages.end(), pcImage );
		if( pcImage == NULL || i == m_cOwnedImages.end() )
			return;
		m_cOwnedImages.erase( i );
		delete pcImage;
	}
	std::vector<Image*> m_cOwnedImages;	// the Image icons given to the dropdown

	Window*			m_pcMenuWindow;
	DropdownView*	m_pcPopup;
	TextField*		m_pcField;		// the editable field; hidden when read-only
	std::vector<String> m_cStringList;	// the items' titles
	std::vector<ItemData> m_cItems;		// everything else about them, in step
	Message*		m_pcSelectionMsg;
	Message*		m_pcEditMsg;
	int				m_nSelection;
	bool			m_bMenuOpen;
	bool			m_bClosing;		// closed because another list opened; no focus back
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
	int				m_nSearchDelay;	// -1: the default
	SearchProvider	m_fnProvider;
	int				m_nQuery;		// the latest query; older answers are dropped
	std::shared_ptr<int> m_pcAlive;	// gone with the dropdown, for late answers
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
	m_nFilterTimer = -1;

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
	if( pcParent->m->HasIcons() )
		m_pcList->SetIconSize( LIST_ICON_SIZE );

	if( m_pcSearch != NULL )
	{
		m_pcSearch->SetKeyTarget( m_pcList );
		m_pcSearch->on_changed( [this]( const String& cText ) { FilterSoon( cText ); } );
		m_pcSearch->on_cancel( [this]() { Cancel(); } );
		// Escape closes the list at once (the field alone would clear its text first)
		m_pcSearch->on_key_down( [this]( const KeyEvent& sEvent )
		{
			if( sEvent.pzString[0] == VK_ESCAPE && sEvent.pzString[1] == '\0' )
			{
				sEvent.Accept();
				Cancel();
			}
		} );
		m_pcSearch->on_commit( [this]( const String& ) { FlushFilter(); Choose( true ); } );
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
	if( m_nFilterTimer >= 0 && GetLooper() != NULL )
		GetLooper()->RemoveTimer( m_nFilterTimer );
	m_pcList->SetModel( NULL );
}

void DropdownMenu::DropdownView::FilterSoon( const String& cPattern )
{
	const int nDelay = m_pcParent->m->SearchDelay();
	Looper* pcLooper = GetLooper();
	if( m_nFilterTimer >= 0 && pcLooper != NULL )
		pcLooper->RemoveTimer( m_nFilterTimer );
	m_nFilterTimer = -1;
	if( nDelay <= 0 || pcLooper == NULL )
	{
		Filter( cPattern );
		return;
	}
	m_cPendingPattern = cPattern;
	m_nFilterTimer = pcLooper->AddTimer( this, bigtime_t( nDelay ) * 1000LL, true, [this]()
	{
		m_nFilterTimer = -1;
		Filter( m_cPendingPattern );
	} );
}

void DropdownMenu::DropdownView::FlushFilter()
{
	if( m_nFilterTimer < 0 )
		return;
	if( GetLooper() != NULL )
		GetLooper()->RemoveTimer( m_nFilterTimer );
	m_nFilterTimer = -1;
	Filter( m_cPendingPattern );
}


void DropdownMenu::DropdownView::Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics )
{
	graphics::ControlLook::Get()->DrawMenuBackground( cGraphics, this, GetBounds(), 0 );
}

void DropdownMenu::DropdownView::Filter( const String& cPattern )
{
	if( m_pcParent->m->m_fnProvider )
	{
		m_pcParent->m->Search( m_pcParent, cPattern );
		return;
	}
	const std::vector<ItemData>& cItems = m_pcParent->m->m_cItems;
	m_cMap.clear();
	FuzzyString cFuzzy( cPattern );
	if( cFuzzy.IsEmpty() )
	{
		for( size_t i = 0; i < cItems.size(); ++i )
			m_cMap.push_back( int( i ) );
	}
	else
	{
		// The best matches first, without the section headers
		std::vector<FuzzyString::Result> cResults = cFuzzy.Search( m_pcParent->m->m_cStringList );
		for( size_t i = 0; i < cResults.size(); ++i )
			if( cItems[cResults[i].nIndex].eKind == ItemData::ROW )
				m_cMap.push_back( cResults[i].nIndex );
	}
	if( m_cMap.empty() )
		ShowMessage( "No results" );
	else
		ShowRows( cFuzzy.IsEmpty() );
}

void DropdownMenu::DropdownView::ShowRows( bool bSelectCurrent )
{
	const std::vector<ItemData>& cItems = m_pcParent->m->m_cItems;
	std::vector<ItemData> cRows;
	for( size_t i = 0; i < m_cMap.size(); ++i )
		cRows.push_back( cItems[m_cMap[i]] );
	m_cModel.Assign( cRows );

	// Select the current item when it's there, else the first row that can be
	ItemIndex nRow = -1;
	for( size_t i = 0; i < m_cMap.size(); ++i )
	{
		if( cItems[m_cMap[i]].eKind != ItemData::ROW || !cItems[m_cMap[i]].bEnabled )
			continue;
		if( nRow < 0 )
			nRow = ItemIndex( i );
		if( bSelectCurrent && m_cMap[i] == m_pcParent->m->m_nSelection )
		{
			nRow = ItemIndex( i );
			break;
		}
	}
	if( nRow >= 0 )
	{
		m_bClosing = true;		// no intermediate message for this
		m_pcList->Select( nRow );
		m_bClosing = false;
		m_pcList->ScrollToItem( nRow );
	}
}

void DropdownMenu::DropdownView::ShowMessage( const String& cMessage )
{
	m_cMap.assign( 1, -1 );
	ItemData sRow;
	sRow.cTitle = cMessage;
	sRow.bEnabled = false;
	std::vector<ItemData> cRows( 1, sRow );
	m_cModel.Assign( cRows );
}

void DropdownMenu::DropdownView::Choose( bool bFinal )
{
	if( m_bClosing )
		return;
	const ItemIndex nRow = m_pcList->GetSelected();
	if( nRow < 0 || nRow >= ItemIndex( m_cMap.size() ) )
	{
		// Enter on "Searching..." waits; elsewhere, nothing to choose closes
		if( bFinal && !( m_cMap.size() == 1 && m_cMap[0] < 0 ) )
			Cancel();
		return;
	}
	if( m_cMap[nRow] < 0 )
		return;
	if( bFinal )
		m_bClosing = true;
	// The choice is made on the dropdown's own window's thread: the
	// handlers it calls change that window's views.  The popup shares
	// that window's lock, but from the popup's thread (a click or a key in
	// the list) the choice goes there as a message.
	Window* pcWindow = m_pcParent->GetWindow();
	Window* pcPopupWindow = m_pcParent->m->m_pcMenuWindow;
	if( pcWindow != NULL && pcPopupWindow != NULL && pcPopupWindow != pcWindow &&
	    get_thread_id( NULL ) == pcPopupWindow->GetThread() )
	{
		Message cMsg( ID_CHOSEN );
		cMsg.AddInt32( "item", m_cMap[nRow] );
		cMsg.AddBool( "final", bFinal );
		pcWindow->PostMessage( &cMsg, m_pcParent );
		return;
	}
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
	if( g_pcOpenDropdown == this )
		g_pcOpenDropdown = NULL;
	delete m->m_pcSelectionMsg;
	delete m->m_pcEditMsg;
	for( size_t i = 0; i < m->m_cOwnedImages.size(); ++i )
		delete m->m_cOwnedImages[i];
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
	if( nItem < 0 || nItem >= int( m->m_cStringList.size() ) || m->m_cItems[nItem].eKind != ItemData::ROW )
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
	InsertItem( m->m_cStringList.size(), cString, (Bitmap*)NULL );
}

void DropdownMenu::InsertItem( int nPosition, const String & cString )
{
	InsertItem( nPosition, cString, (Bitmap*)NULL );
}

void DropdownMenu::AppendItem( const String& cTitle, Bitmap* pcIcon, const String& cSubtitle )
{
	InsertItem( m->m_cStringList.size(), cTitle, pcIcon, cSubtitle );
}

void DropdownMenu::InsertItem( int nPosition, const String& cTitle, Bitmap* pcIcon, const String& cSubtitle )
{
	ItemData sItem;
	sItem.cTitle = cTitle;
	sItem.cSubtitle = cSubtitle;
	sItem.pcIcon = pcIcon;
	if( nPosition < 0 || nPosition > int( m->m_cStringList.size() ) )
		nPosition = m->m_cStringList.size();
	m->m_cStringList.insert( m->m_cStringList.begin() + nPosition, cTitle );
	m->m_cItems.insert( m->m_cItems.begin() + nPosition, sItem );
	if( m->m_nSelection >= nPosition )
		m->m_nSelection++;
}

void DropdownMenu::AppendItem( const String& cTitle, Image* pcIcon, const String& cSubtitle )
{
	InsertItem( m->m_cStringList.size(), cTitle, pcIcon, cSubtitle );
}

void DropdownMenu::InsertItem( int nPosition, const String& cTitle, Image* pcIcon, const String& cSubtitle )
{
	if( nPosition < 0 || nPosition > int( m->m_cStringList.size() ) )
		nPosition = m->m_cStringList.size();
	InsertItem( nPosition, cTitle, (Bitmap*)NULL, cSubtitle );
	m->m_cItems[nPosition].pcImage = pcIcon;
	if( pcIcon != NULL )
		m->m_cOwnedImages.push_back( pcIcon );
}

// A theme icon name, or a path to an SVG
static Image* icon_from_string( const String& cIcon )
{
	if( cIcon.empty() )
		return NULL;
	if( strchr( cIcon.c_str(), '/' ) != NULL )
		return VectorImage::Load( cIcon );
	return VectorImage::FromTheme( cIcon );
}

void DropdownMenu::AppendItem( const String& cTitle, const String& cIcon, const String& cSubtitle )
{
	InsertItem( m->m_cStringList.size(), cTitle, icon_from_string( cIcon ), cSubtitle );
}

void DropdownMenu::InsertItem( int nPosition, const String& cTitle, const String& cIcon, const String& cSubtitle )
{
	InsertItem( nPosition, cTitle, icon_from_string( cIcon ), cSubtitle );
}

void DropdownMenu::AppendItem( const ItemData& sItem )
{
	m->m_cStringList.push_back( sItem.cTitle );
	m->m_cItems.push_back( sItem );
}

const ItemData& DropdownMenu::GetItemData( int nItem ) const
{
	static ItemData sEmpty;
	if( nItem < 0 || nItem >= int( m->m_cItems.size() ) )
		return sEmpty;
	return m->m_cItems[nItem];
}

void DropdownMenu::SetItemIcon( int nItem, Bitmap* pcIcon )
{
	if( nItem < 0 || nItem >= int( m->m_cItems.size() ) )
		return;
	m->m_cItems[nItem].pcIcon = pcIcon;
	if( nItem == m->m_nSelection )
	{
		Invalidate();
		Flush();
	}
}

void DropdownMenu::SetItemIcon( int nItem, Image* pcIcon )
{
	if( nItem < 0 || nItem >= int( m->m_cItems.size() ) )
	{
		delete pcIcon;
		return;
	}
	if( m->m_cItems[nItem].pcImage != pcIcon )
		m->ReleaseImage( m->m_cItems[nItem].pcImage );
	m->m_cItems[nItem].pcImage = pcIcon;
	if( pcIcon != NULL && std::find( m->m_cOwnedImages.begin(), m->m_cOwnedImages.end(), pcIcon ) == m->m_cOwnedImages.end() )
		m->m_cOwnedImages.push_back( pcIcon );
	if( nItem == m->m_nSelection )
	{
		Invalidate();
		Flush();
	}
}

void DropdownMenu::SetItemIcon( int nItem, const String& cIcon )
{
	SetItemIcon( nItem, icon_from_string( cIcon ) );
}

void DropdownMenu::SetSearchDelay( int nMilliseconds )
{
	m->m_nSearchDelay = std::max( 0, nMilliseconds );
}

int DropdownMenu::GetSearchDelay() const
{
	return m->SearchDelay();
}

void DropdownMenu::SetSearchProvider( SearchProvider fnProvider )
{
	m->m_fnProvider = fnProvider;
	m->m_nQuery++;		// Answers to the old provider are stale
}

bool DropdownMenu::HasSearchProvider() const
{
	return bool( m->m_fnProvider );
}

void DropdownMenu::Private::Search( DropdownMenu* pcOwner, const String& cQuery )
{
	const int nQuery = ++m_nQuery;
	if( m_pcPopup != NULL )
		m_pcPopup->ShowMessage( "Searching..." );

	// An answer during the call, on this thread, is applied at once; any
	// other goes through the dropdown's looper, if the dropdown is still there
	std::weak_ptr<int> pcAlive = m_pcAlive;
	Looper* pcLooper = pcOwner->GetLooper();
	std::shared_ptr<bool> pbInCall = std::make_shared<bool>( true );
	const thread_id nCaller = get_thread_id( NULL );
	SearchReply fnReply = [pcOwner, pcLooper, pcAlive, pbInCall, nCaller, nQuery]( const std::vector<ItemData>& cResults )
	{
		if( *pbInCall && get_thread_id( NULL ) == nCaller )
		{
			pcOwner->m->ApplyResults( pcOwner, nQuery, cResults );
			return;
		}
		if( pcLooper == NULL )
			return;
		std::vector<ItemData> cCopy( cResults );
		pcLooper->Post( [pcOwner, pcAlive, nQuery, cCopy]()
		{
			if( pcAlive.lock() )
				pcOwner->m->ApplyResults( pcOwner, nQuery, cCopy );
		} );
	};
	m_fnProvider( cQuery, fnReply );
	*pbInCall = false;
}

void DropdownMenu::Private::ApplyResults( DropdownMenu* pcOwner, int nQuery, const std::vector<ItemData>& cResults )
{
	if( nQuery != m_nQuery )
		return;		// A newer query is out
	m_cItems = cResults;
	m_cStringList.clear();
	for( size_t i = 0; i < m_cItems.size(); ++i )
		m_cStringList.push_back( m_cItems[i].cTitle );
	// The selection stays if the current text is still an item
	m_nSelection = -1;
	for( size_t i = 0; i < m_cStringList.size(); ++i )
		if( m_cStringList[i] == m_cText )
			m_nSelection = int( i );
	if( m_pcPopup == NULL )
		return;
	if( HasIcons() )
		m_pcPopup->GetList()->SetIconSize( LIST_ICON_SIZE );
	m_pcPopup->m_cMap.clear();
	for( size_t i = 0; i < m_cItems.size(); ++i )
		m_pcPopup->m_cMap.push_back( int( i ) );
	if( m_cItems.empty() )
		m_pcPopup->ShowMessage( "No results" );
	else
		m_pcPopup->ShowRows( false );
	m_pcPopup->Flush();
}

bool DropdownMenu::DeleteItem( int nPosition )
{
	if( nPosition < 0 || nPosition >= int( m->m_cStringList.size() ) )
		return false;
	m->m_cStringList.erase( m->m_cStringList.begin() + nPosition );
	m->ReleaseImage( m->m_cItems[nPosition].pcImage );
	m->m_cItems.erase( m->m_cItems.begin() + nPosition );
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
	for( size_t i = 0; i < m->m_cItems.size(); ++i )
		m->ReleaseImage( m->m_cItems[i].pcImage );
	m->m_cStringList.clear();
	m->m_cItems.clear();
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
	if( nItem < 0 || nItem >= int( m->m_cStringList.size() ) || m->m_cItems[nItem].eKind != ItemData::ROW )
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
		case ID_CHOSEN:
		{
			int32 nItem = -1;
			bool bFinal = false;
			pcMessage->FindInt32( "item", &nItem );
			pcMessage->FindBool( "final", &bFinal );
			_Chosen( nItem, bFinal );
			break;
		}
		case ID_MENU_CLOSED:
			if( m->m_pcMenuWindow != NULL )
			{
				m->m_pcMenuWindow->PostMessage( M_QUIT );
				m->m_pcMenuWindow = NULL;
				m->m_pcPopup = NULL;
			}
			m->m_bMenuOpen = false;
			if( g_pcOpenDropdown == this )
				g_pcOpenDropdown = NULL;
			// Focus goes back to the field, unless another list took over
			if( !m->m_bClosing )
			{
				if( !m->m_bReadOnly )
					m->m_pcField->MakeFocus();
				else
					MakeFocus();
			}
			m->m_bClosing = false;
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
	if( m->m_bReadOnly && m->HasIcons() )
		vWidest += FIELD_ICON_SIZE + 6.0f;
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
	// A list that is closing because another opened looks closed already
	const bool bOpen = m->m_bMenuOpen && !m->m_bClosing;
	if( bOpen )
		nState |= graphics::ControlLook::STATE_ACTIVE;
	if( HasFocus() || m->m_pcField->HasFocus() || bOpen )
		nState |= graphics::ControlLook::STATE_FOCUSED;
	if( GetWindow() != NULL && !GetWindow()->IsActive() )
		nState |= graphics::ControlLook::STATE_INACTIVE_WINDOW;
	return nState;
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
		// The chosen item's icon before its text: its Image (a VectorImage
		// in the label's colour), else its Bitmap
		const ItemData* psChosen = ( m->m_nSelection >= 0 && m->m_nSelection < int( m->m_cItems.size() ) &&
					     m->m_cItems[m->m_nSelection].cTitle == m->m_cText ) ? &m->m_cItems[m->m_nSelection] : NULL;
		if( psChosen != NULL && ( psChosen->pcImage != NULL || psChosen->pcIcon != NULL ) )
		{
			const float y = floor( cText.top + ( cText.Height() + 1.0f - FIELD_ICON_SIZE ) / 2.0f );
			const Rect cIcon( cText.left, y, cText.left + FIELD_ICON_SIZE - 1.0f, y + FIELD_ICON_SIZE - 1.0f );
			if( psChosen->pcImage != NULL )
				pcLook->DrawIcon( cGraphics, this, psChosen->pcImage, cIcon, nState & graphics::ControlLook::STATE_DISABLED );
			else
				cGraphics.DrawBitmap( psChosen->pcIcon, psChosen->pcIcon->GetBounds(), cIcon );
			cText.left += FIELD_ICON_SIZE + 6.0f;
		}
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
	const int nStep = cDelta.y > 0.0f ? 1 : -1;
	int nNew = m->m_nSelection + nStep;
	while( nNew >= 0 && nNew < int( m->m_cItems.size() ) && m->m_cItems[nNew].eKind != ItemData::ROW )
		nNew += nStep;
	if( nNew < 0 || nNew >= int( m->m_cItems.size() ) )
		return;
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
	if( m->m_bMenuOpen || GetWindow() == NULL || ( m->m_cStringList.empty() && !m->m_fnProvider ) )
		return;
	// One list open at a time
	if( g_pcOpenDropdown != NULL && g_pcOpenDropdown != this )
	{
		DropdownMenu* pcOther = g_pcOpenDropdown;
		pcOther->m->m_bClosing = pcOther->m->m_pcMenuWindow != NULL;
		pcOther->_CloseMenu();
		pcOther->Invalidate();
		pcOther->Flush();
	}
	g_pcOpenDropdown = this;

	const bool bSearch = m->m_fnProvider || m->m_eSearch == SEARCH_ALWAYS ||
		( m->m_eSearch == SEARCH_AUTO && int( m->m_cStringList.size() ) > SEARCH_THRESHOLD );

	// As wide as the dropdown, or the widest item; as tall as the items,
	// up to MAX_VISIBLE_ROWS of them
	const Rect cBounds = GetBounds();
	float vWidest = 0.0f;
	for( size_t i = 0; i < m->m_cStringList.size(); ++i )
		vWidest = std::max( vWidest, graphics::MeasureText( m->m_cStringList[i], false ).x );
	if( m->HasIcons() )
		vWidest += LIST_ICON_SIZE + 8.0f;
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
	// A provider's answers can grow: room for a few at least
	int nRows = std::min( MAX_VISIBLE_ROWS, int( m->m_cStringList.size() ) );
	if( m->m_fnProvider )
		nRows = std::max( nRows, 6 );
	nRows = std::max( nRows, 1 );
	float vHeight = nRows * vRow + POPUP_PAD * 2.0f;
	if( bSearch )
		vHeight += m->m_pcPopup->GetSearch()->GetFrame().Height() + 1.0f + POPUP_PAD;

	// Under the dropdown; above it if it fits there and not below; else on
	// the roomier side, cut to fit the screen (the list scrolls)
	const IPoint cScreen = Desktop().GetResolution();
	const float vBelow = ConvertToScreen( Point( cBounds.left, cBounds.bottom + 2.0f ) ).y;
	const float vAbove = ConvertToScreen( Point( cBounds.left, cBounds.top - 2.0f ) ).y;
	const float vRoomBelow = cScreen.y - vBelow - 4.0f;
	const float vRoomAbove = vAbove - 4.0f;
	if( vHeight > vRoomBelow && vHeight > vRoomAbove )
		vHeight = std::max( vRow * 2.0f, std::max( vRoomBelow, vRoomAbove ) );
	Point cPos( ConvertToScreen( Point( cBounds.left, 0.0f ) ).x, vBelow );
	if( vHeight > vRoomBelow && vRoomAbove > vRoomBelow )
		cPos.y = vAbove - vHeight;
	cPos.y = std::max( 0.0f, cPos.y );
	if( cPos.x + vWidth > cScreen.x )
		cPos.x = cScreen.x - vWidth;
	cPos.x = std::max( 0.0f, cPos.x );
	m->m_pcMenuWindow->SetFrame( Rect( cPos.x, cPos.y, cPos.x + vWidth - 1.0f, cPos.y + vHeight - 1.0f ) );
	m->m_pcPopup->SetFrame( Rect( 0, 0, vWidth - 1.0f, vHeight - 1.0f ) );
	pcList->ScrollToItem( pcList->GetSelected() );

	m->m_pcMenuWindow->SetDefaultWheelView( pcList );
	if( bSearch )
		m->m_pcPopup->GetSearch()->MakeFocus();
	else
		pcList->MakeFocus();
	m->m_bMenuOpen = true;
	m->m_bClosing = false;
	m->m_pcMenuWindow->Show();
	m->m_pcMenuWindow->MakeFocus();
	pcMutex->Unlock();
	Invalidate();
	Flush();
}
