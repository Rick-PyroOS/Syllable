/*  libos - os::ToolBar: actions, overflow, grips (toolbar bands)
 *  Copyright (C) 2002 Henrik Isaksson; the Pyro team
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 */

#include <algorithm>
#include <set>
#include <gui/toolbar.h>
#include <gui/toolbarhost.h>
#include <gui/button.h>
#include <gui/action.h>
#include <gui/menu.h>
#include <gui/checkmenu.h>
#include <gui/popupmenu.h>
#include <gui/separator.h>
#include <gui/window.h>
#include <util/message.h>
#include <graphics/controllook.h>
#include <graphics/graphics.h>

using namespace os;

namespace
{

// Spacing, in pixels: round the items (along the bar, across it), between them
const float BORDER_ALONG = 3.0f;
const float BORDER_ACROSS = 2.0f;
const float GAP = 2.0f;
const float CHEVRON = 14.0f;
const float SPLIT_ARROW = 13.0f;

enum { M_TOGGLE_ITEM = 0x7e570200 };

enum ItemKind { KIND_BUTTON, KIND_SPLIT, KIND_SEPARATOR, KIND_POPUP, KIND_WIDGET };

struct Item
{
	View* pcView;
	ItemKind eKind;
	ToolBar::ToolBarObjectMode eMode;
	float vWeight;
	float vWidth;		// a widget's set width, else 0
	bool bPlaced;		// laid out (not overflowed, not hidden)
	bool bHiddenByUs;	// we called Hide() on it
};

void show_view( View* pcView, bool& bHiddenByUs, bool bShow )
{
	if( bShow == !bHiddenByUs )
		return;
	pcView->Show( bShow );
	bHiddenByUs = !bShow;
}

}

namespace os_priv
{

/** The handle a toolbar is dragged by */
class ToolBarGrip : public View
{
public:
	ToolBarGrip( ToolBar* pcBar ) : View( Rect(), "__tb_grip", CF_FOLLOW_NONE, WID_WILL_DRAW )
	{
		m_pcBar = pcBar;
		m_bDragging = false;
		m_bHover = false;
	}
	virtual void Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics )
	{
		graphics::ControlLook* pcLook = graphics::ControlLook::Get();
		pcLook->DrawBackground( cGraphics, this, GetBounds(), 0 );
		uint32 nState = 0;
		if( m_bHover )
			nState |= graphics::ControlLook::STATE_HOVER;
		if( m_bDragging )
			nState |= graphics::ControlLook::STATE_ACTIVE;
		pcLook->DrawToolBarGrip( cGraphics, this, GetBounds(), m_pcBar->GetOrientation(), nState );
	}
	virtual void MouseDown( const Point& cPosition, uint32 nButtons )
	{
		if( nButtons != 1 )
		{
			m_pcBar->MouseDown( ConvertToParent( cPosition ), nButtons );
			return;
		}
		if( m_pcBar->GetHost() == NULL )
			return;
		MakeFocus();
		m_bDragging = true;
		m_cGrab = ConvertToParent( cPosition );
		Invalidate();
		Flush();
	}
	virtual void MouseMove( const Point& cNewPos, int nCode, uint32 nButtons, Message* pcData )
	{
		const bool bOver = nCode == MOUSE_ENTERED || nCode == MOUSE_INSIDE;
		if( bOver != m_bHover )
		{
			m_bHover = bOver;
			Invalidate();
			Flush();
		}
		if( m_bDragging )
		{
			if( nButtons & 1 )
			{
				ToolBarHost::_Drag( m_pcBar, ConvertToScreen( cNewPos ), m_cGrab );
				// A move to another host takes the focus away
				if( m_bDragging && !HasFocus() && GetWindow() != NULL )
					MakeFocus();
			}
			else
				MouseUp( cNewPos, 1, NULL );	// The release went elsewhere
		}
		View::MouseMove( cNewPos, nCode, nButtons, pcData );
	}
	virtual void MouseUp( const Point& cPosition, uint32 nButtons, Message* pcData )
	{
		if( m_bDragging )
		{
			m_bDragging = false;
			Invalidate();
			Flush();
			if( m_pcBar->GetHost() != NULL )
				m_pcBar->GetHost()->_Changed( true );
			return;
		}
		View::MouseUp( cPosition, nButtons, pcData );
	}
private:
	friend class os::ToolBarHost;
	ToolBar* m_pcBar;
	Point m_cGrab;
	bool m_bDragging;
	bool m_bHover;
};

/** The chevron that opens the overflow menu, or a split button's arrow */
class ToolBarMenuButton : public View
{
public:
	enum Kind { KIND_OVERFLOW, KIND_ARROW };
	ToolBarMenuButton( const String& cName, Kind eKind, std::function<void()> fnOpen )
		: View( Rect(), cName, CF_FOLLOW_NONE, WID_WILL_DRAW )
	{
		m_eKind = eKind;
		m_fnOpen = fnOpen;
		m_bHover = false;
		m_eOrientation = HORIZONTAL;
	}
	void SetOrientation( orientation eOrientation )
	{
		m_eOrientation = eOrientation;
		Invalidate();
	}
	virtual void Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics )
	{
		graphics::ControlLook* pcLook = graphics::ControlLook::Get();
		pcLook->DrawBackground( cGraphics, this, GetBounds(), 0 );
		uint32 nState = m_bHover ? graphics::ControlLook::STATE_HOVER : 0;
		if( m_eKind == KIND_OVERFLOW )
			pcLook->DrawToolBarOverflow( cGraphics, this, GetBounds(), m_eOrientation, nState );
		else
			pcLook->DrawToolBarSplitArrow( cGraphics, this, GetBounds(), nState );
	}
	virtual void MouseMove( const Point& cNewPos, int nCode, uint32 nButtons, Message* pcData )
	{
		const bool bOver = nCode == MOUSE_ENTERED || nCode == MOUSE_INSIDE;
		if( bOver != m_bHover )
		{
			m_bHover = bOver;
			Invalidate();
			Flush();
		}
		View::MouseMove( cNewPos, nCode, nButtons, pcData );
	}
	virtual void MouseDown( const Point& cPosition, uint32 nButtons )
	{
		if( nButtons == 1 && m_fnOpen )
			m_fnOpen();
		else
			View::MouseDown( cPosition, nButtons );
	}
private:
	Kind m_eKind;
	std::function<void()> m_fnOpen;
	bool m_bHover;
	orientation m_eOrientation;
};

/** An action's button and an arrow that opens a menu */
class ToolBarSplitButton : public View
{
public:
	ToolBarSplitButton( Action* pcAction, Menu* pcMenu )
		: View( Rect(), pcAction->GetName(), CF_FOLLOW_NONE, WID_WILL_DRAW )
	{
		m_pcMenu = pcMenu;
		m_pcButton = pcAction->AsButton();
		m_pcArrow = new ToolBarMenuButton( "__tb_split_arrow", ToolBarMenuButton::KIND_ARROW, [this]() { _Open(); } );
		AddChild( m_pcButton );
		AddChild( m_pcArrow );
	}
	~ToolBarSplitButton()
	{
		delete m_pcMenu;
	}
	Button* GetButton() const { return m_pcButton; }
	Menu* GetMenu() const { return m_pcMenu; }
	virtual Point GetPreferredSize( bool bLargest ) const
	{
		Point cSize = m_pcButton->GetPreferredSize( false );
		if( bLargest )
			return Point( COORD_MAX, COORD_MAX );
		return Point( cSize.x + SPLIT_ARROW, cSize.y );
	}
	virtual void FrameSized( const Point& cDelta )
	{
		_Layout();
		View::FrameSized( cDelta );
	}
	virtual void AttachedToWindow()
	{
		_Layout();
		View::AttachedToWindow();
	}
	virtual void Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics )
	{
		graphics::ControlLook::Get()->DrawBackground( cGraphics, this, GetBounds(), 0 );
	}
private:
	void _Layout()
	{
		Rect cBounds = GetBounds();
		m_pcButton->SetFrame( Rect( cBounds.left, cBounds.top, cBounds.right - SPLIT_ARROW, cBounds.bottom ) );
		m_pcArrow->SetFrame( Rect( cBounds.right - SPLIT_ARROW + 1.0f, cBounds.top, cBounds.right, cBounds.bottom ) );
	}
	void _Open()
	{
		if( m_pcMenu == NULL || m_pcMenu->GetWindow() != NULL )
			return;
		if( GetWindow() != NULL )
			m_pcMenu->SetTargetForItems( GetWindow() );
		m_pcMenu->Open( ConvertToScreen( Point( 0.0f, GetBounds().bottom + 1.0f ) ) );
	}
	Button* m_pcButton;
	ToolBarMenuButton* m_pcArrow;
	Menu* m_pcMenu;
};

}

using namespace os_priv;

/** \internal */
class ToolBar::Private
{
public:
	Private()
	{
		m_eOrientation = HORIZONTAL;
		m_eStyle = BUTTONS_TEXT_UNDER_ICON;
		m_vIconSize = 16.0f;
		m_bMovable = true;
		m_pcHost = NULL;
		m_pcGrip = NULL;
		m_pcChevron = NULL;
		m_bGripHidden = false;
		m_bChevronHidden = false;
		m_pcOverflowMenu = NULL;
		m_bLayingOut = false;
	}
	~Private()
	{
		delete m_pcOverflowMenu;
		for( size_t i = 0; i < m_cOwnedActions.size(); ++i )
			delete m_cOwnedActions[i];
	}

	std::vector<Item> m_cItems;
	std::vector<Action*> m_cOwnedActions;	// AddAction( label, ... )'s
	std::set<String> m_cHidden;				// items the user hid, by name
	String m_cTitle;
	orientation m_eOrientation;
	ButtonStyle m_eStyle;
	float m_vIconSize;
	bool m_bMovable;
	ToolBarHost* m_pcHost;
	ToolBarGrip* m_pcGrip;
	ToolBarMenuButton* m_pcChevron;
	bool m_bGripHidden;
	bool m_bChevronHidden;
	Menu* m_pcOverflowMenu;
	bool m_bLayingOut;

	bool HasGrip() const { return m_pcHost != NULL && m_bMovable; }
	bool HasChevronAlways() const { return false; }
	bool IsVertical() const { return m_eOrientation == VERTICAL; }
	float Along( const Point& p ) const { return IsVertical() ? p.y : p.x; }
	float Across( const Point& p ) const { return IsVertical() ? p.x : p.y; }
	// A rect from positions along and across the bar
	Rect MakeRect( float vAlong, float vAcross, float vLength, float vThickness ) const
	{
		if( IsVertical() )
			return Rect( vAcross, vAlong, vAcross + vThickness - 1.0f, vAlong + vLength - 1.0f );
		return Rect( vAlong, vAcross, vAlong + vLength - 1.0f, vAcross + vThickness - 1.0f );
	}
	float GripSize( View* pcView ) const
	{
		return graphics::ControlLook::Get()->GetToolBarGripSize( pcView );
	}
};

static Action* item_action( const Item& sItem )
{
	if( sItem.eKind == KIND_BUTTON )
		return Action::FromMessage( static_cast<Button*>( sItem.pcView )->GetMessage() );
	if( sItem.eKind == KIND_SPLIT )
		return Action::FromMessage( static_cast<ToolBarSplitButton*>( sItem.pcView )->GetButton()->GetMessage() );
	return NULL;
}

/** Constructor
 * \par 	Description:
 * \param	cFrame The frame rectangle in the parents coordinate system.
 * \param	cName The logical name of the view.
 * \param	nResizeMask Flags defining how the view's frame rectangle is
 *		affected if the parent view is resized.
 * \param	nFlags Various flags to control the view's behaviour.
 * \author Henrik Isaksson (henrik@isaksson.tk)
 *****************************************************************************/
ToolBar::ToolBar( const Rect& cFrame, const String& cName, uint32 nResizeMask, uint32 nFlags )
	: View( cFrame, cName, nResizeMask, ( nFlags | WID_WILL_DRAW | WID_FULL_UPDATE_ON_RESIZE ) & ~WID_CLEAR_BACKGROUND )
{
	_Init();
}

ToolBar::ToolBar( const String& cName, const String& cTitle )
	: View( Rect( 0, 0, 1, 1 ), cName, CF_FOLLOW_NONE, WID_WILL_DRAW | WID_FULL_UPDATE_ON_RESIZE )
{
	_Init();
	m->m_cTitle = cTitle;
}

void ToolBar::_Init()
{
	m = new Private;
	m->m_cTitle = GetName();
	m->m_pcGrip = new ToolBarGrip( this );
	m->m_pcChevron = new ToolBarMenuButton( "__tb_overflow", ToolBarMenuButton::KIND_OVERFLOW, [this]() { _OpenOverflow(); } );
	View::AddChild( m->m_pcGrip );
	View::AddChild( m->m_pcChevron );
	show_view( m->m_pcGrip, m->m_bGripHidden, false );
	show_view( m->m_pcChevron, m->m_bChevronHidden, false );
	m->m_pcChevron->SetToolTip( "More" );
}

ToolBar::~ToolBar()
{
	delete m;
}

/** A flat button for pcAction (Action::AsButton()), which follows it.
 * \par Description:
 *	The toolbar doesn't own pcAction: it is usually the window's
 *	(Window::AddAction()), and may be in its menus too.
 * \sa AddSeparator(), AddPopupMenu(), Window::BuildToolBar()
 *****************************************************************************/
View* ToolBar::AddAction( Action* pcAction )
{
	return AddChild( pcAction->AsButton(), TB_FIXED_WIDTH );
}

View* ToolBar::AddAction( Action* pcAction, Menu* pcMenu )
{
	ToolBarSplitButton* pcSplit = new ToolBarSplitButton( pcAction, pcMenu );
	Item sItem = { pcSplit, KIND_SPLIT, TB_FIXED_WIDTH, 0.0f, 0.0f, true, false };
	m->m_cItems.push_back( sItem );
	View::AddChild( pcSplit );
	_StyleItem( int( m->m_cItems.size() ) - 1 );
	_Changed();
	return pcSplit;
}

/** A new action, owned by the toolbar, whose button sends pcMsg to the
 *  window.  cIcon is a theme icon name or an SVG file's path. */
Action* ToolBar::AddAction( const String& cLabel, const String& cIcon, Message* pcMsg )
{
	Action* pcAction = new Action( "toolbar", cLabel, cLabel, pcMsg );
	pcAction->SetIcon( cIcon );
	m->m_cOwnedActions.push_back( pcAction );
	AddAction( pcAction );
	return pcAction;
}

/** A new action, owned by the toolbar, that calls fnHandler */
Action* ToolBar::AddAction( const String& cLabel, const String& cIcon, std::function<void( Action& )> fnHandler )
{
	Action* pcAction = new Action( "toolbar", cLabel, cLabel, ( Message* )NULL );
	pcAction->SetIcon( cIcon ).SetHandler( fnHandler );
	m->m_cOwnedActions.push_back( pcAction );
	AddAction( pcAction );
	return pcAction;
}

std::vector<Action*> ToolBar::GetActions() const
{
	std::vector<Action*> cActions;
	for( size_t i = 0; i < m->m_cItems.size(); ++i )
	{
		Action* pcAction = item_action( m->m_cItems[i] );
		if( pcAction != NULL )
			cActions.push_back( pcAction );
	}
	return cActions;
}

/** Add PopupMenu to ToolBar
 * \param	cName A name that can be used to find this object.
 * \param	cText The text to display in the button.
 * \param	pcIcon Icon to show above the text (or null for no icon).
 * \param	pcMenu Menu to display.
 * \author Henrik Isaksson (henrik@isaksson.tk)
 *****************************************************************************/
View* ToolBar::AddPopupMenu( const String& cName, const String& cText, Image* pcIcon, Menu* pcMenu )
{
	PopupMenu* pcButton = new PopupMenu( Rect(), cName, cText, pcMenu, pcIcon );
	return AddChild( pcButton, TB_FIXED_WIDTH );
}

/** A line between groups of items; one before the overflow is left out */
View* ToolBar::AddSeparator( const String& cName )
{
	Separator* pcSeparator = new Separator( Rect(), cName, m->IsVertical() ? HORIZONTAL : VERTICAL );
	return AddChild( pcSeparator, TB_FIXED_WIDTH );
}

View* ToolBar::AddWidget( View* pcWidget, float vWidth, ToolBarObjectMode eMode )
{
	View* pcView = AddChild( pcWidget, eMode );
	m->m_cItems.back().vWidth = vWidth;
	_Changed();
	return pcView;
}

/** Add View to ToolBar
 * \par 	Description:
 * Any view: a button sending an action (Action::AsButton()) is styled
 * as the toolbar's buttons are.
 * \param	pcView View to add.
 * \param	eMode TB_FIXED_WIDTH or TB_FREE_WIDTH
 * \param	vWeight Its share of the space left over, with TB_FREE_WIDTH
 * \author Henrik Isaksson (henrik@isaksson.tk)
 *****************************************************************************/
View* ToolBar::AddChild( View* pcView, ToolBarObjectMode eMode, float vWeight )
{
	ItemKind eKind = KIND_WIDGET;
	if( dynamic_cast<Separator*>( pcView ) != NULL )
		eKind = KIND_SEPARATOR;
	else if( dynamic_cast<PopupMenu*>( pcView ) != NULL )
		eKind = KIND_POPUP;
	else if( Button* pcButton = dynamic_cast<Button*>( pcView ) )
	{
		if( Action::FromMessage( pcButton->GetMessage() ) != NULL )
			eKind = KIND_BUTTON;
	}
	else if( dynamic_cast<ToolBarSplitButton*>( pcView ) != NULL )
		eKind = KIND_SPLIT;
	pcView->SetResizeMask( CF_FOLLOW_NONE );
	Item sItem = { pcView, eKind, eMode, vWeight, 0.0f, true, false };
	m->m_cItems.push_back( sItem );
	View::AddChild( pcView );
	_StyleItem( int( m->m_cItems.size() ) - 1 );
	_Changed();
	return pcView;
}

void ToolBar::RemoveItem( View* pcView )
{
	for( size_t i = 0; i < m->m_cItems.size(); ++i )
	{
		if( m->m_cItems[i].pcView == pcView )
		{
			if( m->m_cItems[i].bHiddenByUs )
				pcView->Show( true );
			m->m_cItems.erase( m->m_cItems.begin() + i );
			View::RemoveChild( pcView );
			_Changed();
			return;
		}
	}
}

int ToolBar::GetItemCount() const
{
	return int( m->m_cItems.size() );
}

View* ToolBar::GetItemAt( int nIndex ) const
{
	if( nIndex < 0 || nIndex >= int( m->m_cItems.size() ) )
		return NULL;
	return m->m_cItems[nIndex].pcView;
}

View* ToolBar::FindItem( const String& cName ) const
{
	for( size_t i = 0; i < m->m_cItems.size(); ++i )
		if( m->m_cItems[i].pcView->GetName() == cName )
			return m->m_cItems[i].pcView;
	return NULL;
}

void ToolBar::SetItemShown( const String& cName, bool bShown )
{
	if( bShown == IsItemShown( cName ) )
		return;
	if( bShown )
		m->m_cHidden.erase( cName );
	else
		m->m_cHidden.insert( cName );
	_Changed();
	if( m->m_pcHost != NULL )
		m->m_pcHost->_Changed( true );
}

bool ToolBar::IsItemShown( const String& cName ) const
{
	return m->m_cHidden.find( cName ) == m->m_cHidden.end();
}

std::vector<View*> ToolBar::GetOverflowItems() const
{
	std::vector<View*> cItems;
	for( size_t i = 0; i < m->m_cItems.size(); ++i )
	{
		const Item& sItem = m->m_cItems[i];
		if( !sItem.bPlaced && IsItemShown( sItem.pcView->GetName() ) && sItem.eKind != KIND_SEPARATOR )
		{
			Action* pcAction = item_action( sItem );
			if( pcAction == NULL || pcAction->IsVisible() )
				cItems.push_back( sItem.pcView );
		}
	}
	return cItems;
}

void ToolBar::SetTitle( const String& cTitle )
{
	m->m_cTitle = cTitle;
}

String ToolBar::GetTitle() const
{
	return m->m_cTitle;
}

void ToolBar::SetOrientation( orientation eOrientation )
{
	if( eOrientation == m->m_eOrientation )
		return;
	m->m_eOrientation = eOrientation;
	m->m_pcChevron->SetOrientation( eOrientation );
	for( size_t i = 0; i < m->m_cItems.size(); ++i )
	{
		// Separators turn across the bar
		if( m->m_cItems[i].eKind == KIND_SEPARATOR )
		{
			Separator* pcOld = static_cast<Separator*>( m->m_cItems[i].pcView );
			Separator* pcNew = new Separator( Rect(), pcOld->GetName(), eOrientation == VERTICAL ? HORIZONTAL : VERTICAL );
			View::RemoveChild( pcOld );
			delete pcOld;
			m->m_cItems[i].pcView = pcNew;
			m->m_cItems[i].bHiddenByUs = false;
			View::AddChild( pcNew );
		}
		_StyleItem( int( i ) );
	}
	_Changed();
}

orientation ToolBar::GetOrientation() const
{
	return m->m_eOrientation;
}

void ToolBar::SetButtonStyle( ButtonStyle eStyle )
{
	if( eStyle == m->m_eStyle )
		return;
	m->m_eStyle = eStyle;
	for( size_t i = 0; i < m->m_cItems.size(); ++i )
		_StyleItem( int( i ) );
	_Changed();
}

ToolBar::ButtonStyle ToolBar::GetButtonStyle() const
{
	return m->m_eStyle;
}

void ToolBar::SetIconSize( float vSize )
{
	if( vSize == m->m_vIconSize )
		return;
	m->m_vIconSize = vSize;
	for( size_t i = 0; i < m->m_cItems.size(); ++i )
		_StyleItem( int( i ) );
	_Changed();
}

float ToolBar::GetIconSize() const
{
	return m->m_vIconSize;
}

void ToolBar::SetMovable( bool bMovable )
{
	if( bMovable == m->m_bMovable )
		return;
	m->m_bMovable = bMovable;
	_Changed();
}

bool ToolBar::IsMovable() const
{
	return m->m_bMovable;
}

ToolBarHost* ToolBar::GetHost() const
{
	return m->m_pcHost;
}

void ToolBar::_SetHost( ToolBarHost* pcHost )
{
	m->m_pcHost = pcHost;
	_Layout();
}

// An action button's look: the icon size, where the label goes, whether it shows
void ToolBar::_StyleItem( int nIndex )
{
	Item& sItem = m->m_cItems[nIndex];
	Button* pcButton = NULL;
	if( sItem.eKind == KIND_BUTTON )
		pcButton = static_cast<Button*>( sItem.pcView );
	else if( sItem.eKind == KIND_SPLIT )
		pcButton = static_cast<ToolBarSplitButton*>( sItem.pcView )->GetButton();
	if( pcButton == NULL )
		return;
	ButtonStyle eStyle = m->m_eStyle;
	if( m->IsVertical() && eStyle == BUTTONS_TEXT_UNDER_ICON )
		eStyle = BUTTONS_ICON_ONLY;
	const bool bIcon = pcButton->GetIcon() != NULL;
	pcButton->SetIconSize( Point( m->m_vIconSize, m->m_vIconSize ) );
	pcButton->SetIconPosition( eStyle == BUTTONS_TEXT_BESIDE_ICON ? Button::ICON_LEFT : Button::ICON_TOP );
	pcButton->SetLabelShown( eStyle != BUTTONS_ICON_ONLY || !bIcon );
}

// Its size or items changed: lay it out, and its host if it has one
void ToolBar::_Changed()
{
	_Layout();
	if( m->m_pcHost != NULL )
		m->m_pcHost->_ToolBarResized( this );
	Invalidate();
	Flush();
}

// The size along the bar each item wants
static float item_length( const Item& sItem, bool bVertical, View* pcBar )
{
	if( sItem.eKind == KIND_SEPARATOR )
		return graphics::ControlLook::Get()->GetSeparatorThickness( pcBar ) + 6.0f;
	if( sItem.vWidth > 0.0f && !bVertical )
		return sItem.vWidth;
	Point cSize = sItem.pcView->GetPreferredSize( false );
	return ceil( bVertical ? cSize.y : cSize.x );
}

static bool item_shown( const Item& sItem, const ToolBar* pcBar )
{
	if( !pcBar->IsItemShown( sItem.pcView->GetName() ) )
		return false;
	Action* pcAction = item_action( sItem );
	return pcAction == NULL || pcAction->IsVisible();
}

Point ToolBar::GetPreferredSize( bool bLargest ) const
{
	float vAlong = BORDER_ALONG * 2.0f;
	float vAcross = 0.0f;
	if( m->HasGrip() )
		vAlong += m->GripSize( const_cast<ToolBar*>( this ) ) + GAP;
	if( m->HasChevronAlways() )
		vAlong += CHEVRON + GAP;
	int nShown = 0;
	for( size_t i = 0; i < m->m_cItems.size(); ++i )
	{
		const Item& sItem = m->m_cItems[i];
		if( !item_shown( sItem, this ) )
			continue;
		vAlong += item_length( sItem, m->IsVertical(), const_cast<ToolBar*>( this ) ) + ( nShown > 0 ? GAP : 0.0f );
		nShown++;
		if( sItem.eKind != KIND_SEPARATOR )
			vAcross = std::max( vAcross, ceil( m->Across( sItem.pcView->GetPreferredSize( false ) ) ) );
	}
	if( vAcross == 0.0f )
		vAcross = m->m_vIconSize + 8.0f;
	vAcross += BORDER_ACROSS * 2.0f;
	if( bLargest )
		vAlong = COORD_MAX;
	return m->IsVertical() ? Point( vAcross, vAlong ) : Point( vAlong, vAcross );
}

Point ToolBar::GetMinimumSize() const
{
	Point cSize = GetPreferredSize( false );
	float vAlong = BORDER_ALONG * 2.0f + CHEVRON;
	if( m->HasGrip() )
		vAlong += m->GripSize( const_cast<ToolBar*>( this ) ) + GAP;
	return m->IsVertical() ? Point( cSize.x, vAlong ) : Point( vAlong, cSize.y );
}

void ToolBar::_Layout()
{
	if( m->m_bLayingOut )
		return;
	m->m_bLayingOut = true;

	const Rect cBounds = GetBounds();
	const float vLength = m->IsVertical() ? cBounds.Height() + 1.0f : cBounds.Width() + 1.0f;
	const float vThick = m->IsVertical() ? cBounds.Width() + 1.0f : cBounds.Height() + 1.0f;
	const float vInner = vThick - BORDER_ACROSS * 2.0f;
	float vPos = BORDER_ALONG;

	// The grip
	const bool bGrip = m->HasGrip();
	show_view( m->m_pcGrip, m->m_bGripHidden, bGrip );
	if( bGrip )
	{
		const float vGrip = m->GripSize( this );
		m->m_pcGrip->SetFrame( m->MakeRect( vPos, BORDER_ACROSS, vGrip, vInner ) );
		vPos += vGrip + GAP;
	}

	// What fits
	std::vector<float> cLengths( m->m_cItems.size(), 0.0f );
	float vTotal = 0.0f;
	int nShown = 0;
	for( size_t i = 0; i < m->m_cItems.size(); ++i )
	{
		if( !item_shown( m->m_cItems[i], this ) )
			continue;
		cLengths[i] = item_length( m->m_cItems[i], m->IsVertical(), this );
		vTotal += cLengths[i] + ( nShown > 0 ? GAP : 0.0f );
		nShown++;
	}
	float vEnd = vLength - BORDER_ALONG;
	if( m->HasChevronAlways() )
		vEnd -= CHEVRON + GAP;
	const bool bOverflow = vPos + vTotal > vEnd;
	if( bOverflow && !m->HasChevronAlways() )
		vEnd -= CHEVRON + GAP;

	// Space left over goes to free-width items
	float vSpare = bOverflow ? 0.0f : vEnd - ( vPos + vTotal );
	float vWeights = 0.0f;
	for( size_t i = 0; i < m->m_cItems.size(); ++i )
		if( m->m_cItems[i].eMode == TB_FREE_WIDTH && item_shown( m->m_cItems[i], this ) )
			vWeights += m->m_cItems[i].vWeight;

	// Place them in order until one doesn't fit; the rest overflow
	bool bFull = false;
	int nLastPlaced = -1;
	for( size_t i = 0; i < m->m_cItems.size(); ++i )
	{
		Item& sItem = m->m_cItems[i];
		sItem.bPlaced = false;
		if( !item_shown( sItem, this ) )
			continue;
		float vItem = cLengths[i];
		if( vSpare > 0.0f && vWeights > 0.0f && sItem.eMode == TB_FREE_WIDTH )
			vItem = floor( vItem + vSpare * sItem.vWeight / vWeights );
		if( bFull || vPos + vItem > vEnd + 0.5f )
		{
			bFull = true;
			continue;
		}
		// Across: buttons fill the bar, widgets are centred, separators are short
		float vAcross = BORDER_ACROSS;
		float vThickness = vInner;
		if( sItem.eKind == KIND_SEPARATOR )
		{
			vAcross += 4.0f;
			vThickness -= 8.0f;
		}
		else if( sItem.eKind == KIND_WIDGET )
		{
			float vWant = std::min( vInner, ceil( m->Across( sItem.pcView->GetPreferredSize( false ) ) ) );
			vAcross += floor( ( vInner - vWant ) / 2.0f );
			vThickness = vWant;
		}
		sItem.pcView->SetFrame( m->MakeRect( vPos, vAcross, vItem, vThickness ) );
		sItem.bPlaced = true;
		nLastPlaced = int( i );
		vPos += vItem + GAP;
	}
	// No separator at the end
	while( nLastPlaced >= 0 && ( !m->m_cItems[nLastPlaced].bPlaced || m->m_cItems[nLastPlaced].eKind == KIND_SEPARATOR ) )
	{
		m->m_cItems[nLastPlaced].bPlaced = false;
		nLastPlaced--;
	}
	for( size_t i = 0; i < m->m_cItems.size(); ++i )
		show_view( m->m_cItems[i].pcView, m->m_cItems[i].bHiddenByUs, m->m_cItems[i].bPlaced );

	// The chevron
	const bool bChevron = bOverflow || m->HasChevronAlways();
	show_view( m->m_pcChevron, m->m_bChevronHidden, bChevron );
	if( bChevron )
		m->m_pcChevron->SetFrame( m->MakeRect( vLength - BORDER_ALONG - CHEVRON, BORDER_ACROSS, CHEVRON, vInner ) );

	m->m_bLayingOut = false;
}

void ToolBar::_OpenOverflow()
{
	if( m->m_pcOverflowMenu != NULL && m->m_pcOverflowMenu->GetWindow() != NULL )
		return;		// Open
	delete m->m_pcOverflowMenu;
	Menu* pcMenu = new Menu( Rect(), "overflow", ITEMS_IN_COLUMN );
	m->m_pcOverflowMenu = pcMenu;

	// The items that don't fit, with their separators
	bool bAfterSeparator = true;
	for( size_t i = 0; i < m->m_cItems.size(); ++i )
	{
		const Item& sItem = m->m_cItems[i];
		if( sItem.bPlaced || !item_shown( sItem, this ) )
			continue;
		if( sItem.eKind == KIND_SEPARATOR )
		{
			if( !bAfterSeparator )
				pcMenu->AddSeparator();
			bAfterSeparator = true;
		}
		else if( Action* pcAction = item_action( sItem ) )
		{
			pcMenu->AddItem( pcAction->AsMenuItem() );
			bAfterSeparator = false;
		}
	}
	if( bAfterSeparator && pcMenu->GetItemCount() > 0 )
		delete pcMenu->RemoveItem( pcMenu->GetItemCount() - 1 );
	if( GetWindow() != NULL )
		pcMenu->SetTargetForItems( GetWindow() );

	// "Add or remove buttons"
	if( Menu* pcCustomise = _MakeCustomiseMenu() )
	{
		if( pcMenu->GetItemCount() > 0 )
			pcMenu->AddSeparator();
		pcMenu->AddItem( pcCustomise );
	}
	if( pcMenu->GetItemCount() == 0 )
		return;

	Rect cChevron = m->m_pcChevron->GetFrame();
	Point cAt = m->IsVertical() ? Point( cChevron.right + 1.0f, cChevron.top ) : Point( cChevron.left, cChevron.bottom + 1.0f );
	pcMenu->Open( ConvertToScreen( cAt ) );
}

// Every action, checked if shown; NULL if there are none
Menu* ToolBar::_MakeCustomiseMenu()
{
	Menu* pcCustomise = new Menu( Rect(), "Add or remove buttons", ITEMS_IN_COLUMN );
	for( size_t i = 0; i < m->m_cItems.size(); ++i )
	{
		Action* pcAction = item_action( m->m_cItems[i] );
		if( pcAction == NULL || !pcAction->IsVisible() )
			continue;
		Message* pcMsg = new Message( M_TOGGLE_ITEM );
		pcMsg->AddString( "name", m->m_cItems[i].pcView->GetName() );
		pcCustomise->AddItem( new CheckMenu( pcAction->GetPlainLabel(), pcMsg, IsItemShown( m->m_cItems[i].pcView->GetName() ) ) );
	}
	if( pcCustomise->GetItemCount() == 0 )
	{
		delete pcCustomise;
		return NULL;
	}
	pcCustomise->SetTargetForItems( this );
	return pcCustomise;
}

// Whether it has an item that grows (TB_FREE_WIDTH)
bool ToolBar::HasFreeWidthItems() const
{
	for( size_t i = 0; i < m->m_cItems.size(); ++i )
		if( m->m_cItems[i].eMode == TB_FREE_WIDTH && item_shown( m->m_cItems[i], this ) )
			return true;
	return false;
}

void ToolBar::FrameSized( const Point& cDelta )
{
	_Layout();
	Invalidate();
	View::FrameSized( cDelta );
}

void ToolBar::Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics )
{
	graphics::ControlLook* pcLook = graphics::ControlLook::Get();
	// In a host, the host draws the strip
	if( m->m_pcHost != NULL )
		pcLook->DrawBackground( cGraphics, this, GetBounds(), 0 );
	else
		pcLook->DrawToolBar( cGraphics, this, GetBounds(), 0 );
}

void ToolBar::MouseDown( const Point& cPosition, uint32 nButtons )
{
	if( nButtons == 2 && m->m_pcHost != NULL )
	{
		m->m_pcHost->_OpenContextMenu( ConvertToScreen( cPosition ), this );
		return;
	}
	View::MouseDown( cPosition, nButtons );
}

void ToolBar::HandleMessage( Message* pcMessage )
{
	if( pcMessage->GetCode() == M_TOGGLE_ITEM )
	{
		String cName;
		if( pcMessage->FindString( "name", &cName ) == 0 )
			SetItemShown( cName, !IsItemShown( cName ) );
		return;
	}
	View::HandleMessage( pcMessage );
}

void ToolBar::__TB_reserved1__() {}
void ToolBar::__TB_reserved2__() {}
void ToolBar::__TB_reserved3__() {}
void ToolBar::__TB_reserved4__() {}
void ToolBar::__TB_reserved5__() {}
