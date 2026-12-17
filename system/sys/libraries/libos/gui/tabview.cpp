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
#include <string.h>
#include <gui/tabview.h>
#include <gui/stringview.h>
#include <gui/window.h>
#include <gui/menu.h>
#include <gui/checkmenu.h>
#include <gui/image.h>
#include <gui/vectorimage.h>
#include <gui/animate.h>
#include <util/message.h>
#include <util/messagequeue.h>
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
// ...its padding on the side of its buttons, and the gaps beside its icon
// and between its buttons
static const float HEADER_BUTTON_PADDING = 5.0f;
static const float ICON_GAP = 6.0f;
static const float BUTTON_GAP = 1.0f;
// A header's icon, and its small buttons
static const float ICON_SIZE = 16.0f;
static const float HEADER_BUTTON_SIZE = 18.0f;
// Tabs down the side: the narrowest and widest they get
static const float SIDE_MIN_WIDTH = 96.0f;
static const float SIDE_MAX_WIDTH = 220.0f;
// The strip's arrow buttons, shown when the tabs don't fit, and the space
// between them and the tabs
static const float ARROW_WIDTH = 22.0f;
static const float ARROW_GAP = 2.0f;
// The buttons at the end of the strip (new tab, the list of tabs, yours)
static const float STRIP_BUTTON_SIZE = 26.0f;

// How far one wheel step scrolls the strip
static const float WHEEL_STEP = 40.0f;

// Handler ids for on_selection_changed() and the rest, above View's own
static const HandlerId FIRST_TABVIEW_HANDLER = 0x50000000;

// The list of tabs' items
static const uint32 M_TABVIEW_SELECT = 0x54565331;	// "TVS1"

//----------------------------------------------------------------------------
// Small views of the strip
//----------------------------------------------------------------------------

namespace
{

// An icon (or an SVG's path) as an image; NULL when there is none to draw
Image* load_icon( const String& cIcon )
{
	if( cIcon == "" )
		return NULL;
	VectorImage* pcIcon = strchr( cIcon.c_str(), '/' ) != NULL ? VectorImage::Load( cIcon ) : VectorImage::FromTheme( cIcon );
	if( pcIcon != NULL && !pcIcon->IsValid() )
	{
		delete pcIcon;
		return NULL;
	}
	return pcIcon;
}

void fit_image( Image* pcImage, float vSize )
{
	if( pcImage != NULL && pcImage->GetSize() != Point( vSize, vSize ) )
		pcImage->SetSize( Point( vSize, vSize ) );
}

class TabScrollButton : public View
{
public:
	TabScrollButton( const String& cName, graphics::ControlLook::ArrowDirection eDirection, std::function<void()> fnClicked )
		: View( Rect( 0, 0, 1, 1 ), cName, CF_FOLLOW_NONE, WID_WILL_DRAW | WID_TRANSPARENT )
	{
		m_eDirection = eDirection;
		m_fnClicked = fnClicked;
		m_bHover = false;
		m_bPressed = false;
		m_bEnabled = true;
	}

	void SetDirection( graphics::ControlLook::ArrowDirection eDirection )
	{
		if( eDirection == m_eDirection )
			return;
		m_eDirection = eDirection;
		Invalidate();
	}

	void SetEnabled( bool bEnabled )
	{
		if( bEnabled == m_bEnabled )
			return;
		m_bEnabled = bEnabled;
		if( !bEnabled )
			m_bPressed = false;
		Invalidate();
	}

	bool IsEnabled() const
	{
		return m_bEnabled;
	}

	void MouseMove( const Point& cNewPos, int nCode, uint32 nButtons, Message* pcData )
	{
		const bool bHover = nCode != MOUSE_EXITED && GetBounds().DoIntersect( cNewPos );
		if( bHover != m_bHover )
		{
			m_bHover = bHover;
			Invalidate();
			Flush();
		}
	}

	void MouseDown( const Point& cPosition, uint32 nButtons )
	{
		if( nButtons != 1 || !m_bEnabled )
			return;
		m_bPressed = true;
		Invalidate();
		Flush();
	}

	void MouseUp( const Point& cPosition, uint32 nButtons, Message* pcData )
	{
		if( !m_bPressed )
			return;
		m_bPressed = false;
		Invalidate();
		if( m_bEnabled && GetBounds().DoIntersect( cPosition ) && m_fnClicked )
			m_fnClicked();
		Flush();
	}


	void Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics )
	{
		graphics::ControlLook* pcLook = graphics::ControlLook::Get();
		uint32 nState = graphics::ControlLook::STATE_FLAT;
		if( !m_bEnabled )
			nState |= graphics::ControlLook::STATE_DISABLED;
		else
		{
			if( m_bHover )
				nState |= graphics::ControlLook::STATE_HOVER;
			if( m_bPressed )
				nState |= graphics::ControlLook::STATE_ACTIVE;
		}
		const Rect cBounds = GetBounds();
		pcLook->DrawButton( cGraphics, this, cBounds, nState );
		const float vSize = 9.0f;
		const float vCx = cBounds.left + ( cBounds.Width() + 1.0f ) / 2.0f;
		const float vCy = cBounds.top + ( cBounds.Height() + 1.0f ) / 2.0f;
		pcLook->DrawArrow( cGraphics, this, Rect( vCx - vSize / 2.0f, vCy - vSize / 2.0f, vCx + vSize / 2.0f, vCy + vSize / 2.0f ),
						   m_eDirection, nState & graphics::ControlLook::STATE_DISABLED );
	}

private:
	graphics::ControlLook::ArrowDirection m_eDirection;
	std::function<void()> m_fnClicked;
	bool m_bHover;
	bool m_bPressed;
	bool m_bEnabled;
};

// A small button: on a tab (close, its menu, the tab's own) or at the end
// of the strip (new tab, the list of tabs, yours).  A glyph from the look,
// or an image.
class TabButton : public View
{
public:
	TabButton( const String& cName, graphics::ControlLook::TabGlyph eGlyph, Image* pcImage, float vSize, std::function<void()> fnClicked )
		: View( Rect( 0, 0, vSize - 1.0f, vSize - 1.0f ), cName, CF_FOLLOW_NONE, WID_WILL_DRAW | WID_TRANSPARENT )
	{
		m_eGlyph = eGlyph;
		m_pcImage = pcImage;
		fit_image( m_pcImage, ICON_SIZE );
		m_vSize = vSize;
		m_fnClicked = fnClicked;
		m_bHover = false;
		m_bPressed = false;
	}

	~TabButton()
	{
		delete m_pcImage;
	}

	// The tab this button sits on is the current one (the glyph is firmer)
	std::function<bool()> m_fnSelected;

	Point GetPreferredSize( bool bLargest ) const
	{
		return Point( m_vSize, m_vSize );
	}

	void MouseMove( const Point& cNewPos, int nCode, uint32 nButtons, Message* pcData )
	{
		const bool bHover = nCode != MOUSE_EXITED && GetBounds().DoIntersect( cNewPos );
		if( bHover != m_bHover )
		{
			m_bHover = bHover;
			Invalidate();
			Flush();
		}
	}

	void MouseDown( const Point& cPosition, uint32 nButtons )
	{
		if( nButtons != 1 )
		{
			// Let the tab have right and middle clicks
			if( GetParent() != NULL )
				GetParent()->MouseDown( ConvertToParent( cPosition ), nButtons );
			return;
		}
		m_bPressed = true;
		Invalidate();
		Flush();
	}

	void MouseUp( const Point& cPosition, uint32 nButtons, Message* pcData )
	{
		if( !m_bPressed )
			return;
		m_bPressed = false;
		Invalidate();
		Flush();
		// Last: it may close the tab, and this button with it
		if( GetBounds().DoIntersect( cPosition ) && m_fnClicked )
			m_fnClicked();
	}

	void Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics )
	{
		uint32 nState = 0;
		if( m_bHover )
			nState |= graphics::ControlLook::STATE_HOVER;
		if( m_bPressed )
			nState |= graphics::ControlLook::STATE_ACTIVE;
		if( m_fnSelected && m_fnSelected() )
			nState |= graphics::ControlLook::STATE_SELECTED;
		const Rect cBounds = GetBounds();
		graphics::ControlLook::Get()->DrawTabButton( cGraphics, this, cBounds, m_pcImage != NULL ? graphics::ControlLook::TAB_GLYPH_NONE : m_eGlyph, nState );
		if( m_pcImage != NULL )
		{
			const Point cSize = m_pcImage->GetSize();
			m_pcImage->Draw( Point( floor( ( cBounds.Width() + 1.0f - cSize.x ) / 2.0f ), floor( ( cBounds.Height() + 1.0f - cSize.y ) / 2.0f ) ), cGraphics );
		}
	}

private:
	graphics::ControlLook::TabGlyph m_eGlyph;
	Image* m_pcImage;
	float m_vSize;
	std::function<void()> m_fnClicked;
	bool m_bHover;
	bool m_bPressed;
};

// A tab's icon
class TabIcon : public View
{
public:
	TabIcon()
		: View( Rect( 0, 0, ICON_SIZE - 1.0f, ICON_SIZE - 1.0f ), "tab_icon", CF_FOLLOW_NONE, WID_WILL_DRAW | WID_TRANSPARENT )
	{
		m_pcImage = NULL;
	}

	Image* m_pcImage;	// The tab's: not owned

	Point GetPreferredSize( bool bLargest ) const
	{
		return Point( ICON_SIZE, ICON_SIZE );
	}

	void MouseDown( const Point& cPosition, uint32 nButtons )
	{
		if( GetParent() != NULL )
			GetParent()->MouseDown( ConvertToParent( cPosition ), nButtons );
	}

	void MouseUp( const Point& cPosition, uint32 nButtons, Message* pcData )
	{
		if( GetParent() != NULL )
			GetParent()->MouseUp( ConvertToParent( cPosition ), nButtons, pcData );
	}

	void Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics )
	{
		if( m_pcImage != NULL )
			m_pcImage->Draw( Point( 0.0f, 0.0f ), cGraphics );
	}
};

// The strip the headers sit in.  It draws the current tab's card under
// them, so the card can slide from one tab to another.
class TabStrip : public LayoutView
{
public:
	TabStrip()
		: LayoutView( Rect( 0, 0, 1, 1 ), "tab_strip", NULL, CF_FOLLOW_NONE, WID_WILL_DRAW | WID_TRANSPARENT )
	{
	}

	std::function<void( graphics::Graphics& )> m_fnPaint;

	void Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics )
	{
		if( m_fnPaint )
			m_fnPaint( cGraphics );
	}
};

}

//----------------------------------------------------------------------------
// TabViewTab::Private
//----------------------------------------------------------------------------

class TabViewTab::Private {
public:
	std::function<View*()> m_fnFactory;
	View* m_pcView;
	TabView* m_pcTabView;
	String m_cTitle;
	TabHeader* m_pcHeader;
	Image* m_pcImage;			// The icon, or NULL
	Menu* m_pcMenu;				// The tab's menu, or NULL
	bool m_bMenuButton;
	int m_nClosable;			// 1 or 0, or -1 for the tab view's say
	std::vector<View*> m_cButtons;	// AddButton()'s
	float m_vPresence;			// 0 to 1: how far the header has opened (or folded away)
	bool m_bLeaving;			// Closed: the header is folding away
	Animation m_cPresence;		// ...the opening or folding
};

//----------------------------------------------------------------------------
// TabView::Private
//----------------------------------------------------------------------------

class TabView::Private
{
public:
	// A closed tab whose header is still folding away, after pcAfter (or
	// at the front, for NULL)
	struct Ghost
	{
		TabViewTab* pcTab;
		TabViewTab* pcAfter;
	};
	// A header in the strip, in order, and its length along the strip
	struct Slot
	{
		TabViewTab* pcTab;
		float vLength;
	};

	Private()
	{
		m_nSelectedTab = 0;
		m_vScrollOffset = 0.0f;
		m_bDragging = false;
		m_bDragged = false;
		m_pcClip = NULL;
		m_pcStrip = NULL;
		m_apcArrows[0] = m_apcArrows[1] = NULL;
		m_bArrowsShown = false;
		m_nNextId = FIRST_TABVIEW_HANDLER;
		m_nLoadTimer = -1;
		m_bRowPending = false;
		m_pcPendingTab = NULL;
		m_bPendingNotify = false;
		m_eSide = ALIGN_TOP;
		m_bClosable = false;
		m_vCardT = 1.0f;
		m_pcNewButton = NULL;
		m_pcListButton = NULL;
		m_pcListMenu = NULL;
	}

	bool Vertical() const
	{
		return m_eSide == ALIGN_LEFT || m_eSide == ALIGN_RIGHT;
	}

	uint32 SideFlag() const
	{
		switch( m_eSide )
		{
		case ALIGN_BOTTOM:	return graphics::ControlLook::TAB_SIDE_BOTTOM;
		case ALIGN_LEFT:	return graphics::ControlLook::TAB_SIDE_LEFT;
		case ALIGN_RIGHT:	return graphics::ControlLook::TAB_SIDE_RIGHT;
		default:			return graphics::ControlLook::TAB_SIDE_TOP;
		}
	}

	float BarHeight( View* pcView ) const
	{
		return graphics::ControlLook::Get()->GetTabBarHeight( pcView );
	}

	// A header's height: the strip's height inside its padding
	float RowHeight( View* pcView ) const
	{
		return BarHeight( pcView ) - STRIP_PADDING * 2.0f;
	}

	// The strip's size across: its height, or for tabs down the side, as
	// wide as the widest tab
	float Thickness( View* pcView ) const
	{
		if( !Vertical() )
			return BarHeight( pcView );
		float vWidth = SIDE_MIN_WIDTH;
		for( uint i = 0; i < m_cTabList.size(); ++i )
			vWidth = std::max( vWidth, m_cTabList[i]->GetSize().x );
		vWidth = std::max( vWidth, StripButtons().size() * STRIP_BUTTON_SIZE );
		return ceil( std::min( vWidth, SIDE_MAX_WIDTH ) ) + STRIP_PADDING * 2.0f;
	}

	Rect BarFrame( View* pcView ) const
	{
		Rect cBounds = pcView->GetNormalizedBounds();
		cBounds.Floor();
		const float vThick = Thickness( pcView );
		switch( m_eSide )
		{
		case ALIGN_BOTTOM:	return Rect( cBounds.left, cBounds.bottom - vThick + 1.0f, cBounds.right, cBounds.bottom );
		case ALIGN_LEFT:	return Rect( cBounds.left, cBounds.top, cBounds.left + vThick - 1.0f, cBounds.bottom );
		case ALIGN_RIGHT:	return Rect( cBounds.right - vThick + 1.0f, cBounds.top, cBounds.right, cBounds.bottom );
		default:			return Rect( cBounds.left, cBounds.top, cBounds.right, cBounds.top + vThick - 1.0f );
		}
	}

	Rect PageFrame( View* pcView ) const
	{
		Rect cBounds = pcView->GetNormalizedBounds();
		cBounds.Floor();
		const float vTake = Thickness( pcView ) + PAGE_GAP;
		switch( m_eSide )
		{
		case ALIGN_BOTTOM:	cBounds.bottom -= vTake; break;
		case ALIGN_LEFT:	cBounds.left += vTake; break;
		case ALIGN_RIGHT:	cBounds.right -= vTake; break;
		default:			cBounds.top += vTake; break;
		}
		return cBounds;
	}

	Rect ClientFrame( View* pcView ) const
	{
		Rect cClient = PageFrame( pcView );
		cClient.Resize( PAGE_PADDING, PAGE_PADDING, -PAGE_PADDING, -PAGE_PADDING );
		cClient.Floor();
		// Never less than empty: a small or unplaced tab view would give
		// its pages a negative size
		cClient.right = std::max( cClient.right, cClient.left - 1.0f );
		cClient.bottom = std::max( cClient.bottom, cClient.top - 1.0f );
		return cClient;
	}

	// The buttons at the end of the strip that are shown, in order
	std::vector<View*> StripButtons() const
	{
		std::vector<View*> cButtons = m_cUserButtons;
		if( m_pcNewButton != NULL )
			cButtons.push_back( m_pcNewButton );
		if( m_pcListButton != NULL )
			cButtons.push_back( m_pcListButton );
		return cButtons;
	}

	// Where the tabs (and the arrows, if they show) go: the strip inside its
	// padding, less the buttons at its end
	Rect TabsArea( View* pcView ) const
	{
		Rect cArea = BarFrame( pcView );
		cArea.Resize( STRIP_PADDING, STRIP_PADDING, -STRIP_PADDING, -STRIP_PADDING );
		const size_t nButtons = StripButtons().size();
		if( nButtons > 0 )
		{
			if( Vertical() )
				cArea.bottom -= RowHeight( pcView ) + ARROW_GAP;
			else
				cArea.right -= nButtons * STRIP_BUTTON_SIZE + ARROW_GAP;
		}
		return cArea;
	}

	float AlongLength( const Rect& cRect ) const
	{
		return Vertical() ? cRect.Height() + 1.0f : cRect.Width() + 1.0f;
	}

	// A header's length along the strip, when fully open
	float HeaderLength( View* pcView, TabViewTab* pcTab ) const
	{
		return Vertical() ? RowHeight( pcView ) : pcTab->GetSize().x;
	}

	// Every header in the strip, the tabs' and the folding ones', in order
	std::vector<Slot> Slots( View* pcView ) const
	{
		std::vector<Slot> cSlots;
		AddGhosts( pcView, cSlots, NULL );
		for( uint i = 0; i < m_cTabList.size(); ++i )
		{
			TabViewTab* pcTab = m_cTabList[i];
			cSlots.push_back( Slot{ pcTab, HeaderLength( pcView, pcTab ) * pcTab->m->m_vPresence } );
			AddGhosts( pcView, cSlots, pcTab );
		}
		return cSlots;
	}

	void AddGhosts( View* pcView, std::vector<Slot>& cSlots, TabViewTab* pcAfter ) const
	{
		for( size_t i = 0; i < m_cGhosts.size(); ++i )
		{
			if( m_cGhosts[i].pcAfter == pcAfter )
				cSlots.push_back( Slot{ m_cGhosts[i].pcTab, HeaderLength( pcView, m_cGhosts[i].pcTab ) * m_cGhosts[i].pcTab->m->m_vPresence } );
		}
	}

	float TotalLength( View* pcView ) const
	{
		float vLength = 0.0f;
		const std::vector<Slot> cSlots = Slots( pcView );
		for( size_t i = 0; i < cSlots.size(); ++i )
			vLength += cSlots[i].vLength;
		return vLength;
	}

	// For the width the tabs want (GetPreferredSize()), all fully open
	float TotalWidth() const
	{
		float vWidth = 0.0f;
		for( uint i = 0; i < m_cTabList.size(); ++i )
			vWidth += m_cTabList[i]->GetSize().x;
		return vWidth;
	}

	int IndexOf( const TabViewTab* pcTab ) const
	{
		for( uint i = 0; i < m_cTabList.size(); ++i )
		{
			if( m_cTabList[i] == pcTab )
				return i;
		}
		return -1;
	}

	// The strip that tabs added out of a window wait for: made when the tab
	// view is attached, or when someone asks for the strip or a tab
	void MakePendingRow( TabView* pcView )
	{
		if( !m_bRowPending )
			return;
		m_bRowPending = false;
		Rebuild();
		Layout( pcView );
	}

	// Put every header in the strip
	void Rebuild()
	{
		for( uint i = 0; i < m_cTabList.size(); ++i )
		{
			TabHeader* pcHeader = m_cTabList[i]->GetHeader();
			if( pcHeader->GetParent() != m_pcStrip )
				m_pcStrip->AddChild( pcHeader );
		}
		for( size_t i = 0; i < m_cGhosts.size(); ++i )
		{
			TabHeader* pcHeader = m_cGhosts[i].pcTab->GetHeader();
			if( pcHeader->GetParent() != m_pcStrip )
				m_pcStrip->AddChild( pcHeader );
		}
	}

	// The near edge of each header along the strip, and the strip's length
	// at the end
	std::vector<float> HeaderEdges( View* pcView ) const
	{
		std::vector<float> cEdges;
		float vPos = 0.0f;
		const std::vector<Slot> cSlots = Slots( pcView );
		for( size_t i = 0; i < cSlots.size(); ++i )
		{
			cEdges.push_back( vPos );
			vPos += cSlots[i].vLength;
		}
		cEdges.push_back( vPos );
		return cEdges;
	}

	bool NeedsArrows( TabView* pcView ) const
	{
		return TotalLength( pcView ) > AlongLength( TabsArea( pcView ) ) + 1.0f;
	}

	// Place the strip, scrolled by m_vScrollOffset, its arrows (when the
	// tabs don't fit), its buttons, the headers in it and the current view
	void Layout( TabView* pcView )
	{
		const bool bVertical = Vertical();
		const float vRow = RowHeight( pcView );

		// The buttons at the end
		Rect cInner = BarFrame( pcView );
		cInner.Resize( STRIP_PADDING, STRIP_PADDING, -STRIP_PADDING, -STRIP_PADDING );
		const std::vector<View*> cButtons = StripButtons();
		for( size_t i = 0; i < cButtons.size(); ++i )
		{
			Rect cFrame;
			if( bVertical )
			{
				const float x = cInner.left + i * STRIP_BUTTON_SIZE;
				cFrame = Rect( x, cInner.bottom - vRow + 1.0f, x + STRIP_BUTTON_SIZE - 1.0f, cInner.bottom );
			}
			else
			{
				const float x = cInner.right - ( cButtons.size() - i ) * STRIP_BUTTON_SIZE + 1.0f;
				cFrame = Rect( x, cInner.top, x + STRIP_BUTTON_SIZE - 1.0f, cInner.bottom );
			}
			if( cFrame != cButtons[i]->GetFrame() )
				cButtons[i]->SetFrame( cFrame );
		}

		Rect cVisible = TabsArea( pcView );
		const float vTotal = TotalLength( pcView );
		const bool bArrows = NeedsArrows( pcView );
		TabScrollButton* pcBack = static_cast<TabScrollButton*>( m_apcArrows[0] );
		TabScrollButton* pcOn = static_cast<TabScrollButton*>( m_apcArrows[1] );
		pcBack->SetDirection( bVertical ? graphics::ControlLook::ARROW_UP : graphics::ControlLook::ARROW_LEFT );
		pcOn->SetDirection( bVertical ? graphics::ControlLook::ARROW_DOWN : graphics::ControlLook::ARROW_RIGHT );
		if( bArrows )
		{
			if( bVertical )
			{
				pcBack->SetFrame( Rect( cVisible.left, cVisible.top, cVisible.right, cVisible.top + ARROW_WIDTH - 1.0f ) );
				pcOn->SetFrame( Rect( cVisible.left, cVisible.bottom - ARROW_WIDTH + 1.0f, cVisible.right, cVisible.bottom ) );
				cVisible.top += ARROW_WIDTH + ARROW_GAP;
				cVisible.bottom -= ARROW_WIDTH + ARROW_GAP;
			}
			else
			{
				pcBack->SetFrame( Rect( cVisible.left, cVisible.top, cVisible.left + ARROW_WIDTH - 1.0f, cVisible.bottom ) );
				pcOn->SetFrame( Rect( cVisible.right - ARROW_WIDTH + 1.0f, cVisible.top, cVisible.right, cVisible.bottom ) );
				cVisible.left += ARROW_WIDTH + ARROW_GAP;
				cVisible.right -= ARROW_WIDTH + ARROW_GAP;
			}
		}
		if( bArrows != m_bArrowsShown )
		{
			m_bArrowsShown = bArrows;
			pcBack->Show( bArrows );
			pcOn->Show( bArrows );
		}
		const float vVisible = std::max( 1.0f, AlongLength( cVisible ) );

		m_vScrollOffset = std::min( 0.0f, std::max( m_vScrollOffset, vVisible - vTotal ) );
		bool bMoved = false;
		if( cVisible != m_pcClip->GetFrame() )
		{
			m_pcClip->SetFrame( cVisible );
			bMoved = true;
		}
		const float vStripLength = std::max( vVisible, vTotal );
		const Rect cStrip = bVertical ? Rect( 0.0f, m_vScrollOffset, cVisible.Width(), m_vScrollOffset + vStripLength - 1.0f )
									  : Rect( m_vScrollOffset, 0.0f, m_vScrollOffset + vStripLength - 1.0f, cVisible.Height() );
		if( cStrip != m_pcStrip->GetFrame() )
		{
			m_pcStrip->SetFrame( cStrip );
			bMoved = true;
		}

		// The headers, one after another
		const std::vector<Slot> cSlots = Slots( pcView );
		float vPos = 0.0f;
		for( size_t i = 0; i < cSlots.size(); ++i )
		{
			TabHeader* pcHeader = cSlots[i].pcTab->GetHeader();
			const float vStart = floor( vPos + 0.5f );
			vPos += cSlots[i].vLength;
			const float vEnd = floor( vPos + 0.5f );
			if( pcHeader->GetParent() != m_pcStrip )
				continue;
			const bool bShown = vEnd - vStart >= 2.0f;
			if( bShown != pcHeader->IsVisible() )
			{
				pcHeader->Show( bShown );
				bMoved = true;
			}
			if( !bShown )
				continue;
			const Rect cFrame = bVertical ? Rect( 0.0f, vStart, cVisible.Width(), vEnd - 1.0f )
										  : Rect( vStart, 0.0f, vEnd - 1.0f, cVisible.Height() );
			if( cFrame != pcHeader->GetFrame() )
			{
				pcHeader->SetFrame( cFrame );
				bMoved = true;
			}
		}
		if( bMoved )
		{
			// The headers are transparent: moving them leaves the old text
			// behind unless the strip and its headers are drawn again
			m_pcClip->Invalidate( true );
			m_pcStrip->Invalidate( true );
		}
		pcBack->SetEnabled( m_vScrollOffset < 0.0f );
		pcOn->SetEnabled( m_vScrollOffset > vVisible - vTotal + 0.5f );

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
		float vStart = 0.0f;
		float vEnd = 0.0f;
		const std::vector<Slot> cSlots = Slots( pcView );
		for( size_t i = 0; i < cSlots.size(); ++i )
		{
			if( cSlots[i].pcTab == m_cTabList[m_nSelectedTab] )
			{
				// Fully open, where it will be
				vEnd = vStart + HeaderLength( pcView, cSlots[i].pcTab );
				break;
			}
			vStart += cSlots[i].vLength;
		}
		const float vVisible = AlongLength( m_pcClip->GetBounds() );
		if( vStart + m_vScrollOffset < 0.0f )
			m_vScrollOffset = -vStart;
		else if( vEnd + m_vScrollOffset > vVisible )
			m_vScrollOffset = vVisible - vEnd;
		Layout( pcView );
	}

	// Make tab nIndex's view if the tab is lazy.  The view is added hidden
	// unless bShow is set and the tab is the current one.
	View* Load( TabView* pcOwner, uint nIndex, bool bShow );

	void RedrawHeaders()
	{
		m_pcStrip->Invalidate( true );
	}

	// The current tab's card, in the strip: where its header is, or on its
	// way there from the last one
	bool CardFrame( Rect* pcFrame ) const
	{
		if( m_nSelectedTab >= m_cTabList.size() )
			return false;
		TabHeader* pcHeader = m_cTabList[m_nSelectedTab]->GetHeader();
		if( pcHeader->GetParent() != m_pcStrip || !pcHeader->IsVisible() )
			return false;
		const Rect cTo = pcHeader->GetFrame();
		if( m_vCardT >= 1.0f )
		{
			*pcFrame = cTo;
			return true;
		}
		const float t = m_vCardT;
		*pcFrame = Rect( m_cCardFrom.left + ( cTo.left - m_cCardFrom.left ) * t, m_cCardFrom.top + ( cTo.top - m_cCardFrom.top ) * t,
						 m_cCardFrom.right + ( cTo.right - m_cCardFrom.right ) * t, m_cCardFrom.bottom + ( cTo.bottom - m_cCardFrom.bottom ) * t );
		pcFrame->Floor();
		return true;
	}

	void PaintCard( TabView* pcOwner, graphics::Graphics& cGraphics )
	{
		Rect cCard;
		if( !CardFrame( &cCard ) )
			return;
		uint32 nPosition = SideFlag();
		if( m_nSelectedTab == 0 )
			nPosition |= graphics::ControlLook::TAB_FIRST;
		if( m_nSelectedTab + 1 == m_cTabList.size() )
			nPosition |= graphics::ControlLook::TAB_LAST;
		uint32 nState = graphics::ControlLook::STATE_SELECTED;
		Window* pcWindow = pcOwner->GetWindow();
		if( pcWindow != NULL && !pcWindow->IsActive() )
			nState |= graphics::ControlLook::STATE_INACTIVE_WINDOW;
		graphics::ControlLook::Get()->DrawTab( cGraphics, m_pcStrip, cCard, nPosition, nState );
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
	std::vector<Ghost> m_cGhosts;	// Closed tabs still folding away
	View* m_pcClip;			// The strip's visible part
	TabStrip* m_pcStrip;	// The headers, in a row
	View* m_apcArrows[2];	// Scroll the strip back and on
	bool m_bArrowsShown;
	HandlerId m_nNextId;
	CallbackList<int> m_cSelectionHandlers;
	CallbackList<int, View*> m_cLoadedHandlers;
	std::vector<std::pair<HandlerId, CloseRequestHandler> > m_cCloseRequests;
	CallbackList<int, View*> m_cClosedHandlers;
	CallbackList<int, const Point&> m_cMenuHandlers;
	CallbackList<> m_cNewTabHandlers;
	int32 m_nLoadTimer;		// Builds the pending page if no paint comes first; -1 for none
	bool m_bRowPending;		// Tabs were added out of a window: the strip is made when attached
	TabViewTab* m_pcPendingTab;	// A lazy tab shown current whose page is still to be built
	bool m_bPendingNotify;		// ...and whether to announce it once built
	alignment m_eSide;		// Where the strip is
	bool m_bClosable;		// Tabs have close buttons unless they say otherwise
	Rect m_cCardFrom;		// Where the card slides from...
	float m_vCardT;			// ...and how far it has gone (1: there)
	Animation m_cCardSlide;
	std::vector<View*> m_cUserButtons;	// AddStripButton()'s
	View* m_pcNewButton;	// The "+" button, or NULL
	View* m_pcListButton;	// The list of tabs' button, or NULL
	Menu* m_pcListMenu;		// ...and its menu, the last one opened
};

// A lazy page is built once the window has drawn its tab as current (the
// tab view's next Paint()); if no paint comes, after this long anyway
static const bigtime_t LAZY_LOAD_FALLBACK = 300000;

//----------------------------------------------------------------------------
// TabHeader
//----------------------------------------------------------------------------

class TabHeader::Private
{
public:
	TabViewTab* m_pcTab;
	StringView* m_pcLabel;
	HLayoutNode* m_pcRoot;
	HLayoutNode* m_pcLead;		// The icon
	HLayoutNode* m_pcTrail;		// The buttons, the menu arrow and the close button
	TabIcon* m_pcIcon;
	TabButton* m_pcMenuButton;
	TabButton* m_pcCloseButton;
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
	m->m_pcIcon = new TabIcon;
	m->m_pcMenuButton = NULL;
	m->m_pcCloseButton = NULL;

	m->m_pcLabel = new StringView( Rect( 0, 0, 1, 1 ), "label", pcTab->GetLabel(), DTF_ALIGN_CENTER );
	m->m_pcLabel->SetAccelShown( true );
	m->m_pcRoot = new HLayoutNode( "content" );
	m->m_pcRoot->SetBorders( Rect( HEADER_PADDING, 0.0f, HEADER_PADDING, 0.0f ) );
	m->m_pcLead = new HLayoutNode( "lead", 0.0f );
	m->m_pcTrail = new HLayoutNode( "trail", 0.0f );
	m->m_pcRoot->AddChild( m->m_pcLead );
	m->m_pcRoot->AddChild( m->m_pcLabel );
	m->m_pcRoot->AddChild( m->m_pcTrail );
	SetRoot( m->m_pcRoot );
}

TabHeader::~TabHeader()
{
	// Views not in the layout now are still ours
	if( m->m_pcIcon->GetParent() == NULL )
		delete m->m_pcIcon;
	if( m->m_pcMenuButton != NULL && m->m_pcMenuButton->GetParent() == NULL )
		delete m->m_pcMenuButton;
	if( m->m_pcCloseButton != NULL && m->m_pcCloseButton->GetParent() == NULL )
		delete m->m_pcCloseButton;
	delete m;
}

// Take every child out of a node, keeping their views
static void clear_node( LayoutNode* pcNode )
{
	const std::vector<LayoutNode*> cNodes = pcNode->GetChildList();
	for( size_t i = 0; i < cNodes.size(); ++i )
	{
		if( cNodes[i]->GetView() != NULL )
			cNodes[i]->SetView( NULL );
		delete cNodes[i];
	}
}

void TabHeader::Rebuild()
{
	TabViewTab::Private* t = m->m_pcTab->m;
	TabView* pcOwner = t->m_pcTabView;
	const bool bVertical = pcOwner != NULL && ( pcOwner->GetTabSide() == ALIGN_LEFT || pcOwner->GetTabSide() == ALIGN_RIGHT );

	// The parts this tab has now
	if( t->m_bMenuButton && m->m_pcMenuButton == NULL )
	{
		TabViewTab* pcTab = m->m_pcTab;
		m->m_pcMenuButton = new TabButton( "tab_menu", graphics::ControlLook::TAB_GLYPH_MENU, NULL, HEADER_BUTTON_SIZE, [this, pcTab]() {
			TabView* pcView = pcTab->GetOwner();
			if( pcView != NULL )
				pcView->_OpenTabMenu( pcTab, m->m_pcMenuButton->ConvertToScreen( Point( 0.0f, m->m_pcMenuButton->GetBounds().bottom + 1.0f ) ) );
		} );
	}
	const bool bClosable = m->m_pcTab->IsClosable();
	if( bClosable && m->m_pcCloseButton == NULL )
	{
		TabViewTab* pcTab = m->m_pcTab;
		m->m_pcCloseButton = new TabButton( "tab_close", graphics::ControlLook::TAB_GLYPH_CLOSE, NULL, HEADER_BUTTON_SIZE, [pcTab]() {
			TabView* pcView = pcTab->GetOwner();
			if( pcView != NULL )
				pcView->_CloseLater( pcTab );
		} );
		m->m_pcCloseButton->SetToolTip( "Close" );
		m->m_pcCloseButton->m_fnSelected = [this]() { return ( GetLookState() & graphics::ControlLook::STATE_SELECTED ) != 0; };
	}

	clear_node( m->m_pcLead );
	clear_node( m->m_pcTrail );
	m->m_pcIcon->m_pcImage = t->m_pcImage;
	if( t->m_pcImage != NULL )
	{
		m->m_pcLead->AddChild( m->m_pcIcon, 0.0f );
		m->m_pcLead->AddChild( new HLayoutSpacer( "icon_gap", ICON_GAP, ICON_GAP ) );
	}
	bool bTrail = false;
	for( size_t i = 0; i < t->m_cButtons.size(); ++i )
	{
		m->m_pcTrail->AddChild( new HLayoutSpacer( "button_gap", i == 0 ? ICON_GAP : BUTTON_GAP, i == 0 ? ICON_GAP : BUTTON_GAP ) );
		m->m_pcTrail->AddChild( t->m_cButtons[i], 0.0f );
		bTrail = true;
	}
	if( t->m_bMenuButton )
	{
		m->m_pcTrail->AddChild( new HLayoutSpacer( "menu_gap", bTrail ? BUTTON_GAP : ICON_GAP, bTrail ? BUTTON_GAP : ICON_GAP ) );
		m->m_pcTrail->AddChild( m->m_pcMenuButton, 0.0f );
		bTrail = true;
	}
	if( bClosable )
	{
		m->m_pcTrail->AddChild( new HLayoutSpacer( "close_gap", bTrail ? BUTTON_GAP : ICON_GAP, bTrail ? BUTTON_GAP : ICON_GAP ) );
		m->m_pcTrail->AddChild( m->m_pcCloseButton, 0.0f );
		bTrail = true;
	}
	m->m_pcRoot->SetBorders( Rect( bVertical ? 10.0f : HEADER_PADDING, 0.0f, bTrail ? HEADER_BUTTON_PADDING : ( bVertical ? 10.0f : HEADER_PADDING ), 0.0f ) );
	m->m_pcLabel->SetAlignment( bVertical ? DTF_ALIGN_LEFT : DTF_ALIGN_CENTER );
	InvalidateLayout();
	Invalidate( true );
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
	if( pcOwner != NULL && !m->m_pcTab->m->m_bLeaving && pcOwner->GetSelection() < uint( pcOwner->GetTabCount() ) && pcOwner->m->m_cTabList[pcOwner->GetSelection()] == m->m_pcTab )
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
	const bool bHover = nCode != MOUSE_EXITED && GetBounds().DoIntersect( cNewPos ) && !m->m_pcTab->m->m_bLeaving;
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
	if( pcOwner == NULL || m->m_pcTab->m->m_bLeaving )
	{
		LayoutView::MouseDown( cPosition, nButtons );
		return;
	}
	if( nButtons == 2 )
	{
		// Its menu, and the tab view's handlers
		pcOwner->_OpenTabMenu( m->m_pcTab, ConvertToScreen( cPosition ) );
		return;
	}
	if( nButtons == 3 )
	{
		// A middle click closes a tab that has a close button
		if( m->m_pcTab->IsClosable() )
			pcOwner->_CloseLater( m->m_pcTab );
		return;
	}
	if( nButtons != 1 )
	{
		LayoutView::MouseDown( cPosition, nButtons );
		return;
	}
	m->m_bPressed = true;
	Invalidate();
	pcOwner->MakeFocus( true );
	const int nIndex = pcOwner->m->IndexOf( m->m_pcTab );
	if( nIndex >= 0 )
		pcOwner->SetSelection( nIndex );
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


void TabHeader::Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics )
{
	graphics::ControlLook* pcLook = graphics::ControlLook::Get();
	const uint32 nState = GetLookState();
	TabView* pcOwner = m->m_pcTab->GetOwner();

	// Where it sits in the row.  A tab just before the current one counts
	// as last, so no divider is drawn against the raised card
	uint32 nPosition = graphics::ControlLook::TAB_MIDDLE;
	if( pcOwner != NULL )
	{
		nPosition |= pcOwner->m->SideFlag();
		const int nCount = pcOwner->GetTabCount();
		const int i = pcOwner->m->IndexOf( m->m_pcTab );
		if( i == 0 )
			nPosition |= graphics::ControlLook::TAB_FIRST;
		if( i < 0 || i == nCount - 1 || uint( i + 1 ) == pcOwner->GetSelection() )
			nPosition |= graphics::ControlLook::TAB_LAST;	// Folding away: no divider
	}
	const Rect cBounds = GetBounds();
	if( nState & graphics::ControlLook::STATE_SELECTED )
	{
		// The strip draws the card, under this; the focus ring once the
		// card is here
		if( ( nState & graphics::ControlLook::STATE_FOCUSED ) && pcOwner->m->m_vCardT >= 1.0f )
		{
			Rect cRing = cBounds;
			cRing.Resize( 2.0f, 2.0f, -2.0f, -2.0f );
			pcLook->DrawFocusRing( cGraphics, this, cRing, nState );
		}
	}
	else
		pcLook->DrawTab( cGraphics, this, cBounds, nPosition, nState );

	// The label: full strength on the current tab, quieter on the others
	const StringView::Style eStyle = ( nState & graphics::ControlLook::STATE_SELECTED ) ? StringView::STYLE_BODY : StringView::STYLE_SECONDARY;
	if( m->m_pcLabel->GetStyle() != eStyle )
		m->m_pcLabel->SetStyle( eStyle );
}

//----------------------------------------------------------------------------
// TabViewTab
//----------------------------------------------------------------------------

View* TabView::Private::Load( TabView* pcOwner, uint nIndex, bool bShow )
{
	if( nIndex >= m_cTabList.size() )
		return NULL;
	TabViewTab* pcTab = m_cTabList[nIndex];
	if( !pcTab->HasViewFactory() )
		return pcTab->GetView();
	std::function<View*()> fnFactory = pcTab->m->m_fnFactory;
	pcTab->m->m_fnFactory = nullptr;
	View* pcView = fnFactory();
	pcTab->SetView( pcView );
	if( pcView != NULL && pcView->GetParent() != pcOwner )
	{
		pcOwner->AddChild( pcView );
		pcView->SetFrame( ClientFrame( pcOwner ) );
		if( !bShow || nIndex != m_nSelectedTab )
			pcView->Show( false );
	}
	m_cLoadedHandlers( nIndex, pcView );
	return pcView;
}

TabViewTab::TabViewTab( const String& cTitle, View* pcView )
{
	m = new Private;
	m->m_cTitle = cTitle;
	m->m_pcView = pcView;
	m->m_pcTabView = NULL;
	m->m_pcImage = NULL;
	m->m_pcMenu = NULL;
	m->m_bMenuButton = false;
	m->m_nClosable = -1;
	m->m_vPresence = 1.0f;
	m->m_bLeaving = false;
	m->m_pcHeader = new TabHeader( this );
}

TabViewTab::~TabViewTab()
{
	m->m_cPresence.cancel();
	if( m->m_pcHeader->GetParent() != NULL )
		m->m_pcHeader->RemoveThis();
	delete m->m_pcHeader;	// With the buttons in it
	delete m->m_pcImage;
	delete m->m_pcMenu;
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

void TabViewTab::SetViewFactory( std::function<View*()> fnFactory )
{
	m->m_fnFactory = fnFactory;
}

bool TabViewTab::HasViewFactory() const
{
	return bool( m->m_fnFactory );
}

void TabViewTab::SetOwner( TabView* pcView )
{
	const bool bChanged = pcView != m->m_pcTabView;
	m->m_pcTabView = pcView;
	// Its close button and alignment follow the tab view
	if( bChanged && pcView != NULL )
		m->m_pcHeader->Rebuild();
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

// The header changed what it holds: lay it and the strip out again
static void header_changed( TabViewTab* pcTab, TabHeader* pcHeader )
{
	pcHeader->Rebuild();
	if( pcTab->GetOwner() != NULL )
		pcTab->GetOwner()->InvalidateTabLayout();
}

void TabViewTab::SetIcon( const String& cIcon )
{
	SetImage( load_icon( cIcon ) );
}

void TabViewTab::SetImage( Image* pcImage )
{
	if( pcImage == m->m_pcImage )
		return;
	delete m->m_pcImage;
	m->m_pcImage = pcImage;
	fit_image( m->m_pcImage, ICON_SIZE );
	header_changed( this, m->m_pcHeader );
}

Image* TabViewTab::GetImage() const
{
	return m->m_pcImage;
}

void TabViewTab::SetMenu( Menu* pcMenu )
{
	if( pcMenu == m->m_pcMenu )
		return;
	delete m->m_pcMenu;
	m->m_pcMenu = pcMenu;
}

Menu* TabViewTab::GetMenu() const
{
	return m->m_pcMenu;
}

void TabViewTab::SetMenuButton( bool bShow )
{
	if( bShow == m->m_bMenuButton )
		return;
	m->m_bMenuButton = bShow;
	header_changed( this, m->m_pcHeader );
}

View* TabViewTab::AddButton( const String& cIcon, const String& cTip, std::function<void()> fnClicked )
{
	return AddButton( load_icon( cIcon ), cTip, fnClicked );
}

View* TabViewTab::AddButton( Image* pcImage, const String& cTip, std::function<void()> fnClicked )
{
	TabButton* pcButton = new TabButton( "tab_button", graphics::ControlLook::TAB_GLYPH_NONE, pcImage, HEADER_BUTTON_SIZE, fnClicked );
	if( cTip != "" )
		pcButton->SetToolTip( cTip );
	m->m_cButtons.push_back( pcButton );
	header_changed( this, m->m_pcHeader );
	return pcButton;
}

void TabViewTab::RemoveButton( View* pcButton )
{
	std::vector<View*>::iterator i = std::find( m->m_cButtons.begin(), m->m_cButtons.end(), pcButton );
	if( i == m->m_cButtons.end() )
		return;
	m->m_cButtons.erase( i );
	header_changed( this, m->m_pcHeader );	// Takes it out of the header
	delete pcButton;
}

void TabViewTab::SetClosable( bool bClosable )
{
	const bool bWas = IsClosable();
	m->m_nClosable = bClosable ? 1 : 0;
	if( IsClosable() != bWas )
		header_changed( this, m->m_pcHeader );
}

void TabViewTab::SetClosableDefault()
{
	const bool bWas = IsClosable();
	m->m_nClosable = -1;
	if( IsClosable() != bWas )
		header_changed( this, m->m_pcHeader );
}

bool TabViewTab::IsClosable() const
{
	if( m->m_nClosable >= 0 )
		return m->m_nClosable != 0;
	return m->m_pcTabView != NULL && m->m_pcTabView->GetTabsClosable();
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
	m->m_pcStrip = new TabStrip;
	m->m_pcStrip->m_fnPaint = [this]( graphics::Graphics& cGraphics ) { m->PaintCard( this, cGraphics ); };
	m->m_pcClip->AddChild( m->m_pcStrip );
	m->m_apcArrows[0] = new TabScrollButton( "tab_scroll_left", graphics::ControlLook::ARROW_LEFT, [this]() { ScrollTabs( -1 ); } );
	m->m_apcArrows[1] = new TabScrollButton( "tab_scroll_right", graphics::ControlLook::ARROW_RIGHT, [this]() { ScrollTabs( 1 ); } );
	for( int i = 0; i < 2; ++i )
	{
		AddChild( m->m_apcArrows[i] );
		m->m_apcArrows[i]->Show( false );
	}
	m->Rebuild();
	m->Layout( this );
}

TabView::~TabView()
{
	m->m_cCardSlide.cancel();
	if( m->m_nLoadTimer >= 0 && GetLooper() != NULL )
		GetLooper()->RemoveTimer( m->m_nLoadTimer );
	// The headers go with their tabs
	for( uint i = 0; i < m->m_cTabList.size(); ++i )
		delete m->m_cTabList[i];
	for( size_t i = 0; i < m->m_cGhosts.size(); ++i )
		delete m->m_cGhosts[i].pcTab;
	delete m->m_pcListMenu;
	delete m;
}

void TabView::FrameSized( const Point & cDelta )
{
	// Keep the current tab in view as the strip's size changes (and when
	// it gets its first real size, after a SetSelection() made earlier)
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
	m->MakePendingRow( this );
	m->Load( this, m->m_nSelectedTab, true );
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
 *	A tab added to a tab view on screen opens out, as the motion setting
 *	allows.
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
	// A folding tab that was after the one before this one stays before it
	if( pcView != NULL && pcView->GetParent() != this )
	{
		AddChild( pcView );
		pcView->SetFrame( m->ClientFrame( this ) );
		if( nIndex != m->m_nSelectedTab )
		{
			pcView->Show( false );
		}
	}
	// A lazy tab that is current is made now if the tab view is in a
	// window, else when it's attached (AllAttached())
	if( nIndex == m->m_nSelectedTab && GetWindow() != NULL )
		m->Load( this, nIndex, true );
	// Out of a window, the strip and its layout wait for AllAttached():
	// remaking them for each tab added costs more with every tab
	if( GetWindow() == NULL )
	{
		m->m_bRowPending = true;
		return ( nIndex );
	}
	m->Rebuild();
	// On screen it opens out
	if( animations_enabled() && m->m_cTabList.size() > 1 )
	{
		pcTab->m->m_vPresence = 0.0f;
		pcTab->m->m_cPresence = animate( 0.0f, 1.0f, [this, pcTab]( float v ) {
			pcTab->m->m_vPresence = v;
			m->Layout( this );
			Flush();
		} ).kind( ANIM_EXPAND ).owner( this ).then( [this]() { m->ShowSelected( this ); Flush(); } );
	}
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
 *	needed.  The tab goes at once, with no animation and without asking
 *	the on_tab_close_requested() handlers: see CloseTab() for that.
 * \param nIndex - The zero based index of the tab to delete.
 * \return Pointer to the view associated with the deleted tab.
 * \sa AppendTab(), InsertTab(), GetTabView(), GetTabTitle(), CloseTab()
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/
View *TabView::DeleteTab( uint nIndex )
{
	return _RemoveTab( nIndex, true );
}

// Take tab nIndex out of the list, and its view out of the tab view (unless
// another tab shows it too); delete the tab if bDelete
View* TabView::_RemoveTab( uint nIndex, bool bDelete )
{
	if( nIndex >= m->m_cTabList.size() )
	{
		return ( NULL );
	}
	uint nOldSelection = m->m_nSelectedTab;
	TabViewTab *pcTab = m->m_cTabList[nIndex];
	View *pcView = pcTab->GetView();
	View *pcPrevSelection = NULL;
	if( m->m_pcPendingTab == pcTab )
		m->m_pcPendingTab = NULL;	// Its page is never built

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
	// Headers folding away after this one go after the one before it
	TabViewTab* pcBefore = nIndex > 0 ? m->m_cTabList[nIndex - 1] : NULL;
	for( size_t i = 0; i < m->m_cGhosts.size(); ++i )
	{
		if( m->m_cGhosts[i].pcAfter == pcTab )
			m->m_cGhosts[i].pcAfter = pcBefore;
	}
	if( bDelete )
	{
		pcTab->SetOwner( NULL );
		delete pcTab;
	}
	m->Rebuild();
	// The card doesn't slide from a tab that has gone
	m->m_cCardSlide.cancel();
	m->m_vCardT = 1.0f;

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
		m->Load( this, m->m_nSelectedTab, false );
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
	m->MakePendingRow( const_cast<TabView*>( this ) );	// The header is in the strip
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
 *	On screen the current tab's card slides to it, as the motion setting
 *	allows.
 * \param nIndex - The zero based index of the tab to select.
 * \param bNotify - Set to true if Invoker::Invoke() should be called.
 * \sa GetSelection(), Invoker::Invoke(), Invoker::SetMessage(), Invoker::SetTarget()
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/
void TabView::SetSelection( uint nIndex, bool bNotify )
{
	if( nIndex == m->m_nSelectedTab || nIndex >= m->m_cTabList.size() )
		return;

	// The card slides from where it is now
	Rect cFrom;
	const bool bSlide = GetWindow() != NULL && m->CardFrame( &cFrom );

	if( m->m_nSelectedTab < m->m_cTabList.size() && m->m_cTabList[m->m_nSelectedTab]->GetView() != NULL )
	{
		m->m_cTabList[m->m_nSelectedTab]->GetView()->Show( false );
	}
	if( m->m_nLoadTimer >= 0 && GetLooper() != NULL )
		GetLooper()->RemoveTimer( m->m_nLoadTimer );
	m->m_nLoadTimer = -1;
	m->m_pcPendingTab = NULL;

	if( bSlide )
	{
		m->m_cCardSlide.cancel();
		m->m_cCardFrom = cFrom;
		m->m_vCardT = 0.0f;
		m->m_cCardSlide = animate( 0.0f, 1.0f, [this]( float t ) {
			m->m_vCardT = t;
			m->m_pcStrip->Invalidate( true );
			Flush();
		} ).kind( ANIM_MOVE ).owner( this );
	}

	// A lazy page can take a while to build.  In a window, the new tab is
	// shown current over an empty card at once, and the page is built when
	// that has been drawn (see Paint()), so a click answers straight away.
	// The selection message and handlers follow the page, so they find it
	// made.  LoadTab() builds a page at once.
	TabViewTab* pcTab = m->m_cTabList[nIndex];
	if( pcTab->HasViewFactory() && GetLooper() != NULL )
	{
		m->m_nSelectedTab = nIndex;
		m->m_pcPendingTab = pcTab;
		m->m_bPendingNotify = bNotify;
		m->ShowSelected( this );
		m->RedrawHeaders();
		Invalidate( m->PageFrame( this ) );
		Flush();
		m->m_nLoadTimer = GetLooper()->AddTimer( this, LAZY_LOAD_FALLBACK, true, [this]() {
			m->m_nLoadTimer = -1;
			_BuildPending();
		} );
		return;
	}
	m->m_nSelectedTab = nIndex;
	m->ShowSelected( this );
	m->RedrawHeaders();
	_ShowCurrent( bNotify );
}

// Build the page of the lazy tab shown current in SetSelection(), if it
// is still the current one
void TabView::_BuildPending()
{
	TabViewTab* pcTab = m->m_pcPendingTab;
	m->m_pcPendingTab = NULL;
	if( m->m_nLoadTimer >= 0 && GetLooper() != NULL )
		GetLooper()->RemoveTimer( m->m_nLoadTimer );
	m->m_nLoadTimer = -1;
	const uint nNow = m->m_nSelectedTab;
	if( pcTab == NULL || nNow >= m->m_cTabList.size() || m->m_cTabList[nNow] != pcTab )
		return;
	_ShowCurrent( m->m_bPendingNotify );
}

// Make (if lazy) and show the current tab's page, then tell the target
void TabView::_ShowCurrent( bool bNotify )
{
	const uint nIndex = m->m_nSelectedTab;
	m->Load( this, nIndex, false );	// Added hidden: shown just below
	View *pcView = m->m_cTabList[nIndex]->GetView();
	if( pcView != NULL )
	{
		pcView->SetFrame( m->ClientFrame( this ) );
		pcView->Show( true );
		pcView->MakeFocus( true );
	}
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

int TabView::AppendLazyTab( const String& cTitle, ViewFactory fnFactory )
{
	return InsertLazyTab( m->m_cTabList.size(), cTitle, fnFactory );
}

int TabView::InsertLazyTab( uint nIndex, const String& cTitle, ViewFactory fnFactory )
{
	TabViewTab* pcTab = new TabViewTab( cTitle );
	pcTab->SetViewFactory( fnFactory );
	return InsertTab( nIndex, pcTab, NULL );
}

bool TabView::IsTabLoaded( uint nIndex ) const
{
	return nIndex < m->m_cTabList.size() && !m->m_cTabList[nIndex]->HasViewFactory();
}

View* TabView::LoadTab( uint nIndex )
{
	View* pcView = m->Load( this, nIndex, true );
	Flush();
	return pcView;
}

HandlerId TabView::on_tab_loaded( TabLoadedHandler fnHandler )
{
	return m->m_cLoadedHandlers.Add( fnHandler, fnHandler ? m->NextId() : 0 );
}

void TabView::ScrollTabs( int nDirection )
{
	if( nDirection == 0 || m->m_cTabList.empty() )
		return;
	const std::vector<float> cEdges = m->HeaderEdges( this );
	const int nCount = int( cEdges.size() ) - 1;
	const float vVisible = m->AlongLength( m->m_pcClip->GetBounds() );
	const float vOffset = m->m_vScrollOffset;
	if( nDirection < 0 )
	{
		// Show whole the last tab cut by (or past) the near edge
		for( int i = nCount - 1; i >= 0; --i )
		{
			if( cEdges[i] + vOffset < -0.5f )
			{
				m->m_vScrollOffset = -cEdges[i];
				break;
			}
		}
	}
	else
	{
		// Show whole the first tab cut by (or past) the far edge
		for( int i = 0; i < nCount; ++i )
		{
			if( cEdges[i + 1] + vOffset > vVisible + 0.5f )
			{
				m->m_vScrollOffset = vVisible - cEdges[i + 1];
				break;
			}
		}
	}
	m->Layout( this );
	if( m->m_vScrollOffset != vOffset )
		Flush();
}

bool TabView::IsTabStripScrollable() const
{
	return m->NeedsArrows( const_cast<TabView*>( this ) );
}

LayoutView* TabView::GetTabStrip() const
{
	m->MakePendingRow( const_cast<TabView*>( this ) );
	return m->m_pcStrip;
}

void TabView::InvalidateTabLayout()
{
	for( uint i = 0; i < m->m_cTabList.size(); ++i )
		m->m_cTabList[i]->GetHeader()->InvalidateLayout();
	m->Layout( this );
	m->RedrawHeaders();
	Invalidate();
	Flush();
}

void TabView::SetTabSide( alignment eSide )
{
	if( eSide != ALIGN_BOTTOM && eSide != ALIGN_LEFT && eSide != ALIGN_RIGHT )
		eSide = ALIGN_TOP;
	if( eSide == m->m_eSide )
		return;
	m->m_eSide = eSide;
	m->m_vScrollOffset = 0.0f;
	m->m_cCardSlide.cancel();
	m->m_vCardT = 1.0f;
	// The labels sit at the left down the side, in the middle across
	for( uint i = 0; i < m->m_cTabList.size(); ++i )
		m->m_cTabList[i]->GetHeader()->Rebuild();
	for( size_t i = 0; i < m->m_cGhosts.size(); ++i )
		m->m_cGhosts[i].pcTab->GetHeader()->Rebuild();
	m->Layout( this );
	m->ShowSelected( this );
	Invalidate( true );
	Flush();
}

alignment TabView::GetTabSide() const
{
	return m->m_eSide;
}

void TabView::SetTabsClosable( bool bClosable )
{
	if( bClosable == m->m_bClosable )
		return;
	m->m_bClosable = bClosable;
	for( uint i = 0; i < m->m_cTabList.size(); ++i )
		m->m_cTabList[i]->GetHeader()->Rebuild();
	InvalidateTabLayout();
}

bool TabView::GetTabsClosable() const
{
	return m->m_bClosable;
}

bool TabView::CloseTab( uint nIndex )
{
	if( nIndex >= m->m_cTabList.size() )
		return false;
	// Asked in turn; the first no keeps it
	const std::vector<std::pair<HandlerId, CloseRequestHandler> > cAsk = m->m_cCloseRequests;
	for( size_t i = 0; i < cAsk.size(); ++i )
	{
		if( cAsk[i].second && !cAsk[i].second( nIndex ) )
			return false;
	}
	if( nIndex >= m->m_cTabList.size() )
		return false;	// A handler took it out

	TabViewTab* pcTab = m->m_cTabList[nIndex];
	TabViewTab* pcBefore = nIndex > 0 ? m->m_cTabList[nIndex - 1] : NULL;
	// Its header stays, folding away where it was: after the tab before
	// it, and before the headers folding away after it
	size_t nGhost = m->m_cGhosts.size();
	for( size_t i = 0; i < m->m_cGhosts.size(); ++i )
	{
		if( m->m_cGhosts[i].pcAfter == pcTab )
		{
			nGhost = i;
			break;
		}
	}
	pcTab->m->m_bLeaving = true;
	pcTab->m->m_cPresence.cancel();
	m->m_cGhosts.insert( m->m_cGhosts.begin() + nGhost, Private::Ghost{ pcTab, pcBefore } );
	View* pcView = _RemoveTab( nIndex, false );

	// The view is the handlers' to keep (by giving it a parent); else it goes
	m->m_cClosedHandlers( nIndex, pcView );
	bool bShared = false;
	for( uint i = 0; i < m->m_cTabList.size(); ++i )
	{
		if( m->m_cTabList[i]->GetView() == pcView )
			bShared = true;
	}
	if( pcView != NULL && !bShared && pcView->GetParent() == NULL )
		delete pcView;

	// Fold the header away, then delete the tab.  Off screen (or with no
	// motion) that is all done before animate() returns, tab and all: only
	// keep the handle in a tab still folding
	const float vFrom = pcTab->m->m_vPresence;
	Animation cFold = animate( vFrom, 0.0f, [this, pcTab]( float v ) {
		pcTab->m->m_vPresence = v;
		m->Layout( this );
		Flush();
	} ).kind( ANIM_EXPAND ).owner( this ).then( [this, pcTab]() {
		for( size_t i = 0; i < m->m_cGhosts.size(); ++i )
		{
			if( m->m_cGhosts[i].pcTab == pcTab )
			{
				m->m_cGhosts.erase( m->m_cGhosts.begin() + i );
				break;
			}
		}
		// The ones folding after it go after the one before it
		for( size_t i = 0; i < m->m_cGhosts.size(); ++i )
		{
			if( m->m_cGhosts[i].pcAfter == pcTab )
				m->m_cGhosts[i].pcAfter = NULL;
		}
		pcTab->SetOwner( NULL );
		delete pcTab;
		m->Layout( this );
		m->ShowSelected( this );
		m->m_pcClip->Invalidate( true );	// Where it was
		m->RedrawHeaders();
		Flush();
	} );
	for( size_t i = 0; i < m->m_cGhosts.size(); ++i )
	{
		if( m->m_cGhosts[i].pcTab == pcTab )
			pcTab->m->m_cPresence = cFold;
	}
	return true;
}

// Close a tab from its close button or a middle click: after the click is
// done with, as closing deletes the header and its buttons
void TabView::_CloseLater( TabViewTab* pcTab )
{
	Looper* pcLooper = GetLooper();
	if( pcLooper == NULL )
	{
		const int nIndex = m->IndexOf( pcTab );
		if( nIndex >= 0 )
			CloseTab( nIndex );
		return;
	}
	pcLooper->Post( [this, pcTab]() {
		const int nIndex = m->IndexOf( pcTab );
		if( nIndex >= 0 )
			CloseTab( nIndex );
	} );
}

void TabView::_OpenTabMenu( TabViewTab* pcTab, const Point& cScreenPos )
{
	const int nIndex = m->IndexOf( pcTab );
	if( nIndex < 0 )
		return;
	if( pcTab->m->m_pcMenu != NULL && pcTab->m->m_pcMenu->GetWindow() == NULL )
		pcTab->m->m_pcMenu->Open( cScreenPos );
	m->m_cMenuHandlers( nIndex, cScreenPos );
}

HandlerId TabView::on_tab_close_requested( CloseRequestHandler fnHandler )
{
	if( !fnHandler )
		return 0;
	const HandlerId nId = m->NextId();
	m->m_cCloseRequests.push_back( std::make_pair( nId, fnHandler ) );
	return nId;
}

HandlerId TabView::on_tab_closed( TabClosedHandler fnHandler )
{
	return m->m_cClosedHandlers.Add( fnHandler, fnHandler ? m->NextId() : 0 );
}

HandlerId TabView::on_tab_menu( TabMenuHandler fnHandler )
{
	return m->m_cMenuHandlers.Add( fnHandler, fnHandler ? m->NextId() : 0 );
}

void TabView::SetNewTabButton( bool bShow )
{
	if( bShow == ( m->m_pcNewButton != NULL ) )
		return;
	if( bShow )
	{
		m->m_pcNewButton = new TabButton( "tab_new", graphics::ControlLook::TAB_GLYPH_ADD, NULL, STRIP_BUTTON_SIZE, [this]() { m->m_cNewTabHandlers(); } );
		m->m_pcNewButton->SetToolTip( "New tab" );
		AddChild( m->m_pcNewButton );
	}
	else
	{
		RemoveChild( m->m_pcNewButton );
		delete m->m_pcNewButton;
		m->m_pcNewButton = NULL;
	}
	InvalidateTabLayout();
}

HandlerId TabView::on_new_tab( std::function<void()> fnHandler )
{
	return m->m_cNewTabHandlers.Add( fnHandler, fnHandler ? m->NextId() : 0 );
}

void TabView::SetTabListButton( bool bShow )
{
	if( bShow == ( m->m_pcListButton != NULL ) )
		return;
	if( bShow )
	{
		m->m_pcListButton = new TabButton( "tab_list", graphics::ControlLook::TAB_GLYPH_LIST, NULL, STRIP_BUTTON_SIZE, [this]() {
			if( m->m_pcListMenu != NULL && m->m_pcListMenu->GetWindow() != NULL )
				return;		// Open
			delete m->m_pcListMenu;
			m->m_pcListMenu = new Menu( Rect(), "tabs", ITEMS_IN_COLUMN );
			for( uint i = 0; i < m->m_cTabList.size(); ++i )
			{
				Message* pcMsg = new Message( M_TABVIEW_SELECT );
				pcMsg->AddInt32( "index", i );
				m->m_pcListMenu->AddItem( new CheckMenu( m->m_cTabList[i]->GetLabel(), pcMsg, i == m->m_nSelectedTab ) );
			}
			m->m_pcListMenu->SetTargetForItems( this );
			m->m_pcListMenu->Open( m->m_pcListButton->ConvertToScreen( Point( 0.0f, m->m_pcListButton->GetBounds().bottom + 1.0f ) ) );
		} );
		m->m_pcListButton->SetToolTip( "All tabs" );
		AddChild( m->m_pcListButton );
	}
	else
	{
		RemoveChild( m->m_pcListButton );
		delete m->m_pcListButton;
		m->m_pcListButton = NULL;
	}
	InvalidateTabLayout();
}

View* TabView::AddStripButton( const String& cIcon, const String& cTip, std::function<void()> fnClicked )
{
	TabButton* pcButton = new TabButton( "tab_strip_button", graphics::ControlLook::TAB_GLYPH_NONE, load_icon( cIcon ), STRIP_BUTTON_SIZE, fnClicked );
	if( cTip != "" )
		pcButton->SetToolTip( cTip );
	m->m_cUserButtons.push_back( pcButton );
	AddChild( pcButton );
	InvalidateTabLayout();
	return pcButton;
}

void TabView::RemoveStripButton( View* pcButton )
{
	std::vector<View*>::iterator i = std::find( m->m_cUserButtons.begin(), m->m_cUserButtons.end(), pcButton );
	if( i == m->m_cUserButtons.end() )
		return;
	m->m_cUserButtons.erase( i );
	RemoveChild( pcButton );
	delete pcButton;
	InvalidateTabLayout();
}

HandlerId TabView::on_selection_changed( SelectionHandler fnHandler )
{
	return m->m_cSelectionHandlers.Add( fnHandler, fnHandler ? m->NextId() : 0 );
}

bool TabView::remove_handler( HandlerId nId )
{
	if( m->m_cSelectionHandlers.Remove( nId ) )
		return true;
	if( m->m_cLoadedHandlers.Remove( nId ) )
		return true;
	if( m->m_cClosedHandlers.Remove( nId ) || m->m_cMenuHandlers.Remove( nId ) || m->m_cNewTabHandlers.Remove( nId ) )
		return true;
	for( size_t i = 0; i < m->m_cCloseRequests.size(); ++i )
	{
		if( m->m_cCloseRequests[i].first == nId )
		{
			m->m_cCloseRequests.erase( m->m_cCloseRequests.begin() + i );
			return true;
		}
	}
	return View::remove_handler( nId );
}

void TabView::HandleMessage( Message* pcMessage )
{
	if( pcMessage->GetCode() == M_TABVIEW_SELECT )
	{
		int32 nIndex = -1;
		if( pcMessage->FindInt32( "index", &nIndex ) == 0 && nIndex >= 0 )
			SetSelection( nIndex );
		return;
	}
	View::HandleMessage( pcMessage );
}

void TabView::MouseDown( const Point & cPosition, uint32 nButtons )
{
	// A press in the strip may become a drag that scrolls it
	if( nButtons == 1 && m->BarFrame( this ).DoIntersect( cPosition ) )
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
		const float vDelta = m->Vertical() ? cNewPos.y - m->m_cHitPos.y : cNewPos.x - m->m_cHitPos.x;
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
	case VK_UP_ARROW:
		if( m->m_nSelectedTab > 0 )
		{
			SetSelection( m->m_nSelectedTab - 1 );
		}
		break;
	case VK_RIGHT_ARROW:
	case VK_DOWN_ARROW:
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
		// A lazy tab's page isn't made yet, so how big it may grow isn't
		// known: don't let the tab view be capped at the size of its strip
		if( bLargest && m->m_cTabList[i]->HasViewFactory() )
			return Point( COORD_MAX, COORD_MAX );
		if( m->m_cTabList[i]->GetView() != NULL )
		{
			Point cTmp = m->m_cTabList[i]->GetView()->GetPreferredSize( bLargest );
			cSize.x = std::max( cSize.x, cTmp.x );
			cSize.y = std::max( cSize.y, cTmp.y );
		}
	}
	if( bLargest && ( cSize.x >= COORD_MAX || cSize.y >= COORD_MAX ) )
		return Point( COORD_MAX, COORD_MAX );
	TabView* pcThis = const_cast<TabView*>( this );
	const float vThick = m->Thickness( pcThis ) + PAGE_GAP;
	const float vButtons = m->StripButtons().size() * STRIP_BUTTON_SIZE;
	cSize.x += PAGE_PADDING * 2.0f;
	cSize.y += PAGE_PADDING * 2.0f;
	if( m->Vertical() )
	{
		cSize.x += vThick;
		if( !bLargest )
			cSize.y = std::max( cSize.y, m->m_cTabList.size() * m->RowHeight( pcThis ) + ( vButtons > 0.0f ? m->RowHeight( pcThis ) : 0.0f ) + STRIP_PADDING * 2.0f );
	}
	else
	{
		cSize.y += vThick;
		if( !bLargest )
			cSize.x = std::max( cSize.x, m->TotalWidth() + vButtons + STRIP_PADDING * 2.0f );
	}
	return ( cSize );
}


void TabView::Paint( const Rect & cUpdateRect, graphics::Graphics& cGraphics )
{
	graphics::ControlLook* pcLook = graphics::ControlLook::Get();
	pcLook->DrawTabBar( cGraphics, this, m->BarFrame( this ), 0 );
	pcLook->DrawTabPage( cGraphics, this, m->PageFrame( this ), 0 );

	// The new current tab and its empty card are drawn: build its page
	// once the rest of this update is drawn too
	if( m->m_pcPendingTab != NULL && GetLooper() != NULL )
	{
		TabViewTab* pcTab = m->m_pcPendingTab;
		GetLooper()->Post( [this, pcTab]() { _BuildWhenDrawn( pcTab ); } );
	}
}

// Build the pending page once the window has handled every paint of this
// update.  The appserver sends one paint per view (the tab view, then the tab
// headers and what was under the old page), and a backbuffered window only
// reaches the screen when they are all done: building after the tab view's
// own paint would hold the rest back until the page is made.
void TabView::_BuildWhenDrawn( TabViewTab* pcTab )
{
	if( m->m_pcPendingTab != pcTab )
		return;
	Window* pcWnd = GetWindow();
	if( pcWnd != NULL )
	{
		// Have the appserver send what paints it has left for us, and
		// look again after them if there are any
		pcWnd->Sync();
		pcWnd->SpoolMessages();
		MessageQueue* pcQueue = pcWnd->GetMessageQueue();
		pcQueue->Lock();
		const bool bMore = pcQueue->FindMessage( M_PAINT, 0 ) != NULL;
		pcQueue->Unlock();
		if( bMore )
		{
			pcWnd->Post( [this, pcTab]() { _BuildWhenDrawn( pcTab ); } );
			return;
		}
	}
	_BuildPending();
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
