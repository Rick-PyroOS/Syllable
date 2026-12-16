/*  libos - ItemList and ItemDelegate
 *  Copyright (C) 2026 The Pyro developers
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 */

#include <gui/itemlist.h>
#include <gui/bitmap.h>
#include <gui/menu.h>
#include <gui/scrollbar.h>
#include <gui/window.h>
#include <util/application.h>
#include <util/looper.h>
#include <util/message.h>
#include <graphics/controllook.h>
#include <graphics/colour.h>
#include <graphics/graphics_base.h>
#include <graphics/penstyle.h>
#include <graphics/textlayout.h>
#include <graphics/textmetrics.h>

#include "itemlistcore.h"
#include <gui/vectorimage.h>

#include <algorithm>
#include <map>
#include <util/locker.h>
#include <ctype.h>
#include <math.h>
#include <memory>

using namespace os;
using graphics::ControlLook;

enum
{
	M_IL_SCROLLED = 0x494c0001
};

static const HandlerId FIRST_LIST_HANDLER = 0x48000000;
static const bigtime_t TYPE_SELECT_TIMEOUT = 1000000;
// Grid mode: the space around the tiles and between them
static const float GRID_PAD = 8.0f;
static const float GRID_GAP = 8.0f;
// Tree mode: the indent per level, and the expander's box
static const float TREE_INDENT = 16.0f;
static const float EXPANDER_SIZE = 16.0f;

// The view's height and width; 0 before a layout gives it a size (a
// default Rect() is 999999 to -999999, so its "height" is negative)
static float view_height( const View* pcView )
{
	return std::max( 0.0f, pcView->GetBounds().Height() + 1.0f );
}

static float view_width( const View* pcView )
{
	return std::max( 0.0f, pcView->GetBounds().Width() + 1.0f );
}

// ===========================================================================
// ItemDelegate

ItemDelegate::ItemDelegate()
{
}

ItemDelegate::~ItemDelegate()
{
}

// One line of the default font, as Pango lays it out
static float text_height()
{
	return ceil( graphics::MeasureText( "Ag", false ).y );
}

float ItemDelegate::GetRowHeight( ItemList* pcList )
{
	float vLine = text_height();
	// A table: one line, or the icon, with padding
	if( pcList->GetColumnCount() > 0 )
		return std::max( pcList->GetIconSize() + 8.0f, vLine + 12.0f );
	// Room for the icon, or two lines of text, with padding
	return std::max( pcList->GetIconSize() + 12.0f, 2.0f * vLine + 10.0f );
}

float ItemDelegate::GetSectionHeight( ItemList* pcList )
{
	return text_height() + 12.0f;
}

// The layouts of the lines drawn lately, by text and alignment.  A
// TextLayout makes its own Pango context and shapes its text when it is
// measured; drawing the same rows again (scrolling, hover, selection)
// reuses both.  Shared by every list in the process (the windows draw from
// their own threads, so it is locked); emptied when it gets big
typedef std::pair<std::string, int> LineKey;
static const size_t MAX_CACHED_LINES = 1024;
static os::Locker* g_pcLineLock = new os::Locker( "itemlist_lines" );
static std::map<LineKey, graphics::TextLayout*>* g_pcLines = new std::map<LineKey, graphics::TextLayout*>;

// Text in one line, cut with "..." when it doesn't fit
static void draw_line( graphics::Graphics& cGraphics, const Rect& cRect, const String& cText, const graphics::Colour& cColour,
		       graphics::eAlignmentMode eAlign = graphics::TEXTLAYOUT_ALIGN_LEFT )
{
	if( cText.empty() || cRect.Width() < 4.0f )
		return;
	os::AutoLocker cLock( g_pcLineLock );
	LineKey cKey( cText.const_str(), ( int )eAlign );
	std::map<LineKey, graphics::TextLayout*>::iterator i = g_pcLines->find( cKey );
	graphics::TextLayout* pcLayout;
	if( i != g_pcLines->end() )
		pcLayout = i->second;
	else
	{
		if( g_pcLines->size() >= MAX_CACHED_LINES )
		{
			for( i = g_pcLines->begin(); i != g_pcLines->end(); ++i )
				delete i->second;
			g_pcLines->clear();
		}
		pcLayout = new graphics::TextLayout();
		pcLayout->SetText( cText );
		pcLayout->SetEllipsize( graphics::TEXTLAYOUT_ELLIPSIZE_END );
		pcLayout->SetSingleParagraphMode( true );
		pcLayout->SetAlignment( eAlign );
		pcLayout->SetVertAlignment( graphics::TEXTLAYOUT_ALIGN_MIDDLE );
		( *g_pcLines )[cKey] = pcLayout;
	}
	graphics::PenStyle cPen( cColour );
	cGraphics.SetPen( cPen );
	cGraphics.DrawTextLayout( cRect, *pcLayout );
}

// A row's check box (ItemData::eCheck): its size, and where it goes when
// the row's content starts at vLeft
static const float CHECK_SIZE = 14.0f;
static Rect check_rect_at( float vLeft, const Rect& cRow )
{
	float vTop = floor( cRow.top + ( cRow.Height() + 1.0f - CHECK_SIZE ) / 2.0f );
	return Rect( vLeft, vTop, vLeft + CHECK_SIZE - 1.0f, vTop + CHECK_SIZE - 1.0f );
}

// The check box's state: STATE_CHECKED when ticked, dimmed with the row
static uint32 check_state( const ItemData& sItem, uint32 nRowState )
{
	uint32 nState = 0;
	if( sItem.eCheck == ItemData::CHECK_ON )
		nState |= ControlLook::STATE_CHECKED;
	if( !sItem.bEnabled || ( nRowState & ControlLook::STATE_DISABLED ) )
		nState |= ControlLook::STATE_DISABLED;
	return nState;
}

// The expander's state: STATE_CHECKED when open, and the row's
static uint32 expander_state( const ItemData& sItem, uint32 nRowState )
{
	uint32 nState = nRowState;
	if( sItem.eExpander == ItemData::EXPANDER_EXPANDED )
		nState |= ControlLook::STATE_CHECKED;
	return nState;
}

// An item's icon in cDst: its Image (a VectorImage in the row's text
// colour cText), else its Bitmap
static void draw_item_icon( graphics::Graphics& cGraphics, ItemList* pcList, const ItemData& sItem, const Rect& cDst,
			    const graphics::Colour& cText, bool bEnabled )
{
	VectorImage* pcVector = dynamic_cast<VectorImage*>( sItem.pcImage );
	if( pcVector != NULL )
	{
		pcVector->Draw( cGraphics, cDst, &cText, ( bEnabled || pcVector->IsMonochrome() ) ? 1.0 : 0.5 );
		return;
	}
	if( sItem.pcImage != NULL )
	{
		ControlLook::Get()->DrawIcon( cGraphics, pcList, sItem.pcImage, cDst, bEnabled ? 0 : ControlLook::STATE_DISABLED );
		return;
	}
	graphics::eOperator eOld = cGraphics.GetOperator();
	cGraphics.SetOperator( graphics::OPERATOR_OVER );
	cGraphics.DrawBitmap( sItem.pcIcon, sItem.pcIcon->GetBounds(), cDst );
	cGraphics.SetOperator( eOld );
}

void ItemDelegate::DrawItem( graphics::Graphics& cGraphics, ItemList* pcList, const Rect& cRect, ItemIndex nIndex,
			     const ItemData& sItem, uint32 nState )
{
	ControlLook* pcLook = ControlLook::Get();
	if( sItem.eKind == ItemData::SECTION )
	{
		pcLook->DrawSectionHeader( cGraphics, pcList, cRect, sItem.cTitle, nState );
		return;
	}
	pcLook->DrawListRow( cGraphics, pcList, cRect, nIndex, nState );

	graphics::Colour cText( graphics::Colour::COL_TEXT );
	graphics::Colour cBackground( graphics::Colour::COL_NORMAL );
	if( nState & ControlLook::STATE_SELECTED )
	{
		// The same colours the look fills the row with: the quieter pair
		// when the list doesn't have the focus
		graphics::Colour cSelBack;
		uint32 nSelState = nState;
		if( !( nState & ControlLook::STATE_FOCUSED ) )
			nSelState |= ControlLook::STATE_INACTIVE_WINDOW;
		pcLook->GetSelectionColours( pcList, nSelState, cSelBack, cText );
		cBackground = cSelBack;
	}
	graphics::Colour cQuiet;
	graphics::Colour cDim( cText.m_nRed * 0.4 + cBackground.m_nRed * 0.6, cText.m_nGreen * 0.4 + cBackground.m_nGreen * 0.6,
			       cText.m_nBlue * 0.4 + cBackground.m_nBlue * 0.6 );
	cQuiet = graphics::Colour( cText.m_nRed * 0.65 + cBackground.m_nRed * 0.35, cText.m_nGreen * 0.65 + cBackground.m_nGreen * 0.35,
				   cText.m_nBlue * 0.65 + cBackground.m_nBlue * 0.35 );
	if( !sItem.bEnabled || ( nState & ControlLook::STATE_DISABLED ) )
		cText = cQuiet = cDim;

	// A table: one cell per column
	if( pcList->GetColumnCount() > 0 )
	{
		for( int c = 0; c < pcList->GetColumnCount(); ++c )
		{
			Rect cCell = pcList->GetCellRect( nIndex, c );
			cCell.top = cRect.top;
			cCell.bottom = cRect.bottom;
			cCell.left += ( c == 0 ) ? 12.0f : 8.0f;
			// Columns wider than the list are cut at the row's end, not
			// drawn on under the scroll bar
			cCell.right = std::min( cCell.right, cRect.right ) - 8.0f;
			if( !cCell.IsValid() || cCell.Width() < 4.0f )
				continue;
			if( c == 0 )
			{
				if( pcList->GetModel() != NULL && pcList->GetModel()->IsTree() )
				{
					Rect cExpander = pcList->GetExpanderRect( nIndex );
					if( sItem.eExpander != ItemData::EXPANDER_NONE )
						pcLook->DrawTreeExpander( cGraphics, pcList, cExpander, expander_state( sItem, nState ) );
					cCell.left = cExpander.right + 5.0f;
				}
				if( sItem.eCheck != ItemData::CHECK_NONE )
				{
					Rect cBox = check_rect_at( cCell.left, cRect );
					pcLook->DrawCheckBox( cGraphics, pcList, cBox, check_state( sItem, nState ) );
					cCell.left = cBox.right + 7.0f;
				}
				if( sItem.pcIcon != NULL || sItem.pcImage != NULL )
				{
					float vIcon = pcList->GetIconSize();
					float vTop = floor( cCell.top + ( cCell.Height() + 1.0f - vIcon ) / 2.0f );
					draw_item_icon( cGraphics, pcList, sItem, Rect( cCell.left, vTop, cCell.left + vIcon - 1, vTop + vIcon - 1 ), cText,
							sItem.bEnabled && !( nState & ControlLook::STATE_DISABLED ) );
					cCell.left += vIcon + 8.0f;
				}
				draw_line( cGraphics, cCell, sItem.cTitle, cText, pcList->GetColumnAlignment( 0 ) );
			}
			else if( c - 1 < ( int )sItem.cCells.size() )
				draw_line( cGraphics, cCell, sItem.cCells[c - 1], ( nState & ControlLook::STATE_SELECTED ) ? cText : cQuiet,
					   pcList->GetColumnAlignment( c ) );
		}
		return;
	}

	Rect r( cRect.left + 12.0f, cRect.top, cRect.right - 12.0f, cRect.bottom );

	// A tree: the indent, and the expander (or its room, for a leaf)
	if( pcList->GetModel() != NULL && pcList->GetModel()->IsTree() )
	{
		Rect cExpander = pcList->GetExpanderRect( nIndex );
		if( sItem.eExpander != ItemData::EXPANDER_NONE )
			pcLook->DrawTreeExpander( cGraphics, pcList, cExpander, expander_state( sItem, nState ) );
		r.left = cExpander.right + 5.0f;
	}

	// Check box
	if( sItem.eCheck != ItemData::CHECK_NONE )
	{
		Rect cBox = check_rect_at( r.left, cRect );
		pcLook->DrawCheckBox( cGraphics, pcList, cBox, check_state( sItem, nState ) );
		r.left = cBox.right + 7.0f;
	}

	// Icon
	if( sItem.pcIcon != NULL || sItem.pcImage != NULL )
	{
		float vIcon = pcList->GetIconSize();
		float vTop = floor( r.top + ( r.Height() + 1.0f - vIcon ) / 2.0f );
		draw_item_icon( cGraphics, pcList, sItem, Rect( r.left, vTop, r.left + vIcon - 1, vTop + vIcon - 1 ), cText,
				sItem.bEnabled && !( nState & ControlLook::STATE_DISABLED ) );
		r.left += vIcon + 10.0f;
	}

	// Right end: the shortcut's key cap, then the accessory text
	if( !sItem.cShortcut.empty() )
	{
		Point cSize = pcLook->GetKeyCapSize( pcList, sItem.cShortcut );
		float vTop = floor( r.top + ( r.Height() + 1.0f - cSize.y ) / 2.0f );
		Rect cCap( r.right - cSize.x + 1, vTop, r.right, vTop + cSize.y - 1 );
		pcLook->DrawKeyCap( cGraphics, pcList, cCap, sItem.cShortcut, nState );
		r.right = cCap.left - 8.0f;
	}
	if( !sItem.cAccessory.empty() )
	{
		float vWidth = std::min( ( float )ceil( graphics::MeasureText( sItem.cAccessory, false ).x ), ( r.Width() + 1.0f ) / 2.0f );
		draw_line( cGraphics, Rect( r.right - vWidth + 1, r.top, r.right, r.bottom ), sItem.cAccessory, cQuiet,
			   graphics::TEXTLAYOUT_ALIGN_RIGHT );
		r.right -= vWidth + 10.0f;
	}

	// Title, and the subtitle under it
	if( sItem.cSubtitle.empty() )
		draw_line( cGraphics, r, sItem.cTitle, cText );
	else
	{
		float vMid = floor( ( r.top + r.bottom ) / 2.0f );
		draw_line( cGraphics, Rect( r.left, r.top + 3.0f, r.right, vMid ), sItem.cTitle, cText );
		draw_line( cGraphics, Rect( r.left, vMid + 1.0f, r.right, r.bottom - 3.0f ), sItem.cSubtitle, cQuiet );
	}
}

void ItemDelegate::DrawTile( graphics::Graphics& cGraphics, ItemList* pcList, const Rect& cRect, ItemIndex nIndex,
			     const ItemData& sItem, uint32 nState )
{
	ControlLook* pcLook = ControlLook::Get();
	const bool bIcons = pcList->GetGridStyle() == ItemList::GRID_ICONS;
	if( !bIcons )
		pcLook->DrawGridTile( cGraphics, pcList, cRect, nState );

	graphics::Colour cText( graphics::Colour::COL_TEXT );
	graphics::Colour cBackground( graphics::Colour::COL_NORMAL );
	if( nState & ControlLook::STATE_SELECTED )
	{
		graphics::Colour cSelBack;
		uint32 nSelState = nState;
		if( !( nState & ControlLook::STATE_FOCUSED ) )
			nSelState |= ControlLook::STATE_INACTIVE_WINDOW;
		pcLook->GetSelectionColours( pcList, nSelState, cSelBack, cText );
		cBackground = cSelBack;
	}
	double vQuiet = ( !sItem.bEnabled || ( nState & ControlLook::STATE_DISABLED ) ) ? 0.6 : 0.35;
	graphics::Colour cQuiet( cText.m_nRed * ( 1.0 - vQuiet ) + cBackground.m_nRed * vQuiet,
				 cText.m_nGreen * ( 1.0 - vQuiet ) + cBackground.m_nGreen * vQuiet,
				 cText.m_nBlue * ( 1.0 - vQuiet ) + cBackground.m_nBlue * vQuiet );
	if( !sItem.bEnabled || ( nState & ControlLook::STATE_DISABLED ) )
		cText = cQuiet;

	// Two lines at the bottom for the title and subtitle, the icon centred
	// in the rest.  The room is the same with or without a subtitle, so
	// the icons and titles of a row line up
	const float vLine = text_height();
	const int nLines = sItem.cSubtitle.empty() ? 1 : 2;
	Rect cInner( cRect.left + 6.0f, cRect.top + 8.0f, cRect.right - 6.0f, cRect.bottom - 6.0f );
	if( !cInner.IsValid() )
		return;
	float vTextTop = cInner.bottom - 2.0f * vLine + 1.0f;
	if( bIcons )
	{
		// The highlight goes round the icon and the label, not the tile;
		// the keyboard's item gets the focus ring (STATE_ACTIVE) in a
		// multi-select list, where it can be apart from the selection
		float vWidth = pcList->GetIconSize();
		vWidth = std::max( vWidth, std::min( pcList->MeasureText( sItem.cTitle, false ).x, cInner.Width() + 1.0f ) );
		if( nLines == 2 )
			vWidth = std::max( vWidth, std::min( pcList->MeasureText( sItem.cSubtitle, false ).x, cInner.Width() + 1.0f ) );
		vWidth = std::min( vWidth + 12.0f, cRect.Width() + 1.0f - 4.0f );
		float vCentre = floor( ( cRect.left + cRect.right + 1.0f ) / 2.0f );
		Rect cHighlight( floor( vCentre - vWidth / 2.0f ), cRect.top + 3.0f, 0.0f,
				 std::min( cRect.bottom - 2.0f, vTextTop + nLines * vLine + 2.0f ) );
		cHighlight.right = cHighlight.left + ceil( vWidth ) - 1.0f;
		uint32 nIconState = nState & ~ControlLook::STATE_ACTIVE;
		if( pcList->IsMultiSelect() && nIndex == pcList->GetSelected() && ( nState & ControlLook::STATE_FOCUSED ) )
			nIconState |= ControlLook::STATE_ACTIVE;
		pcLook->DrawIconItem( cGraphics, pcList, cHighlight, nIconState );
	}
	if( sItem.pcIcon != NULL || sItem.pcImage != NULL )
	{
		float vRoom = std::min( cInner.Width() + 1.0f, vTextTop - 6.0f - cInner.top );
		// A bitmap at its own size if larger; a vector image at the icon size
		float vOwn = sItem.pcImage != NULL ? 0.0f : sItem.pcIcon->GetBounds().Width() + 1.0f;
		float vIcon = std::min( vRoom, std::max( pcList->GetIconSize(), vOwn ) );
		if( vIcon >= 8.0f )
		{
			float vLeft = floor( cInner.left + ( cInner.Width() + 1.0f - vIcon ) / 2.0f );
			float vTop = floor( cInner.top + ( vTextTop - 6.0f - cInner.top - vIcon ) / 2.0f );
			draw_item_icon( cGraphics, pcList, sItem, Rect( vLeft, vTop, vLeft + vIcon - 1, vTop + vIcon - 1 ), cText,
					sItem.bEnabled && !( nState & ControlLook::STATE_DISABLED ) );
		}
	}
	draw_line( cGraphics, Rect( cInner.left, vTextTop, cInner.right, vTextTop + vLine - 1.0f ), sItem.cTitle, cText,
		   graphics::TEXTLAYOUT_ALIGN_CENTER );
	if( nLines == 2 )
		draw_line( cGraphics, Rect( cInner.left, vTextTop + vLine, cInner.right, vTextTop + 2.0f * vLine - 1.0f ), sItem.cSubtitle,
			   cQuiet, graphics::TEXTLAYOUT_ALIGN_CENTER );
}

// ===========================================================================
// ItemList

namespace os
{
// Forwards the model's changes to its list
class ItemListModelLink : public ItemModelListener
{
public:
	ItemListModelLink( ItemList* pcList ) : m_pcList( pcList ) {}
	virtual void ItemsInserted( ItemIndex nFirst, int nCount ) { m_pcList->_ModelInserted( nFirst, nCount ); }
	virtual void ItemsRemoved( ItemIndex nFirst, int nCount ) { m_pcList->_ModelRemoved( nFirst, nCount ); }
	virtual void ItemsChanged( ItemIndex nFirst, int nCount ) { m_pcList->_ModelChanged( nFirst, nCount ); }
	virtual void ModelReset() { m_pcList->_ModelReset(); }
	virtual void ModelDeleted() { m_pcList->_ModelDeleted(); }
private:
	ItemList* m_pcList;
};
}

// The column header across the top of a list with columns: click a title
// to sort, drag a column's right edge to resize it
namespace os
{
class ItemListHeader : public View
{
public:
	ItemListHeader( ItemList* pcList )
		: View( Rect( 0, 0, 1, 1 ), "header", CF_FOLLOW_NONE, WID_WILL_DRAW | WID_FULL_UPDATE_ON_RESIZE ), m_pcList( pcList ),
		  m_nHover( -1 ), m_nPressed( -1 ), m_nResizing( -1 ), m_nEdgeHover( -1 ), m_bCursor( false )
	{
	}
	virtual void Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics );
	virtual void MouseDown( const Point& cPos, uint32 nButton );
	virtual void MouseUp( const Point& cPos, uint32 nButton, Message* pcData );
	virtual void MouseMove( const Point& cPos, int nCode, uint32 nButtons, Message* pcData );

private:
	// The column whose right edge is within a few points of vX, or -1
	// (the last column's edge is the list's, and doesn't move)
	int EdgeAt( float vX ) const;
	void SetCursor( bool bResize );

	ItemList* m_pcList;
	int m_nHover;
	int m_nPressed;
	int m_nResizing;
	int m_nEdgeHover;
	float m_vGrab;
	bool m_bCursor;
};
}

#include "themecursor.h"

static const float MIN_COLUMN_WIDTH = 24.0f;

struct ItemListColumn
{
	String cTitle;
	float vWidth;
	graphics::eAlignmentMode eAlign;
	bool bSortable;
};

class ItemList::Private
{
public:
	ItemModel* pcModel;
	ItemDelegate* pcDelegate;
	ItemDelegate cDefaultDelegate;
	ItemListModelLink cLink;

	itemlist::RowOffsets cOffsets;
	itemlist::ItemSelection cSelection;
	float vScroll;
	float vIconSize;
	ScrollBar* pcScrollBar;
	bool bScrollBarShown;
	bool bScrollPending;	// ScrollToItem() before the view had a height

	ItemIndex nHover;
	ItemIndex nPressed;
	bool bWindowActive;
	bool bEnabled;

	// A press that may become a drag: of the selection (pressed on a
	// selected row), or a rectangle that selects (multi-select)
	enum Gesture { GESTURE_NONE, GESTURE_PENDING, GESTURE_MARQUEE };
	Gesture eGesture;
	bool bPressOnSelected;
	Point cPressPos;		// where the press was, in the view
	Point cMarqueeFrom, cMarqueeTo;	// the rectangle's corners, in the content (y from the first row)
	std::vector<ItemIndex> cMarqueeBase;	// what stays selected (Ctrl, Shift)

	std::string cTyped;
	bigtime_t nTypedTime;

	CallbackList<> cSelectionHandlers;
	CallbackList<ItemIndex> cInvokeHandlers, cHoverHandlers;
	CallbackList<ItemIndex, Menu&> cMenuHandlers;
	CallbackList<int, bool> cSortHandlers;
	CallbackList<ItemIndex> cResizeHandlers;
	CallbackList<ItemIndex, bool> cExpandHandlers;
	CallbackList<ItemIndex, bool> cCheckHandlers;
	std::vector<std::pair<HandlerId, std::function<bool( const Point& )> > > cDragHandlers;

	std::vector<ItemListColumn> cColumns;
	ItemListHeader* pcHeader;
	bool bHeaderVisible;
	int nSortColumn;
	bool bSortAscending;

	bool bGrid;
	ItemList::GridStyle eGridStyle;
	Point cTileSize;
	mutable itemlist::GridLayout cGrid;
	mutable bool bGridDirty;
	mutable float vGridWidth;	// the width cGrid was laid out for
	bool bSorting;	// SortBy() is reordering the model
	HandlerId nNextId;
	Message* pcSelectionMessage;
	Menu* pcMenu;
	std::shared_ptr<bool> pbAlive;

	Private( ItemList* pcList ) : cLink( pcList )
	{
		pcModel = NULL;
		pcDelegate = NULL;
		vScroll = 0.0f;
		vIconSize = 24.0f;
		pcScrollBar = NULL;
		pcHeader = NULL;
		bHeaderVisible = true;
		nSortColumn = -1;
		bSortAscending = true;
		bGrid = false;
		eGridStyle = ItemList::GRID_TILES;
		cTileSize = Point( 96.0f, 96.0f );
		bGridDirty = true;
		vGridWidth = -1.0f;
		bSorting = false;
		bScrollBarShown = false;
		bScrollPending = false;
		nHover = -1;
		nPressed = -1;
		bWindowActive = true;
		bEnabled = true;
		eGesture = GESTURE_NONE;
		bPressOnSelected = false;
		nTypedTime = 0;
		nNextId = FIRST_LIST_HANDLER;
		pcSelectionMessage = NULL;
		pcMenu = NULL;
		pbAlive = std::make_shared<bool>( true );
	}
	~Private()
	{
		*pbAlive = false;
		delete pcSelectionMessage;
		delete pcMenu;
	}
	ItemDelegate* Delegate() { return pcDelegate != NULL ? pcDelegate : &cDefaultDelegate; }
	int Count() const { return cOffsets.Count(); }
};

int ItemListHeader::EdgeAt( float vX ) const
{
	float vRight = 0.0f;
	for( int c = 0; c + 1 < m_pcList->GetColumnCount(); ++c )
	{
		vRight += m_pcList->GetColumnWidth( c );
		if( fabs( vX - vRight ) <= 4.0f )
			return c;
	}
	return -1;
}

void ItemListHeader::SetCursor( bool bResize )
{
	if( bResize == m_bCursor )
		return;
	// The theme's left-right pointer over the edge between two titles
	if( bResize )
		m_bCursor = os_priv::push_theme_cursor( "resize-ew" );
	else
	{
		m_bCursor = false;
		Application::GetInstance()->PopCursor();
	}
}

void ItemListHeader::Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics )
{
	ControlLook* pcLook = ControlLook::Get();
	Rect cBounds = GetBounds();
	uint32 nBase = m_pcList->m->bWindowActive ? 0 : ControlLook::STATE_INACTIVE_WINDOW;
	if( !m_pcList->IsEnabled() )
		nBase |= ControlLook::STATE_DISABLED;
	pcLook->DrawListHeader( cGraphics, this, cBounds, nBase );

	graphics::Colour cText( graphics::Colour::COL_TEXT );
	if( !m_pcList->IsEnabled() )
	{
		graphics::Colour cNormal( graphics::Colour::COL_NORMAL );
		cText = graphics::Colour( ( cText.m_nRed + cNormal.m_nRed ) / 2.0, ( cText.m_nGreen + cNormal.m_nGreen ) / 2.0,
					  ( cText.m_nBlue + cNormal.m_nBlue ) / 2.0 );
	}
	float vX = 0.0f;
	for( int c = 0; c < m_pcList->GetColumnCount(); ++c )
	{
		float vWidth = m_pcList->GetColumnWidth( c );
		Rect cColumn( vX, cBounds.top, vX + vWidth - 1.0f, cBounds.bottom );
		vX += vWidth;
		if( !( cColumn & cUpdateRect ).IsValid() )
			continue;
		uint32 nState = nBase;
		bool bSort = ( c == m_pcList->GetSortColumn() );
		if( bSort )
			nState |= ControlLook::STATE_SELECTED;
		if( m_pcList->IsColumnSortable( c ) && m_nResizing < 0 )
		{
			if( c == m_nHover )
				nState |= ControlLook::STATE_HOVER;
			if( c == m_nPressed && c == m_nHover )
				nState |= ControlLook::STATE_ACTIVE;
		}
		pcLook->DrawListColumn( cGraphics, this, cColumn, nState );

		// The title ends where the column's cells do (see ItemDelegate::DrawItem)
		float vEnd = std::min( cColumn.right, m_pcList->_ContentWidth() - 1.0f );
		Rect cTitle( cColumn.left + ( c == 0 ? 12.0f : 8.0f ), cColumn.top, vEnd - 8.0f, cColumn.bottom );
		// (no arrow when the column is too narrow, or cut off, to hold it)
		if( bSort && cTitle.right - 8.0f >= cColumn.left + 2.0f )
		{
			// The arrow at the right end of the title
			float vMid = floor( ( cColumn.top + cColumn.bottom ) / 2.0f );
			Rect cArrow( cTitle.right - 8.0f, vMid - 4.0f, cTitle.right, vMid + 4.0f );
			pcLook->DrawArrow( cGraphics, this, cArrow, m_pcList->IsSortAscending() ? ControlLook::ARROW_UP : ControlLook::ARROW_DOWN,
					   nState );
			cTitle.right -= 14.0f;
		}
		if( cTitle.IsValid() )
			draw_line( cGraphics, cTitle, m_pcList->GetColumnTitle( c ), cText, m_pcList->GetColumnAlignment( c ) );
	}
}

void ItemListHeader::MouseDown( const Point& cPos, uint32 nButton )
{
	if( nButton != 1 || !m_pcList->IsEnabled() )
		return;
	int nEdge = EdgeAt( cPos.x );
	if( nEdge >= 0 )
	{
		m_nResizing = nEdge;
		m_vGrab = cPos.x - m_pcList->GetColumnWidth( nEdge );
		SetCursor( true );
		return;
	}
	m_nPressed = m_pcList->ColumnAt( cPos.x );
	Invalidate();
	Flush();
}

void ItemListHeader::MouseUp( const Point& cPos, uint32 nButton, Message* pcData )
{
	if( m_nResizing >= 0 )
	{
		int nColumn = m_nResizing;
		m_nResizing = -1;
		SetCursor( EdgeAt( cPos.x ) >= 0 );
		m_pcList->m->cResizeHandlers( nColumn );
		return;
	}
	int nPressed = m_nPressed;
	m_nPressed = -1;
	Invalidate();
	Flush();
	if( nPressed >= 0 && nPressed == m_pcList->ColumnAt( cPos.x ) && m_pcList->IsColumnSortable( nPressed ) )
	{
		bool bAscending = true;
		if( nPressed == m_pcList->GetSortColumn() )
			bAscending = !m_pcList->IsSortAscending();
		m_pcList->SortBy( nPressed, bAscending );
	}
}

void ItemListHeader::MouseMove( const Point& cPos, int nCode, uint32 nButtons, Message* pcData )
{
	if( m_nResizing >= 0 )
	{
		m_pcList->SetColumnWidth( m_nResizing, cPos.x - m_vGrab );
		return;
	}
	bool bInside = ( nCode != MOUSE_EXITED && nCode != MOUSE_OUTSIDE ) && m_pcList->IsEnabled();
	bool bEdge = bInside && EdgeAt( cPos.x ) >= 0;
	SetCursor( bEdge && ( nButtons & 1 ) == 0 );
	// No title is highlighted while the pointer is on an edge: a click
	// there resizes, it doesn't sort
	int nHover = ( bInside && !bEdge ) ? m_pcList->ColumnAt( cPos.x ) : -1;
	if( nHover != m_nHover )
	{
		m_nHover = nHover;
		Invalidate();
		Flush();
	}
}

ItemList::ItemList( const Rect& cFrame, const String& cName, ItemModel* pcModel, uint32 nResizeMask, uint32 nFlags )
	: View( cFrame, cName, nResizeMask, nFlags ), Invoker( NULL, NULL, NULL )
{
	m = new Private( this );
	float vBar = ControlLook::Get()->GetScrollBarSize( this );
	Rect cBounds = GetBounds();
	m->pcScrollBar = new ScrollBar( Rect( cBounds.right - vBar + 1, cBounds.top, cBounds.right, cBounds.bottom ), "scroll",
					new Message( M_IL_SCROLLED ), 0, 0, VERTICAL, CF_FOLLOW_RIGHT | CF_FOLLOW_TOP | CF_FOLLOW_BOTTOM );
	m->pcScrollBar->Hide();
	AddChild( m->pcScrollBar );
	m->pcHeader = new ItemListHeader( this );
	m->pcHeader->Hide();
	AddChild( m->pcHeader );
	_UpdateHeights();
	SetModel( pcModel );
}

ItemList::~ItemList()
{
	if( m->pcModel != NULL )
		m->pcModel->RemoveListener( &m->cLink );
	delete m;
}

void ItemList::SetModel( ItemModel* pcModel )
{
	if( m->pcModel != NULL )
		m->pcModel->RemoveListener( &m->cLink );
	m->pcModel = pcModel;
	if( pcModel != NULL )
		pcModel->AddListener( &m->cLink );
	_ModelReset();
}

ItemModel* ItemList::GetModel() const
{
	return m->pcModel;
}

void ItemList::SetDelegate( ItemDelegate* pcDelegate )
{
	m->pcDelegate = pcDelegate;
	RowHeightsChanged();
}

ItemDelegate* ItemList::GetDelegate() const
{
	return m->Delegate();
}

void ItemList::SetMultiSelect( bool bMulti )
{
	std::vector<ItemIndex> cOld;
	m->cSelection.GetSelected( &cOld );
	m->cSelection.SetMulti( bMulti );
	_SelectionChanged( cOld );
}

bool ItemList::IsMultiSelect() const
{
	return m->cSelection.IsMulti();
}

void ItemList::SetIconSize( float vSize )
{
	m->vIconSize = vSize;
	RowHeightsChanged();
}

float ItemList::GetIconSize() const
{
	return m->vIconSize;
}

void ItemList::RowHeightsChanged()
{
	_UpdateHeights();
	_UpdateScrollBar();
	Invalidate();
	Flush();
}

void ItemList::_UpdateHeights()
{
	ItemDelegate* pcDelegate = m->Delegate();
	m->cOffsets.SetHeights( pcDelegate->GetRowHeight( this ), pcDelegate->GetSectionHeight( this ) );
	m->bGridDirty = true;
}

// --- Model changes -----------------------------------------------------------

static itemlist::RowOffsets::IsSection section_test( ItemModel* pcModel )
{
	if( pcModel == NULL || !pcModel->HasSections() )
		return itemlist::RowOffsets::IsSection();
	return [pcModel]( int i ) { return pcModel->IsSection( i ); };
}

void ItemList::_ModelReset()
{
	std::vector<ItemIndex> cOld;
	m->cSelection.GetSelected( &cOld );
	int nCount = m->pcModel != NULL ? m->pcModel->GetCount() : 0;
	m->cOffsets.Reset( nCount, section_test( m->pcModel ) );
	m->bGridDirty = true;
	m->cSelection.Reset( nCount );
	m->nHover = m->nPressed = -1;
	if( !m->bSorting )	// a sort keeps the rows, so it keeps the scroll position
		m->vScroll = 0.0f;
	m->bScrollPending = false;
	_UpdateScrollBar();
	Invalidate();
	Flush();
	// SortBy() selects the same rows again and reports the change once
	if( !cOld.empty() && !m->bSorting )
		_SelectionChanged( cOld );
}

// The model was deleted under the list (usually as the window closes): empty
// the list quietly, with no repaint and no selection events
void ItemList::_ModelDeleted()
{
	m->pcModel = NULL;
	m->cOffsets.Reset( 0, section_test( NULL ) );
	m->bGridDirty = true;
	m->cSelection.Reset( 0 );
	m->nHover = m->nPressed = -1;
}

void ItemList::_ModelInserted( ItemIndex nFirst, int nCount )
{
	m->cOffsets.Inserted( nFirst, nCount, section_test( m->pcModel ) );
	m->bGridDirty = true;
	m->cSelection.Inserted( nFirst, nCount );
	if( m->nHover >= nFirst )
		m->nHover += nCount;
	_UpdateScrollBar();
	Invalidate();
	Flush();
}

void ItemList::_ModelRemoved( ItemIndex nFirst, int nCount )
{
	std::vector<ItemIndex> cOld;
	m->cSelection.GetSelected( &cOld );
	m->cOffsets.Removed( nFirst, nCount );
	m->bGridDirty = true;
	m->cSelection.Removed( nFirst, nCount );
	m->nHover = -1;
	_SetScroll( m->vScroll );
	_UpdateScrollBar();
	Invalidate();
	Flush();
	std::vector<ItemIndex> cNew;
	m->cSelection.GetSelected( &cNew );
	if( cNew.size() != cOld.size() )
		_SelectionChanged( cOld );
}

void ItemList::_ModelChanged( ItemIndex nFirst, int nCount )
{
	m->cOffsets.Changed( nFirst, nCount, section_test( m->pcModel ) );
	m->bGridDirty = true;
	for( int i = nFirst; i < nFirst + nCount; ++i )
		if( !_IsSelectable( i ) )
			m->cSelection.Unselect( i );
	_UpdateScrollBar();
	Invalidate();
	Flush();
}

// --- Scrolling -----------------------------------------------------------------

float ItemList::_ContentWidth() const
{
	float vWidth = view_width( this );
	return m->bScrollBarShown ? std::max( 0.0f, vWidth - m->pcScrollBar->GetFrame().Width() - 1.0f ) : vWidth;
}

void ItemList::_UpdateScrollBar()
{
	float vHeight = _RowsHeight();
	float vTotal = _Total();
	bool bShow = vHeight > 0.0f && vTotal > vHeight;
	if( bShow != m->bScrollBarShown )
	{
		m->bScrollBarShown = bShow;
		if( bShow )
			m->pcScrollBar->Show();
		else
			m->pcScrollBar->Hide();
		_LayoutChildren();
	}
	if( bShow )
	{
		m->pcScrollBar->SetMinMax( 0, vTotal - vHeight );
		m->pcScrollBar->SetProportion( vHeight / vTotal );
		m->pcScrollBar->SetSteps( _LineHeight(), std::max( vHeight - _LineHeight(), 1.0f ) );
		m->pcScrollBar->SetValue( m->vScroll, false );
	}
}

void ItemList::_SetScroll( float vScroll )
{
	float vMax = std::max( 0.0f, ( float )_Total() - _RowsHeight() );
	vScroll = std::max( 0.0f, std::min( vMax, ( float )floor( vScroll ) ) );
	if( vScroll == m->vScroll )
		return;
	m->vScroll = vScroll;
	if( m->bScrollBarShown )
		m->pcScrollBar->SetValue( vScroll, false );
	// A hovered item moved out from under the mouse (the keys or the scroll
	// bar scrolled): hover what is under it now
	if( m->nHover >= 0 )
	{
		Point cPos;
		uint32 nButtons;
		GetMouse( &cPos, &nButtons );
		ItemIndex n = GetBounds().DoIntersect( cPos ) ? IndexAt( cPos ) : -1;
		n = _IsSelectable( n ) ? n : -1;
		if( n != m->nHover )
		{
			m->nHover = n;
			m->cHoverHandlers( n );
		}
	}
	Invalidate();
	Flush();
}

void ItemList::ScrollToItem( ItemIndex nIndex )
{
	if( nIndex < 0 || nIndex >= m->Count() )
		return;
	float vHeight = _RowsHeight();
	if( vHeight <= 0.0f )
	{
		// Not laid out yet: FrameSized() brings the current row into view
		m->bScrollPending = true;
		return;
	}
	m->bScrollPending = false;
	float vTop = _Offset( nIndex );
	float vBottom = vTop + _Height( nIndex );
	// Keep a section header right above the first row in view
	ItemIndex nRowStart = nIndex - _Column( nIndex );
	if( nRowStart > 0 && m->cOffsets.IsSectionRow( nRowStart - 1 ) )
		vTop = _Offset( nRowStart - 1 );
	if( vTop < m->vScroll )
		_SetScroll( vTop );
	else if( vBottom > m->vScroll + vHeight )
		_SetScroll( vBottom - vHeight );
}

ItemIndex ItemList::IndexAt( const Point& cPos ) const
{
	if( cPos.x > _ContentWidth() )
		return -1;
	if( cPos.y < _RowsTop() )
		return -1;
	float vY = cPos.y - _RowsTop() + m->vScroll;
	if( vY < 0.0f || vY >= _Total() )
		return -1;
	ItemIndex nFirst = _FirstAt( vY );
	if( !m->bGrid || nFirst < 0 || m->cOffsets.IsSectionRow( nFirst ) )
		return nFirst;
	// The tile under the point, not the gap around it
	int nColumns = m->cGrid.Columns();
	for( ItemIndex i = nFirst; i <= m->cGrid.RowEnd( nFirst ) && i < nFirst + nColumns; ++i )
		if( GetItemRect( i ).DoIntersect( cPos ) )
			return i;
	return -1;
}

Rect ItemList::GetItemRect( ItemIndex nIndex ) const
{
	float vTop = _Offset( nIndex ) - m->vScroll + _RowsTop();
	if( m->bGrid && !m->cOffsets.IsSectionRow( nIndex ) )
	{
		// GRID_PAD at the left, then tiles of the laid-out width with
		// GRID_GAP between them and under them
		float vTile = _GridTileWidth();
		float vLeft = GRID_PAD + _Column( nIndex ) * ( vTile + GRID_GAP );
		return Rect( vLeft, vTop, vLeft + vTile - 1.0f, vTop + m->cTileSize.y - 1.0f );
	}
	return Rect( 0, vTop, _ContentWidth() - 1.0f, vTop + _Height( nIndex ) - 1.0f );
}

float ItemList::GetContentHeight() const
{
	return _Total();
}

void ItemList::InvalidateItem( ItemIndex nIndex )
{
	if( nIndex >= 0 && nIndex < m->Count() )
		Invalidate( GetItemRect( nIndex ) );
}

// --- Selection -------------------------------------------------------------------

bool ItemList::_IsSelectable( ItemIndex nIndex ) const
{
	if( nIndex < 0 || nIndex >= m->Count() || m->pcModel == NULL )
		return false;
	if( m->cOffsets.IsSectionRow( nIndex ) )
		return false;
	ItemData sItem;
	m->pcModel->GetItem( nIndex, &sItem );
	return sItem.bEnabled;
}

ItemIndex ItemList::GetSelected() const
{
	int n = m->cSelection.Current();
	return m->cSelection.IsSelected( n ) ? n : m->cSelection.First();
}

void ItemList::GetSelection( std::vector<ItemIndex>* pcIndices ) const
{
	m->cSelection.GetSelected( pcIndices );
}

bool ItemList::IsSelected( ItemIndex nIndex ) const
{
	return m->cSelection.IsSelected( nIndex );
}

void ItemList::Select( ItemIndex nIndex, bool bExtend )
{
	if( !_IsSelectable( nIndex ) )
		return;
	_MoveTo( nIndex, bExtend );
}

void ItemList::SetSelected( ItemIndex nIndex, bool bSelected )
{
	if( !_IsSelectable( nIndex ) || bSelected == m->cSelection.IsSelected( nIndex ) )
		return;
	if( !m->cSelection.IsMulti() )
	{
		if( bSelected )
			Select( nIndex );
		else
			ClearSelection();
		return;
	}
	std::vector<ItemIndex> cOld;
	m->cSelection.GetSelected( &cOld );
	if( bSelected )
	{
		m->cSelection.Add( nIndex );
		m->cSelection.SetCurrent( nIndex );
	}
	else
		m->cSelection.Unselect( nIndex );
	_SelectionChanged( cOld );
}

void ItemList::ClearSelection()
{
	std::vector<ItemIndex> cOld;
	m->cSelection.GetSelected( &cOld );
	m->cSelection.Clear();
	_SelectionChanged( cOld );
}

void ItemList::SelectAll()
{
	if( !m->cSelection.IsMulti() )
		return;
	std::vector<ItemIndex> cOld;
	m->cSelection.GetSelected( &cOld );
	m->cSelection.SelectAll();
	for( int i = 0; i < m->Count(); ++i )
		if( m->cOffsets.IsSectionRow( i ) )
			m->cSelection.Unselect( i );
	_SelectionChanged( cOld );
	Invalidate();
	Flush();
}

// Select nIndex (or extend to it) and bring it into view
void ItemList::_MoveTo( ItemIndex nIndex, bool bExtend )
{
	std::vector<ItemIndex> cOld;
	m->cSelection.GetSelected( &cOld );
	if( bExtend )
		m->cSelection.ExtendTo( nIndex );
	else
		m->cSelection.Select( nIndex );
	if( bExtend )
	{
		// Sections in the range aren't selected
		std::vector<ItemIndex> cNow;
		m->cSelection.GetSelected( &cNow );
		for( size_t i = 0; i < cNow.size(); ++i )
			if( !_IsSelectable( cNow[i] ) )
				m->cSelection.Unselect( cNow[i] );
	}
	ScrollToItem( nIndex );
	_SelectionChanged( cOld );
}

bool ItemList::SelectNext()
{
	int nFrom = m->cSelection.Current();
	int n = itemlist::next_selectable( nFrom, 1, 1, m->Count(), [this]( int i ) { return _IsSelectable( i ); } );
	if( n == nFrom || n < 0 )
		return false;
	_MoveTo( n, false );
	return true;
}

bool ItemList::SelectPrevious()
{
	int nFrom = m->cSelection.Current();
	if( nFrom < 0 )
		return SelectFirst();
	int n = itemlist::next_selectable( nFrom, -1, 1, m->Count(), [this]( int i ) { return _IsSelectable( i ); } );
	if( n == nFrom )
		return false;
	_MoveTo( n, false );
	return true;
}

bool ItemList::SelectFirst()
{
	int n = itemlist::next_selectable( -1, 1, 1, m->Count(), [this]( int i ) { return _IsSelectable( i ); } );
	if( n < 0 )
		return false;
	_MoveTo( n, false );
	return true;
}

void ItemList::InvokeSelected()
{
	ItemIndex n = GetSelected();
	if( n < 0 )
		return;
	std::shared_ptr<bool> pbAlive = m->pbAlive;
	m->cInvokeHandlers( n );
	if( *pbAlive && GetMessage() != NULL )
	{
		Message cMsg( *GetMessage() );
		cMsg.AddInt32( "index", n );
		Invoke( &cMsg );
	}
}

// Repaint what changed and tell the handlers
void ItemList::_SelectionChanged( const std::vector<ItemIndex>& cOld )
{
	std::vector<ItemIndex> cNew;
	m->cSelection.GetSelected( &cNew );
	if( cNew == cOld )
		return;
	// Only the rows that changed, unless many did
	if( cOld.size() + cNew.size() > 64 )
		Invalidate();
	else
	{
		for( size_t i = 0; i < cOld.size(); ++i )
			InvalidateItem( cOld[i] );
		for( size_t i = 0; i < cNew.size(); ++i )
			InvalidateItem( cNew[i] );
	}
	Flush();
	std::shared_ptr<bool> pbAlive = m->pbAlive;
	m->cSelectionHandlers();
	if( *pbAlive && m->pcSelectionMessage != NULL )
	{
		Message cMsg( *m->pcSelectionMessage );
		cMsg.AddInt32( "index", GetSelected() );
		Invoke( &cMsg );
	}
}

void ItemList::_SetHover( ItemIndex nIndex )
{
	if( nIndex == m->nHover )
		return;
	InvalidateItem( m->nHover );
	m->nHover = nIndex;
	InvalidateItem( nIndex );
	Flush();
	m->cHoverHandlers( nIndex );
}

// --- Events -----------------------------------------------------------------------

HandlerId ItemList::on_selection_changed( VoidHandler fnHandler )
{
	return m->cSelectionHandlers.Add( std::move( fnHandler ), m->nNextId++ );
}

HandlerId ItemList::on_invoke( IndexHandler fnHandler )
{
	return m->cInvokeHandlers.Add( std::move( fnHandler ), m->nNextId++ );
}

HandlerId ItemList::on_hover( IndexHandler fnHandler )
{
	return m->cHoverHandlers.Add( std::move( fnHandler ), m->nNextId++ );
}

HandlerId ItemList::on_context_menu( MenuHandler fnHandler )
{
	return m->cMenuHandlers.Add( std::move( fnHandler ), m->nNextId++ );
}

bool ItemList::remove_handler( HandlerId nId )
{
	if( m->cSelectionHandlers.Remove( nId ) || m->cInvokeHandlers.Remove( nId ) ||
	    m->cHoverHandlers.Remove( nId ) || m->cMenuHandlers.Remove( nId ) || m->cSortHandlers.Remove( nId ) ||
	    m->cResizeHandlers.Remove( nId ) || m->cExpandHandlers.Remove( nId ) || m->cCheckHandlers.Remove( nId ) )
		return true;
	for( size_t i = 0; i < m->cDragHandlers.size(); ++i )
	{
		if( m->cDragHandlers[i].first == nId )
		{
			m->cDragHandlers.erase( m->cDragHandlers.begin() + i );
			return true;
		}
	}
	return View::remove_handler( nId );
}

void ItemList::SetSelectionMessage( Message* pcMessage )
{
	delete m->pcSelectionMessage;
	m->pcSelectionMessage = pcMessage;
}

// --- Drawing ---------------------------------------------------------------------

uint32 ItemList::_RowState( ItemIndex nIndex ) const
{
	uint32 nState = 0;
	if( m->cSelection.IsSelected( nIndex ) )
		nState |= ControlLook::STATE_SELECTED;
	if( nIndex == m->nHover )
		nState |= ControlLook::STATE_HOVER;
	if( nIndex == m->nPressed )
		nState |= ControlLook::STATE_ACTIVE;
	if( HasFocus() )
		nState |= ControlLook::STATE_FOCUSED;
	if( !m->bWindowActive )
		nState |= ControlLook::STATE_INACTIVE_WINDOW;
	if( !m->bEnabled )
		nState = ( nState & ~( ControlLook::STATE_FOCUSED | ControlLook::STATE_HOVER | ControlLook::STATE_ACTIVE ) ) |
			 ControlLook::STATE_DISABLED;
	return nState;
}


void ItemList::Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics )
{
	ControlLook* pcLook = ControlLook::Get();
	Rect cBounds = GetBounds();
	float vWidth = _ContentWidth();
	Rect cContent( 0, cBounds.top, vWidth - 1.0f, cBounds.bottom );
	pcLook->DrawBackground( cGraphics, this, cContent & cUpdateRect, 0 );

	ItemDelegate* pcDelegate = m->Delegate();
	const float vRowsTop = _RowsTop();
	float vTop = std::max( cUpdateRect.top, vRowsTop ) - vRowsTop + m->vScroll;
	float vBottom = std::min( cUpdateRect.bottom, cBounds.bottom ) - vRowsTop + m->vScroll;
	const int nCount = ( m->pcModel == NULL || vBottom < vTop ) ? 0 : m->Count();
	ItemData sItem;
	for( int i = nCount > 0 ? _FirstAt( vTop ) : -1; i >= 0 && i < nCount; ++i )
	{
		float vY = _Offset( i );
		if( vY > vBottom )
			break;
		Rect cRow = GetItemRect( i );
		sItem = ItemData();
		m->pcModel->GetItem( i, &sItem );
		if( m->cOffsets.IsSectionRow( i ) )
			sItem.eKind = ItemData::SECTION;
		uint32 nState = _RowState( i );
		if( !sItem.bEnabled )
			nState |= ControlLook::STATE_DISABLED;
		if( m->bGrid && sItem.eKind != ItemData::SECTION )
			pcDelegate->DrawTile( cGraphics, this, cRow, i, sItem, nState );
		else
			pcDelegate->DrawItem( cGraphics, this, cRow, i, sItem, nState );
	}
	if( m->eGesture == Private::GESTURE_MARQUEE )
		pcLook->DrawSelectionMarquee( cGraphics, this, _MarqueeRect(), ControlLook::STATE_FOCUSED );
}

void ItemList::AttachedToWindow()
{
	View::AttachedToWindow();
	m->pcScrollBar->SetTarget( this );
	m->bWindowActive = GetWindow() != NULL ? GetWindow()->IsActive() : true;
}

void ItemList::FrameSized( const Point& cDelta )
{
	View::FrameSized( cDelta );
	// Placed here rather than by its resize mask: the list may have been
	// made with an empty Rect() and sized by a layout later
	_LayoutChildren();
	// A grid rewraps to the new width.  Keep the current tile where it was
	// on screen if it was in view, or else the tile at the top, so the
	// view doesn't jump to other tiles
	ItemIndex nAnchor = -1;
	double vAnchorY = 0.0;
	int nOldColumns = m->cGrid.Columns();
	if( m->bGrid && !m->bGridDirty && m->Count() > 0 )
	{
		ItemIndex nCurrent = m->cSelection.Current();
		double vTop = nCurrent >= 0 ? m->cGrid.Offset( nCurrent ) - m->vScroll : -1.0;
		if( nCurrent >= 0 && vTop >= 0.0 && vTop < _RowsHeight() - cDelta.y )
			nAnchor = nCurrent;
		else
		{
			nAnchor = m->cGrid.IndexAt( m->vScroll );
			vTop = m->cGrid.Offset( nAnchor ) - m->vScroll;
		}
		vAnchorY = vTop;
	}
	m->bGridDirty = true;
	_UpdateScrollBar();
	if( nAnchor >= 0 && GetGridColumns() != nOldColumns )
	{
		_SetScroll( m->cGrid.Offset( nAnchor ) - vAnchorY );
		if( nAnchor == m->cSelection.Current() )
			ScrollToItem( nAnchor );
	}
	else
		_SetScroll( m->vScroll );
	if( m->bScrollPending && _RowsHeight() > 0.0f )
		ScrollToItem( m->cSelection.Current() );
	Invalidate();
	Flush();
}

Point ItemList::GetPreferredSize( bool bLargest ) const
{
	if( bLargest )
		return Point( COORD_MAX, COORD_MAX );
	// Five rows of 300 points, or fewer if there are fewer
	int nRows = std::min( std::max( m->Count(), 1 ), 5 );
	return Point( 300.0f, GetHeaderHeight() + nRows * _LineHeight() );
}

// --- Input -----------------------------------------------------------------------

void ItemList::MouseDown( const Point& cPosition, uint32 nButton )
{
	if( !m->bEnabled )
		return;
	MakeFocus( true );
	ItemIndex n = IndexAt( cPosition );
	Message* pcMsg = GetLooper() != NULL ? GetLooper()->GetCurrentMessage() : NULL;
	int32 nClicks = 1;
	if( pcMsg != NULL )
		pcMsg->FindInt32( "_clicks", &nClicks );
	// Mouse messages carry no "_qualifiers": the application keeps them
	uint32 nQualifiers = GetQualifiers();
	// A click on a tree row's expander opens or closes it, and nothing else
	if( nButton == 1 && n >= 0 && !m->bGrid && m->pcModel != NULL && m->pcModel->IsTree() &&
	    GetExpanderRect( n ).DoIntersect( cPosition ) )
	{
		ItemData sItem;
		m->pcModel->GetItem( n, &sItem );
		if( sItem.eExpander != ItemData::EXPANDER_NONE )
		{
			_SetExpanded( n, sItem.eExpander == ItemData::EXPANDER_COLLAPSED );
			return;
		}
	}
	// So does a click on its check box
	if( nButton == 1 && n >= 0 && GetCheckRect( n ).DoIntersect( cPosition ) )
	{
		_ToggleCheck( n );
		return;
	}
	if( !_IsSelectable( n ) )
	{
		// Empty space: a click there clears the selection, and a drag
		// from there selects with a rectangle (multi-select)
		if( nButton == 1 && m->cSelection.IsMulti() )
		{
			if( !( nQualifiers & ( QUAL_CTRL | QUAL_SHIFT ) ) )
				ClearSelection();
			m->eGesture = Private::GESTURE_PENDING;
			m->bPressOnSelected = false;
			m->cPressPos = cPosition;
		}
		return;
	}

	if( nButton == 2 )
	{
		if( !m->cSelection.IsSelected( n ) )
			_MoveTo( n, false );
		_OpenContextMenu( n, ConvertToScreen( cPosition ) );
		return;
	}
	if( nButton != 1 )
		return;

	m->nPressed = n;
	const bool bWasSelected = m->cSelection.IsSelected( n );
	if( ( nQualifiers & QUAL_CTRL ) && m->cSelection.IsMulti() )
	{
		std::vector<ItemIndex> cOld;
		m->cSelection.GetSelected( &cOld );
		m->cSelection.Toggle( n );
		_SelectionChanged( cOld );
	}
	else if( bWasSelected && m->cSelection.IsMulti() && !( nQualifiers & QUAL_SHIFT ) && m->cSelection.SelectedCount() > 1 )
	{
		// Pressed on one of several selected rows: they stay selected, so
		// a drag takes them all; a click without a drag selects just this
		// one (in MouseUp())
		m->cSelection.SetCurrent( n );
	}
	else
		_MoveTo( n, ( nQualifiers & QUAL_SHIFT ) != 0 );
	m->eGesture = Private::GESTURE_PENDING;
	m->bPressOnSelected = bWasSelected && !( nQualifiers & ( QUAL_CTRL | QUAL_SHIFT ) );
	m->cPressPos = cPosition;
	if( nClicks == 2 && m->cSelection.IsSelected( n ) )
	{
		m->eGesture = Private::GESTURE_NONE;
		InvokeSelected();
	}
}

void ItemList::MouseUp( const Point& cPosition, uint32 nButton, Message* pcData )
{
	if( m->eGesture == Private::GESTURE_MARQUEE )
	{
		Invalidate( _MarqueeRect().Resize( -2.0f, -2.0f, 2.0f, 2.0f ) );
		m->eGesture = Private::GESTURE_NONE;
		m->cMarqueeBase.clear();
		Flush();
	}
	else if( m->eGesture == Private::GESTURE_PENDING && m->bPressOnSelected && m->nPressed >= 0 &&
		 m->cSelection.SelectedCount() > 1 && IndexAt( cPosition ) == m->nPressed )
	{
		// A click (no drag) on one of several selected rows
		_MoveTo( m->nPressed, false );
	}
	m->eGesture = Private::GESTURE_NONE;
	if( m->nPressed >= 0 )
	{
		InvalidateItem( m->nPressed );
		m->nPressed = -1;
		Flush();
	}
	if( pcData != NULL )
		View::MouseUp( cPosition, nButton, pcData );
}

void ItemList::MouseMove( const Point& cPosition, int nCode, uint32 nButtons, Message* pcData )
{
	if( !m->bEnabled )
	{
		_SetHover( -1 );
		return;
	}
	if( m->eGesture == Private::GESTURE_MARQUEE && ( nButtons & 1 ) )
	{
		_UpdateMarquee( cPosition );
		return;
	}
	if( m->eGesture == Private::GESTURE_PENDING && ( nButtons & 1 ) &&
	    ( fabs( cPosition.x - m->cPressPos.x ) > 4.0f || fabs( cPosition.y - m->cPressPos.y ) > 4.0f ) )
	{
		// Pressed on the selection and moved: the app drags it
		if( m->bPressOnSelected && !m->cDragHandlers.empty() )
		{
			m->eGesture = Private::GESTURE_NONE;
			if( m->nPressed >= 0 )
				InvalidateItem( m->nPressed );
			m->nPressed = -1;
			std::shared_ptr<bool> pbAlive = m->pbAlive;
			std::vector<std::pair<HandlerId, std::function<bool( const Point& )> > > cHandlers = m->cDragHandlers;
			for( size_t i = 0; i < cHandlers.size() && *pbAlive; ++i )
				if( cHandlers[i].second( m->cPressPos ) )
					return;
			return;
		}
		// Otherwise, in a multi-select list, a rectangle selects
		if( m->cSelection.IsMulti() )
		{
			m->eGesture = Private::GESTURE_MARQUEE;
			if( m->nPressed >= 0 )
				InvalidateItem( m->nPressed );
			m->nPressed = -1;
			m->cSelection.GetSelected( &m->cMarqueeBase );
			m->cMarqueeFrom = Point( std::max( 0.0f, std::min( m->cPressPos.x, _ContentWidth() - 1.0f ) ),
						 m->cPressPos.y - _RowsTop() + m->vScroll );
			m->cMarqueeTo = m->cMarqueeFrom;
			_UpdateMarquee( cPosition );
			return;
		}
		m->eGesture = Private::GESTURE_NONE;
	}
	bool bInside = ( nCode != MOUSE_EXITED && nCode != MOUSE_OUTSIDE );
	ItemIndex n = bInside ? IndexAt( cPosition ) : -1;
	if( !_IsSelectable( n ) )
		n = -1;
	_SetHover( n );
	// Drag to move the selection (single-select), as in a menu
	if( ( nButtons & 1 ) && m->nPressed >= 0 && n >= 0 && n != m->cSelection.Current() && !m->cSelection.IsMulti() )
	{
		InvalidateItem( m->nPressed );
		m->nPressed = n;
		_MoveTo( n, false );
	}
}

// The selection rectangle, in the view
Rect ItemList::_MarqueeRect() const
{
	const float vOffset = _RowsTop() - m->vScroll;
	Rect cRect( std::min( m->cMarqueeFrom.x, m->cMarqueeTo.x ), std::min( m->cMarqueeFrom.y, m->cMarqueeTo.y ) + vOffset,
		    std::max( m->cMarqueeFrom.x, m->cMarqueeTo.x ), std::max( m->cMarqueeFrom.y, m->cMarqueeTo.y ) + vOffset );
	return cRect;
}

// The rectangle's far corner moved to cPos: scroll when it is past the
// top or the bottom, and select what it covers (and what was selected
// when it started)
void ItemList::_UpdateMarquee( const Point& cPos )
{
	Rect cOldRect = _MarqueeRect();
	const float vRowsTop = _RowsTop();
	if( cPos.y < vRowsTop )
		_SetScroll( m->vScroll - ( vRowsTop - cPos.y ) );
	else if( cPos.y > GetBounds().bottom )
		_SetScroll( m->vScroll + ( cPos.y - GetBounds().bottom ) );
	const float vBottom = std::max( 0.0f, ( float )_Total() - 1.0f );
	m->cMarqueeTo = Point( std::max( 0.0f, std::min( cPos.x, _ContentWidth() - 1.0f ) ),
			       std::max( 0.0f, std::min( cPos.y - vRowsTop + m->vScroll, vBottom ) ) );

	const float y0 = std::min( m->cMarqueeFrom.y, m->cMarqueeTo.y );
	const float y1 = std::max( m->cMarqueeFrom.y, m->cMarqueeTo.y );
	Rect cMarquee = _MarqueeRect();

	std::vector<ItemIndex> cOld;
	m->cSelection.GetSelected( &cOld );
	m->cSelection.Clear();
	for( size_t i = 0; i < m->cMarqueeBase.size(); ++i )
		m->cSelection.Add( m->cMarqueeBase[i] );
	ItemIndex nLast = -1;
	const int nCount = m->Count();
	for( int i = nCount > 0 ? _FirstAt( y0 ) : -1; i >= 0 && i < nCount; ++i )
	{
		if( _Offset( i ) > y1 )
			break;
		if( !_IsSelectable( i ) )
			continue;
		// A row is in it when the rectangle crosses it; a tile, when the
		// rectangle touches the tile itself, not the gap around it
		if( m->bGrid && !GetItemRect( i ).DoIntersect( cMarquee ) )
			continue;
		m->cSelection.Add( i );
		nLast = i;
	}
	if( nLast >= 0 )
		m->cSelection.SetCurrent( nLast );

	Invalidate( Rect( cOldRect ).Resize( -2.0f, -2.0f, 2.0f, 2.0f ) );
	Invalidate( Rect( cMarquee ).Resize( -2.0f, -2.0f, 2.0f, 2.0f ) );
	_SelectionChanged( cOld );
	Flush();
}

// Tick or clear a row's check box, through the model
void ItemList::_ToggleCheck( ItemIndex nIndex )
{
	if( m->pcModel == NULL || nIndex < 0 || nIndex >= m->Count() )
		return;
	ItemData sItem;
	m->pcModel->GetItem( nIndex, &sItem );
	if( sItem.eCheck == ItemData::CHECK_NONE || !sItem.bEnabled )
		return;
	const bool bChecked = sItem.eCheck != ItemData::CHECK_ON;
	if( !m->pcModel->SetChecked( nIndex, bChecked ) )
		return;
	InvalidateItem( nIndex );
	Flush();
	m->cCheckHandlers( nIndex, bChecked );
}

Rect ItemList::GetCheckRect( ItemIndex nIndex ) const
{
	if( nIndex < 0 || nIndex >= m->Count() || m->pcModel == NULL || m->bGrid )
		return Rect();
	ItemData sItem;
	m->pcModel->GetItem( nIndex, &sItem );
	if( sItem.eCheck == ItemData::CHECK_NONE )
		return Rect();
	Rect cRow = GetItemRect( nIndex );
	float vLeft = ( GetColumnCount() > 0 ? GetCellRect( nIndex, 0 ).left : cRow.left ) + 12.0f;
	if( m->pcModel->IsTree() )
		vLeft = GetExpanderRect( nIndex ).right + 5.0f;
	return check_rect_at( vLeft, cRow );
}

void ItemList::SetEnable( bool bEnabled )
{
	if( bEnabled == m->bEnabled )
		return;
	m->bEnabled = bEnabled;
	m->nHover = -1;
	m->nPressed = -1;
	m->eGesture = Private::GESTURE_NONE;
	if( m->pcHeader != NULL )
		m->pcHeader->Invalidate();
	Invalidate();
	Flush();
}

bool ItemList::IsEnabled() const
{
	return m->bEnabled;
}

HandlerId ItemList::on_check( std::function<void( ItemIndex nIndex, bool bChecked )> fnHandler )
{
	return m->cCheckHandlers.Add( std::move( fnHandler ), m->nNextId++ );
}

HandlerId ItemList::on_drag( std::function<bool( const Point& cPos )> fnHandler )
{
	HandlerId nId = m->nNextId++;
	m->cDragHandlers.push_back( std::make_pair( nId, std::move( fnHandler ) ) );
	return nId;
}

void ItemList::WheelMoved( const Point& cDelta )
{
	_SetScroll( m->vScroll + cDelta.y * ( m->bGrid ? 1.0f : 3.0f ) * _LineHeight() );
	// The row under the mouse moved
	Point cPos;
	uint32 nButtons;
	GetMouse( &cPos, &nButtons );
	ItemIndex n = IndexAt( cPos );
	_SetHover( _IsSelectable( n ) ? n : -1 );
}

void ItemList::KeyDown( const char* pzString, const char* pzRawString, uint32 nQualifiers )
{
	if( !m->bEnabled )
	{
		View::KeyDown( pzString, pzRawString, nQualifiers );
		return;
	}
	bool bShift = ( nQualifiers & QUAL_SHIFT ) != 0 && m->cSelection.IsMulti();
	bool bCtrl = ( nQualifiers & QUAL_CTRL ) != 0;
	int nCount = m->Count();
	auto fnSelectable = [this]( int i ) { return _IsSelectable( i ); };
	int nCurrent = m->cSelection.Current();
	int nPage = std::max( 1, ( int )( _RowsHeight() / _LineHeight() ) - 1 );

	if( bCtrl && pzRawString != NULL && tolower( ( unsigned char )pzRawString[0] ) == 'a' && pzRawString[1] == '\0' )
	{
		SelectAll();
		return;
	}
	if( pzString[0] != '\0' && pzString[1] == '\0' )
	{
		int nTarget = -2;
		if( !m->bGrid && m->pcModel != NULL && m->pcModel->IsTree() && nCurrent >= 0 &&
		    ( pzString[0] == VK_LEFT_ARROW || pzString[0] == VK_RIGHT_ARROW ) )
		{
			ItemData sItem;
			m->pcModel->GetItem( nCurrent, &sItem );
			if( pzString[0] == VK_RIGHT_ARROW )
			{
				// Open it, or go to its first child
				if( sItem.eExpander == ItemData::EXPANDER_COLLAPSED )
					_SetExpanded( nCurrent, true );
				else if( sItem.eExpander == ItemData::EXPANDER_EXPANDED && nCurrent + 1 < nCount &&
					 m->pcModel->GetParent( nCurrent + 1 ) == nCurrent && _IsSelectable( nCurrent + 1 ) )
					_MoveTo( nCurrent + 1, false );
			}
			else
			{
				// Close it, or go to its parent
				if( sItem.eExpander == ItemData::EXPANDER_EXPANDED )
					_SetExpanded( nCurrent, false );
				else
				{
					ItemIndex nParent = m->pcModel->GetParent( nCurrent );
					if( nParent >= 0 && _IsSelectable( nParent ) )
						_MoveTo( nParent, false );
				}
			}
			return;
		}
		if( m->bGrid )
		{
			_UpdateGrid();
			int nGridTarget = -2;
			switch( pzString[0] )
			{
				case VK_LEFT_ARROW:
					nGridTarget = nCurrent < 0 ? itemlist::next_selectable( -1, 1, 1, nCount, fnSelectable )
							     : itemlist::next_selectable( nCurrent, -1, 1, nCount, fnSelectable );
					break;
				case VK_RIGHT_ARROW:
					nGridTarget = itemlist::next_selectable( nCurrent, 1, 1, nCount, fnSelectable );
					break;
				case VK_UP_ARROW:
				case VK_DOWN_ARROW:
				case VK_PAGE_UP:
				case VK_PAGE_DOWN:
				{
					if( nCurrent < 0 )
					{
						nGridTarget = itemlist::next_selectable( -1, 1, 1, nCount, fnSelectable );
						break;
					}
					bool bUp = pzString[0] == VK_UP_ARROW || pzString[0] == VK_PAGE_UP;
					int nSteps = ( pzString[0] == VK_PAGE_UP || pzString[0] == VK_PAGE_DOWN ) ? nPage : 1;
					int n = nCurrent;
					nGridTarget = nCurrent;
					// Row by row; a tile that can't be selected is passed over
					for( int k = 0; k < nSteps || ( n >= 0 && !_IsSelectable( n ) ); ++k )
					{
						n = bUp ? m->cGrid.Above( n ) : m->cGrid.Below( n );
						if( n < 0 )
							break;
						if( _IsSelectable( n ) )
							nGridTarget = n;
					}
					break;
				}
				default:
					break;
			}
			if( nGridTarget != -2 )
			{
				if( nGridTarget >= 0 && nGridTarget < nCount && _IsSelectable( nGridTarget ) && nGridTarget != nCurrent )
					_MoveTo( nGridTarget, bShift );
				return;
			}
		}
		switch( pzString[0] )
		{
			case VK_UP_ARROW:
				nTarget = nCurrent < 0 ? itemlist::next_selectable( -1, 1, 1, nCount, fnSelectable )
						       : itemlist::next_selectable( nCurrent, -1, 1, nCount, fnSelectable );
				break;
			case VK_DOWN_ARROW:
				nTarget = itemlist::next_selectable( nCurrent, 1, 1, nCount, fnSelectable );
				break;
			case VK_PAGE_UP:
				nTarget = itemlist::next_selectable( std::max( nCurrent, 0 ), -1, nPage, nCount, fnSelectable );
				break;
			case VK_PAGE_DOWN:
				nTarget = itemlist::next_selectable( nCurrent, 1, nPage, nCount, fnSelectable );
				break;
			case VK_HOME:
				nTarget = itemlist::next_selectable( -1, 1, 1, nCount, fnSelectable );
				break;
			case VK_END:
				nTarget = itemlist::next_selectable( nCount, -1, 1, nCount, fnSelectable );
				break;
			case VK_ENTER:
				InvokeSelected();
				return;
			case ' ':
				// Space ticks the current row's check box, if it has one
				if( nCurrent >= 0 && m->cTyped.empty() && m->pcModel != NULL )
				{
					ItemData sItem;
					m->pcModel->GetItem( nCurrent, &sItem );
					if( sItem.eCheck != ItemData::CHECK_NONE )
					{
						_ToggleCheck( nCurrent );
						return;
					}
				}
				if( m->cSelection.IsMulti() && nCurrent >= 0 && m->cTyped.empty() )
				{
					std::vector<ItemIndex> cOld;
					m->cSelection.GetSelected( &cOld );
					m->cSelection.Toggle( nCurrent );
					_SelectionChanged( cOld );
					return;
				}
				break;
			default:
				break;
		}
		if( nTarget != -2 )
		{
			if( nTarget >= 0 && nTarget < nCount && _IsSelectable( nTarget ) )
				_MoveTo( nTarget, bShift );
			return;
		}
	}
	if( !bCtrl && ( unsigned char )pzString[0] >= 0x20 && pzString[0] != 0x7f )
	{
		_TypeSelect( pzString );
		return;
	}
	View::KeyDown( pzString, pzRawString, nQualifiers );
}

// Typing selects the next row whose search text starts with what was
// typed in the last second
void ItemList::_TypeSelect( const char* pzText )
{
	if( m->pcModel == NULL )
		return;
	bigtime_t nNow = get_system_time();
	if( nNow - m->nTypedTime > TYPE_SELECT_TIMEOUT )
		m->cTyped.clear();
	m->nTypedTime = nNow;
	m->cTyped += pzText;
	std::string cPrefix = m->cTyped;
	for( size_t i = 0; i < cPrefix.size(); ++i )
		cPrefix[i] = tolower( ( unsigned char )cPrefix[i] );

	int nCount = m->Count();
	// The same letter again steps through the matches
	int nStart = m->cSelection.Current();
	bool bRepeat = cPrefix.size() > 1 && cPrefix.find_first_not_of( cPrefix[0] ) == std::string::npos;
	if( bRepeat )
		cPrefix = cPrefix.substr( 0, 1 );
	int nFirst = ( nStart < 0 ) ? 0 : ( bRepeat || m->cTyped.size() == 1 ? nStart + 1 : nStart );
	for( int k = 0; k < nCount; ++k )
	{
		int i = ( nFirst + k ) % nCount;
		if( !_IsSelectable( i ) )
			continue;
		std::string c = m->pcModel->GetSearchText( i ).c_str();
		if( c.size() < cPrefix.size() )
			continue;
		bool bMatch = true;
		for( size_t j = 0; j < cPrefix.size() && bMatch; ++j )
			bMatch = tolower( ( unsigned char )c[j] ) == cPrefix[j];
		if( bMatch )
		{
			_MoveTo( i, false );
			return;
		}
	}
}

void ItemList::_OpenContextMenu( ItemIndex nIndex, const Point& cScreenPos )
{
	if( m->cMenuHandlers.IsEmpty() )
		return;
	delete m->pcMenu;
	m->pcMenu = new Menu( Rect( 0, 0, 0, 0 ), "item_list_menu", ITEMS_IN_COLUMN );
	std::shared_ptr<bool> pbAlive = m->pbAlive;
	m->cMenuHandlers( nIndex, *m->pcMenu );
	if( !*pbAlive || m->pcMenu->GetItemCount() == 0 )
		return;
	m->pcMenu->Open( cScreenPos );
}

void ItemList::Activated( bool bIsActive )
{
	// The selection's colour follows the focus
	std::vector<ItemIndex> c;
	m->cSelection.GetSelected( &c );
	if( c.size() > 64 )
		Invalidate();
	else
		for( size_t i = 0; i < c.size(); ++i )
			InvalidateItem( c[i] );
	Flush();
	View::Activated( bIsActive );
}

void ItemList::WindowActivated( bool bIsActive )
{
	m->bWindowActive = bIsActive;
	Invalidate();
	Flush();
	View::WindowActivated( bIsActive );
}

void ItemList::HandleMessage( Message* pcMessage )
{
	if( pcMessage->GetCode() == M_IL_SCROLLED )
	{
		_SetScroll( m->pcScrollBar->GetValue().AsFloat() );
		return;
	}
	View::HandleMessage( pcMessage );
}

// --- Columns ---------------------------------------------------------------------

float ItemList::_RowsTop() const
{
	return GetHeaderHeight();
}

float ItemList::_RowsHeight() const
{
	return std::max( 0.0f, view_height( this ) - _RowsTop() );
}

void ItemList::_LayoutChildren()
{
	Rect cBounds = GetBounds();
	if( !cBounds.IsValid() )
		return;
	float vBar = ControlLook::Get()->GetScrollBarSize( this );
	float vHeader = GetHeaderHeight();
	m->pcScrollBar->SetFrame( Rect( cBounds.right - vBar + 1, cBounds.top + vHeader, cBounds.right, cBounds.bottom ) );
	if( vHeader > 0.0f )
	{
		// Across the whole width: over the scroll bar's column too
		m->pcHeader->SetFrame( Rect( cBounds.left, cBounds.top, cBounds.right, cBounds.top + vHeader - 1.0f ) );
		if( m->pcHeader->IsVisible() == false )
			m->pcHeader->Show();
		m->pcHeader->Invalidate();
	}
	else if( m->pcHeader->IsVisible() )
		m->pcHeader->Hide();
}

void ItemList::_ColumnsChanged()
{
	_LayoutChildren();
	_UpdateScrollBar();
	_SetScroll( m->vScroll );
	Invalidate();
	Flush();
}

int ItemList::AddColumn( const String& cTitle, float vWidth, graphics::eAlignmentMode eAlign, bool bSortable )
{
	ItemListColumn sColumn;
	sColumn.cTitle = cTitle;
	sColumn.vWidth = std::max( MIN_COLUMN_WIDTH, vWidth );
	sColumn.eAlign = eAlign;
	sColumn.bSortable = bSortable;
	m->cColumns.push_back( sColumn );
	if( m->cColumns.size() == 1 )
		RowHeightsChanged();	// tables have one-line rows
	_ColumnsChanged();
	return m->cColumns.size() - 1;
}

void ItemList::RemoveColumn( int nColumn )
{
	if( nColumn < 0 || nColumn >= GetColumnCount() )
		return;
	m->cColumns.erase( m->cColumns.begin() + nColumn );
	if( m->nSortColumn == nColumn )
		m->nSortColumn = -1;
	else if( m->nSortColumn > nColumn )
		m->nSortColumn--;
	if( m->cColumns.empty() )
		RowHeightsChanged();
	_ColumnsChanged();
}

void ItemList::ClearColumns()
{
	m->cColumns.clear();
	m->nSortColumn = -1;
	RowHeightsChanged();
	_ColumnsChanged();
}

int ItemList::GetColumnCount() const
{
	return m->cColumns.size();
}

void ItemList::SetColumnTitle( int nColumn, const String& cTitle )
{
	if( nColumn < 0 || nColumn >= GetColumnCount() )
		return;
	m->cColumns[nColumn].cTitle = cTitle;
	m->pcHeader->Invalidate();
	Flush();
}

String ItemList::GetColumnTitle( int nColumn ) const
{
	if( nColumn < 0 || nColumn >= GetColumnCount() )
		return String();
	return m->cColumns[nColumn].cTitle;
}

void ItemList::SetColumnWidth( int nColumn, float vWidth )
{
	if( nColumn < 0 || nColumn >= GetColumnCount() )
		return;
	vWidth = floor( std::max( MIN_COLUMN_WIDTH, vWidth ) );
	if( vWidth == m->cColumns[nColumn].vWidth )
		return;
	m->cColumns[nColumn].vWidth = vWidth;
	m->pcHeader->Invalidate();
	Invalidate();
	Flush();
}

float ItemList::GetColumnWidth( int nColumn ) const
{
	if( nColumn < 0 || nColumn >= GetColumnCount() )
		return 0.0f;
	if( nColumn + 1 < GetColumnCount() )
		return m->cColumns[nColumn].vWidth;
	// The last one takes what is left
	float vLeft = 0.0f;
	for( int c = 0; c < nColumn; ++c )
		vLeft += m->cColumns[c].vWidth;
	return std::max( m->cColumns[nColumn].vWidth, _ContentWidth() - vLeft );
}

graphics::eAlignmentMode ItemList::GetColumnAlignment( int nColumn ) const
{
	if( nColumn < 0 || nColumn >= GetColumnCount() )
		return graphics::TEXTLAYOUT_ALIGN_LEFT;
	return m->cColumns[nColumn].eAlign;
}

bool ItemList::IsColumnSortable( int nColumn ) const
{
	return nColumn >= 0 && nColumn < GetColumnCount() && m->cColumns[nColumn].bSortable;
}

Rect ItemList::GetCellRect( ItemIndex nIndex, int nColumn ) const
{
	Rect cRow = GetItemRect( nIndex );
	if( nColumn < 0 || nColumn >= GetColumnCount() )
		return cRow;
	float vLeft = 0.0f;
	for( int c = 0; c < nColumn; ++c )
		vLeft += m->cColumns[c].vWidth;
	return Rect( vLeft, cRow.top, vLeft + GetColumnWidth( nColumn ) - 1.0f, cRow.bottom );
}

int ItemList::ColumnAt( float vX ) const
{
	float vLeft = 0.0f;
	for( int c = 0; c < GetColumnCount(); ++c )
	{
		float vRight = vLeft + GetColumnWidth( c );
		if( vX >= vLeft && vX < vRight )
			return c;
		vLeft = vRight;
	}
	return -1;
}

void ItemList::SetHeaderVisible( bool bVisible )
{
	if( bVisible == m->bHeaderVisible )
		return;
	m->bHeaderVisible = bVisible;
	_ColumnsChanged();
}

bool ItemList::IsHeaderVisible() const
{
	return m->bHeaderVisible;
}

float ItemList::GetHeaderHeight() const
{
	if( !m->bHeaderVisible || m->cColumns.empty() )
		return 0.0f;
	return text_height() + 10.0f;
}

void ItemList::SortBy( int nColumn, bool bAscending )
{
	// A list without columns (a grid, plain rows) sorts by the model's
	// columns all the same: 0 is the title
	if( GetColumnCount() > 0 && nColumn >= GetColumnCount() )
		return;
	m->nSortColumn = nColumn;
	m->bSortAscending = bAscending;
	if( m->pcHeader != NULL )
		m->pcHeader->Invalidate();
	Flush();
	if( nColumn < 0 )
		return;
	if( !m->cSortHandlers.IsEmpty() )
	{
		m->cSortHandlers( nColumn, bAscending );
		return;
	}
	if( m->pcModel == NULL )
		return;

	// Sort, then select the same rows at their new places
	std::vector<ItemIndex> cSelected;
	m->cSelection.GetSelected( &cSelected );
	ItemIndex nCurrent = m->cSelection.Current();
	std::vector<ItemIndex> cOld;
	m->bSorting = true;
	bool bSorted = m->pcModel->SortRows( nColumn, bAscending, &cOld );
	m->bSorting = false;
	if( !bSorted )
		return;
	if( cSelected.empty() )
		return;
	std::vector<ItemIndex> cNewOf( cOld.size(), -1 );
	for( size_t i = 0; i < cOld.size(); ++i )
		cNewOf[cOld[i]] = i;
	std::vector<ItemIndex> cBefore;
	m->cSelection.GetSelected( &cBefore );
	for( size_t i = 0; i < cSelected.size(); ++i )
		if( cSelected[i] != nCurrent && cSelected[i] < ( int )cNewOf.size() )
			m->cSelection.Toggle( cNewOf[cSelected[i]] );
	if( nCurrent >= 0 && nCurrent < ( int )cNewOf.size() )
	{
		if( m->cSelection.IsMulti() )
			m->cSelection.Toggle( cNewOf[nCurrent] );
		else
			m->cSelection.Select( cNewOf[nCurrent] );
		ScrollToItem( cNewOf[nCurrent] );
	}
	_SelectionChanged( cBefore );
}

int ItemList::GetSortColumn() const
{
	return m->nSortColumn;
}

bool ItemList::IsSortAscending() const
{
	return m->bSortAscending;
}

HandlerId ItemList::on_sort( std::function<void( int nColumn, bool bAscending )> fnHandler )
{
	return m->cSortHandlers.Add( std::move( fnHandler ), m->nNextId++ );
}

HandlerId ItemList::on_column_resized( IndexHandler fnHandler )
{
	return m->cResizeHandlers.Add( std::move( fnHandler ), m->nNextId++ );
}

// --- Grid ------------------------------------------------------------------------

void ItemList::SetGridMode( bool bGrid )
{
	if( bGrid == m->bGrid )
		return;
	m->bGrid = bGrid;
	m->bGridDirty = true;
	m->vScroll = 0.0f;
	_UpdateScrollBar();
	ScrollToItem( m->cSelection.Current() );
	Invalidate();
	Flush();
}

bool ItemList::IsGridMode() const
{
	return m->bGrid;
}

void ItemList::SetTileSize( const Point& cSize )
{
	m->cTileSize = Point( std::max( 16.0f, cSize.x ), std::max( 16.0f, cSize.y ) );
	m->bGridDirty = true;
	if( m->bGrid )
	{
		_UpdateScrollBar();
		_SetScroll( m->vScroll );
		Invalidate();
		Flush();
	}
}

Point ItemList::GetTileSize() const
{
	return m->cTileSize;
}

void ItemList::SetGridStyle( GridStyle eStyle )
{
	if( eStyle == m->eGridStyle )
		return;
	m->eGridStyle = eStyle;
	if( m->bGrid )
	{
		Invalidate();
		Flush();
	}
}

ItemList::GridStyle ItemList::GetGridStyle() const
{
	return m->eGridStyle;
}

int ItemList::GetGridColumns() const
{
	if( !m->bGrid )
		return 1;
	_UpdateGrid();
	return m->cGrid.Columns();
}

// The width the tiles are laid out in: the view less the scroll bar, which
// is always counted so showing it doesn't change the number of columns
static float grid_width( const ItemList* pcList )
{
	return std::max( 0.0f, view_width( pcList ) - ControlLook::Get()->GetScrollBarSize( const_cast<ItemList*>( pcList ) ) );
}

static int grid_columns( float vWidth, float vMinTile )
{
	return std::max( 1, ( int )( ( vWidth - 2.0f * GRID_PAD + GRID_GAP ) / ( vMinTile + GRID_GAP ) ) );
}

float ItemList::_GridTileWidth() const
{
	_UpdateGrid();
	int nColumns = m->cGrid.Columns();
	float vWidth = grid_width( this ) - 2.0f * GRID_PAD - ( nColumns - 1 ) * GRID_GAP;
	return std::max( m->cTileSize.x, ( float )floor( vWidth / nColumns ) );
}

void ItemList::_UpdateGrid() const
{
	if( !m->bGrid )
		return;
	float vWidth = grid_width( this );
	if( !m->bGridDirty && vWidth == m->vGridWidth )
		return;
	m->cGrid.Build( m->cOffsets, grid_columns( vWidth, m->cTileSize.x ), m->cTileSize.y + GRID_GAP, m->cOffsets.SectionHeight() );
	m->vGridWidth = vWidth;
	m->bGridDirty = false;
}

double ItemList::_Offset( ItemIndex nIndex ) const
{
	if( !m->bGrid )
		return m->cOffsets.Offset( nIndex );
	_UpdateGrid();
	// GRID_GAP above the first row of tiles too
	return m->cGrid.Offset( nIndex ) + ( m->cOffsets.IsSectionRow( nIndex ) ? 0.0f : GRID_GAP / 2.0f );
}

float ItemList::_Height( ItemIndex nIndex ) const
{
	if( !m->bGrid || m->cOffsets.IsSectionRow( nIndex ) )
		return m->cOffsets.Height( nIndex );
	return m->cTileSize.y;
}

double ItemList::_Total() const
{
	if( !m->bGrid )
		return m->cOffsets.Total();
	_UpdateGrid();
	return m->cGrid.Total() + GRID_GAP / 2.0f;
}

float ItemList::_LineHeight() const
{
	return m->bGrid ? m->cTileSize.y + GRID_GAP : m->cOffsets.RowHeight();
}

ItemIndex ItemList::_FirstAt( float vY ) const
{
	if( !m->bGrid )
		return m->cOffsets.IndexAt( vY );
	_UpdateGrid();
	return m->cGrid.IndexAt( vY );
}

int ItemList::_Column( ItemIndex nIndex ) const
{
	if( !m->bGrid )
		return 0;
	_UpdateGrid();
	return m->cGrid.Column( nIndex );
}

// --- Tree ------------------------------------------------------------------------

Rect ItemList::GetExpanderRect( ItemIndex nIndex ) const
{
	if( nIndex < 0 || nIndex >= m->Count() || m->pcModel == NULL || !m->pcModel->IsTree() || m->bGrid )
		return Rect();
	ItemData sItem;
	m->pcModel->GetItem( nIndex, &sItem );
	Rect cRow = GetColumnCount() > 0 ? GetCellRect( nIndex, 0 ) : GetItemRect( nIndex );
	float vLeft = cRow.left + 8.0f + sItem.nIndent * TREE_INDENT;
	float vTop = floor( cRow.top + ( cRow.Height() + 1.0f - EXPANDER_SIZE ) / 2.0f );
	return Rect( vLeft, vTop, vLeft + EXPANDER_SIZE - 1.0f, vTop + EXPANDER_SIZE - 1.0f );
}

bool ItemList::Expand( ItemIndex nIndex )
{
	return _SetExpanded( nIndex, true );
}

bool ItemList::Collapse( ItemIndex nIndex )
{
	return _SetExpanded( nIndex, false );
}

HandlerId ItemList::on_expanded( std::function<void( ItemIndex nIndex, bool bExpanded )> fnHandler )
{
	return m->cExpandHandlers.Add( std::move( fnHandler ), m->nNextId++ );
}

bool ItemList::_SetExpanded( ItemIndex nIndex, bool bExpanded )
{
	if( m->pcModel == NULL || nIndex < 0 || nIndex >= m->Count() )
		return false;
	ItemIndex nCurrent = m->cSelection.Current();
	if( !m->pcModel->SetExpanded( nIndex, bExpanded ) )
		return false;
	// Closing hid the current row: the closed row takes the selection
	if( !bExpanded && nCurrent > nIndex && m->cSelection.Current() < 0 && _IsSelectable( nIndex ) )
		_MoveTo( nIndex, false );
	// Opening: show as much of the new subtree as fits
	if( bExpanded )
	{
		ItemIndex nLast = nIndex;
		while( nLast + 1 < m->Count() && _AncestorIs( nLast + 1, nIndex ) )
			nLast++;
		ScrollToItem( nLast );
		ScrollToItem( nIndex );
	}
	InvalidateItem( nIndex );
	Flush();
	m->cExpandHandlers( nIndex, bExpanded );
	return true;
}

// Is nAncestor a parent (or further up) of nIndex
bool ItemList::_AncestorIs( ItemIndex nIndex, ItemIndex nAncestor ) const
{
	for( ItemIndex p = m->pcModel->GetParent( nIndex ); p >= 0; p = m->pcModel->GetParent( p ) )
	{
		if( p == nAncestor )
			return true;
		if( p < nAncestor )
			return false;
	}
	return false;
}

bool ItemList::DoEditCommand( edit_command eCommand )
{
	if( eCommand == EDIT_SELECT_ALL && IsMultiSelect() )
	{
		SelectAll();
		return( true );
	}
	return( false );
}
