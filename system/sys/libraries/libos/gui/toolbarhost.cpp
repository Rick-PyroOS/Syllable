/*  libos - os::ToolBarHost: toolbars in bands
 *  Copyright (C) 2026 The Pyro team
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 */

#include <algorithm>
#include <math.h>
#include <gui/toolbarhost.h>
#include <gui/toolbar.h>
#include <gui/menu.h>
#include <gui/checkmenu.h>
#include <gui/window.h>
#include <util/message.h>
#include <graphics/controllook.h>
#include <graphics/graphics.h>

using namespace os;

namespace
{

const float BAND_GAP = 2.0f;		// between toolbars in a row
const float DROP_MARGIN = 8.0f;		// how far past its edges a host takes a dragged toolbar

enum
{
	M_TOGGLE_BAR = 0x7e570210,
	M_LARGE_ICONS,
	M_SHOW_LABELS,
	M_LOCK
};

struct Band
{
	ToolBar* pcBar;
	float vOffset;		// where the user put it along the row
	bool bShown;
	bool bHiddenByUs;
	float vLaidStart;	// where it is along the row now
};

typedef std::vector<Band> Row;

}

class ToolBarHost::Private
{
public:
	Private()
	{
		m_bLocked = false;
		m_vIconSize = 16.0f;
		m_bLabels = true;
		m_pcContextMenu = NULL;
		m_pcContextBar = NULL;
		m_bLayingOut = false;
		m_vThickness = 0.0f;
	}
	~Private()
	{
		delete m_pcContextMenu;
	}

	bool Find( const ToolBar* pcBar, int* pnRow, int* pnIndex ) const
	{
		for( size_t r = 0; r < m_cRows.size(); ++r )
			for( size_t i = 0; i < m_cRows[r].size(); ++i )
				if( m_cRows[r][i].pcBar == pcBar )
				{
					*pnRow = int( r );
					*pnIndex = int( i );
					return true;
				}
		return false;
	}

	orientation m_eOrientation;
	std::vector<Row> m_cRows;
	std::vector<std::pair<float, float> > m_cRowSpans;	// each row's start and thickness, across
	bool m_bLocked;
	float m_vIconSize;
	bool m_bLabels;
	Menu* m_pcContextMenu;
	ToolBar* m_pcContextBar;	// The toolbar right-clicked, while its menu is made
	bool m_bLayingOut;
	float m_vThickness;
	CallbackList<> m_cLayoutChanged;
};

ToolBarHost::ToolBarHost( const Rect& cFrame, const String& cName, orientation eOrientation, uint32 nResizeMask, uint32 nFlags )
	: View( cFrame, cName, nResizeMask, nFlags | WID_WILL_DRAW | WID_FULL_UPDATE_ON_RESIZE )
{
	m = new Private;
	m->m_eOrientation = eOrientation;
}

ToolBarHost::~ToolBarHost()
{
	delete m;
}

orientation ToolBarHost::GetOrientation() const
{
	return m->m_eOrientation;
}

// Set a toolbar up as the host's: its orientation, grip, icons
static void adopt( ToolBarHost* pcHost, ToolBar* pcBar, bool bLabels, bool bLocked, float vIconSize )
{
	pcBar->SetResizeMask( CF_FOLLOW_NONE );
	pcBar->SetOrientation( pcHost->GetOrientation() );
	pcBar->SetMovable( !bLocked );
	pcBar->SetIconSize( vIconSize );
	if( !bLabels )
		pcBar->SetButtonStyle( ToolBar::BUTTONS_ICON_ONLY );
}

void ToolBarHost::AddToolBar( ToolBar* pcToolBar, int nRow )
{
	Band sBand = { pcToolBar, 0.0f, true, false, 0.0f };
	if( nRow < 0 || nRow >= int( m->m_cRows.size() ) )
	{
		m->m_cRows.push_back( Row() );
		nRow = int( m->m_cRows.size() ) - 1;
	}
	// After the others
	Row& cRow = m->m_cRows[nRow];
	if( !cRow.empty() )
		sBand.vOffset = cRow.back().vOffset + 1.0f;
	cRow.push_back( sBand );
	View::AddChild( pcToolBar );
	pcToolBar->_SetHost( this );
	adopt( this, pcToolBar, m->m_bLabels, m->m_bLocked, m->m_vIconSize );
	_Changed( true );
}

void ToolBarHost::RemoveToolBar( ToolBar* pcToolBar )
{
	int r, i;
	if( !m->Find( pcToolBar, &r, &i ) )
		return;
	if( m->m_cRows[r][i].bHiddenByUs )
		pcToolBar->Show( true );
	m->m_cRows[r].erase( m->m_cRows[r].begin() + i );
	if( m->m_cRows[r].empty() )
		m->m_cRows.erase( m->m_cRows.begin() + r );
	View::RemoveChild( pcToolBar );
	pcToolBar->_SetHost( NULL );
	_Changed( true );
}

void ToolBarHost::ReplaceToolBar( ToolBar* pcOld, ToolBar* pcNew )
{
	int r, i;
	if( !m->Find( pcOld, &r, &i ) )
	{
		AddToolBar( pcNew );
		return;
	}
	Band& sBand = m->m_cRows[r][i];
	if( sBand.bHiddenByUs )
		pcOld->Show( true );
	View::RemoveChild( pcOld );
	pcOld->_SetHost( NULL );
	sBand.pcBar = pcNew;
	sBand.bHiddenByUs = false;
	View::AddChild( pcNew );
	pcNew->_SetHost( this );
	adopt( this, pcNew, m->m_bLabels, m->m_bLocked, m->m_vIconSize );
	_Changed( true );
}

// Move a toolbar to row nRow (a new row there if bNewRow), at vOffset
static void move_band( std::vector<Row>& cRows, int nFromRow, int nFromIndex, int nRow, bool bNewRow, float vOffset )
{
	Band sBand = cRows[nFromRow][nFromIndex];
	cRows[nFromRow].erase( cRows[nFromRow].begin() + nFromIndex );
	if( cRows[nFromRow].empty() )
	{
		cRows.erase( cRows.begin() + nFromRow );
		if( nRow > nFromRow )
			nRow--;
	}
	if( bNewRow || nRow >= int( cRows.size() ) )
	{
		nRow = std::min( std::max( nRow, 0 ), int( cRows.size() ) );
		cRows.insert( cRows.begin() + nRow, Row() );
	}
	Row& cRow = cRows[nRow];
	sBand.vOffset = std::max( 0.0f, vOffset );
	size_t nAt = 0;
	while( nAt < cRow.size() && cRow[nAt].vLaidStart <= sBand.vOffset )
		nAt++;
	cRow.insert( cRow.begin() + nAt, sBand );
	// Bands after it keep their order: none starts before it
	for( size_t i = nAt + 1; i < cRow.size(); ++i )
		cRow[i].vOffset = std::max( cRow[i].vOffset, sBand.vOffset + 1.0f );
}

void ToolBarHost::MoveToolBar( ToolBar* pcToolBar, int nRow, float vOffset )
{
	int r, i;
	if( !m->Find( pcToolBar, &r, &i ) )
		return;
	move_band( m->m_cRows, r, i, nRow, nRow >= int( m->m_cRows.size() ), vOffset );
	_Changed( true );
}

int ToolBarHost::GetToolBarCount() const
{
	int n = 0;
	for( size_t r = 0; r < m->m_cRows.size(); ++r )
		n += int( m->m_cRows[r].size() );
	return n;
}

ToolBar* ToolBarHost::GetToolBarAt( int nIndex ) const
{
	for( size_t r = 0; r < m->m_cRows.size(); ++r )
	{
		if( nIndex < int( m->m_cRows[r].size() ) )
			return m->m_cRows[r][nIndex].pcBar;
		nIndex -= int( m->m_cRows[r].size() );
	}
	return NULL;
}

ToolBar* ToolBarHost::FindToolBar( const String& cName ) const
{
	for( int i = 0; i < GetToolBarCount(); ++i )
		if( GetToolBarAt( i )->GetName() == cName )
			return GetToolBarAt( i );
	return NULL;
}

int ToolBarHost::GetRowCount() const
{
	return int( m->m_cRows.size() );
}

int ToolBarHost::GetRowOf( const ToolBar* pcToolBar ) const
{
	int r, i;
	return m->Find( pcToolBar, &r, &i ) ? r : -1;
}

void ToolBarHost::SetToolBarShown( ToolBar* pcToolBar, bool bShown )
{
	int r, i;
	if( !m->Find( pcToolBar, &r, &i ) || m->m_cRows[r][i].bShown == bShown )
		return;
	m->m_cRows[r][i].bShown = bShown;
	_Changed( true );
}

bool ToolBarHost::IsToolBarShown( const ToolBar* pcToolBar ) const
{
	int r, i;
	return m->Find( pcToolBar, &r, &i ) && m->m_cRows[r][i].bShown;
}

void ToolBarHost::SetLocked( bool bLocked )
{
	if( bLocked == m->m_bLocked )
		return;
	m->m_bLocked = bLocked;
	for( int i = 0; i < GetToolBarCount(); ++i )
		GetToolBarAt( i )->SetMovable( !bLocked );
	_Changed( true );
}

bool ToolBarHost::IsLocked() const
{
	return m->m_bLocked;
}

void ToolBarHost::SetIconSize( float vSize )
{
	if( vSize == m->m_vIconSize )
		return;
	m->m_vIconSize = vSize;
	for( int i = 0; i < GetToolBarCount(); ++i )
		GetToolBarAt( i )->SetIconSize( vSize );
	_Changed( true );
}

float ToolBarHost::GetIconSize() const
{
	return m->m_vIconSize;
}

void ToolBarHost::SetLabelsShown( bool bShown )
{
	if( bShown == m->m_bLabels )
		return;
	m->m_bLabels = bShown;
	for( int i = 0; i < GetToolBarCount(); ++i )
		GetToolBarAt( i )->SetButtonStyle( bShown ? ToolBar::BUTTONS_TEXT_UNDER_ICON : ToolBar::BUTTONS_ICON_ONLY );
	_Changed( true );
}

bool ToolBarHost::AreLabelsShown() const
{
	return m->m_bLabels;
}

JSON ToolBarHost::SaveLayout() const
{
	JSON cLayout;
	_SaveInto( cLayout );
	return cLayout;
}

void ToolBarHost::_SaveInto( JSON& cLayout ) const
{
	cLayout.SetBool( "locked", m->m_bLocked );
	cLayout.SetDouble( "icon_size", m->m_vIconSize );
	cLayout.SetBool( "labels", m->m_bLabels );
	for( size_t r = 0; r < m->m_cRows.size(); ++r )
	{
		for( size_t i = 0; i < m->m_cRows[r].size(); ++i )
		{
			const Band& sBand = m->m_cRows[r][i];
			JSON cBar = cLayout.AddObject( "toolbars" );
			cBar.SetString( "name", sBand.pcBar->GetName() );
			cBar.SetInt32( "row", int32( r ) );
			cBar.SetDouble( "offset", sBand.vOffset );
			cBar.SetBool( "shown", sBand.bShown );
			for( int n = 0; n < sBand.pcBar->GetItemCount(); ++n )
			{
				String cItem = sBand.pcBar->GetItemAt( n )->GetName();
				if( !sBand.pcBar->IsItemShown( cItem ) )
					cBar.AddString( "hidden", cItem );
			}
		}
	}
}

status_t ToolBarHost::RestoreLayout( const JSON& cLayout )
{
	if( !cLayout.IsObject() )
		return -1;
	// The named toolbars, in the saved rows; others keep their rows after
	std::vector<Row> cRows;
	const int nCount = cLayout.GetCount( "toolbars" );
	for( int n = 0; n < nCount; ++n )
	{
		JSON cBar = cLayout.GetObject( "toolbars", n );
		int r, i;
		ToolBar* pcBar = FindToolBar( cBar.GetString( "name" ) );
		if( pcBar == NULL || !m->Find( pcBar, &r, &i ) )
			continue;
		Band sBand = m->m_cRows[r][i];
		m->m_cRows[r].erase( m->m_cRows[r].begin() + i );
		sBand.vOffset = float( cBar.GetDouble( "offset", 0.0 ) );
		sBand.bShown = cBar.GetBool( "shown", true );
		const int nRow = std::max( 0, int( cBar.GetInt32( "row", 0 ) ) );
		if( nRow >= int( cRows.size() ) )
			cRows.resize( nRow + 1 );
		cRows[nRow].push_back( sBand );
		// Items: shown unless listed
		std::vector<String> cHidden;
		for( int h = 0; h < cBar.GetCount( "hidden" ); ++h )
			cHidden.push_back( cBar.GetString( "hidden", "", h ) );
		for( int h = 0; h < pcBar->GetItemCount(); ++h )
		{
			String cItem = pcBar->GetItemAt( h )->GetName();
			pcBar->SetItemShown( cItem, std::find( cHidden.begin(), cHidden.end(), cItem ) == cHidden.end() );
		}
	}
	for( size_t r = 0; r < m->m_cRows.size(); ++r )
		if( !m->m_cRows[r].empty() )
			cRows.push_back( m->m_cRows[r] );
	// No gaps, each row in its saved order
	std::vector<Row> cKept;
	for( size_t r = 0; r < cRows.size(); ++r )
	{
		if( cRows[r].empty() )
			continue;
		std::stable_sort( cRows[r].begin(), cRows[r].end(), []( const Band& a, const Band& b ) { return a.vOffset < b.vOffset; } );
		cKept.push_back( cRows[r] );
	}
	m->m_cRows = cKept;

	m->m_bLocked = !cLayout.GetBool( "locked", m->m_bLocked );	// toggled back by SetLocked()
	SetLocked( !m->m_bLocked );
	SetIconSize( float( cLayout.GetDouble( "icon_size", m->m_vIconSize ) ) );
	SetLabelsShown( cLayout.GetBool( "labels", m->m_bLabels ) );
	_Changed( true );
	return 0;
}

HandlerId ToolBarHost::on_layout_changed( std::function<void()> fnHandler )
{
	return m->m_cLayoutChanged.Add( fnHandler );
}

bool ToolBarHost::remove_handler( HandlerId nId )
{
	return m->m_cLayoutChanged.Remove( nId ) || View::remove_handler( nId );
}

// Lay the rows out vLength long: the thickness they take, and with bApply
// the toolbars' frames
static float layout_rows( std::vector<Row>& cRows, std::vector<std::pair<float, float> >* pcSpans,
						  bool bVertical, float vLength, bool bApply )
{
	float vAcross = 0.0f;
	if( pcSpans != NULL )
		pcSpans->clear();
	for( size_t r = 0; r < cRows.size(); ++r )
	{
		const float vRowStart = vAcross;
		std::vector<Band*> cShown;
		for( size_t i = 0; i < cRows[r].size(); ++i )
			if( cRows[r][i].bShown )
				cShown.push_back( &cRows[r][i] );

		// Lines: as many toolbars as fit at their smallest, at least one
		size_t nFirst = 0;
		while( nFirst < cShown.size() )
		{
			size_t nEnd = nFirst;
			float vMin = 0.0f;
			while( nEnd < cShown.size() )
			{
				Point cMin = cShown[nEnd]->pcBar->GetMinimumSize();
				float v = ( bVertical ? cMin.y : cMin.x ) + ( nEnd > nFirst ? BAND_GAP : 0.0f );
				if( nEnd > nFirst && vMin + v > vLength )
					break;
				vMin += v;
				nEnd++;
			}
			// Their lengths: as they want, shrunk from the last while too long
			std::vector<float> cLengths, cMins;
			float vTotal = 0.0f, vThick = 0.0f;
			for( size_t i = nFirst; i < nEnd; ++i )
			{
				Point cWant = cShown[i]->pcBar->GetPreferredSize( false );
				Point cMin = cShown[i]->pcBar->GetMinimumSize();
				cLengths.push_back( bVertical ? cWant.y : cWant.x );
				cMins.push_back( bVertical ? cMin.y : cMin.x );
				vTotal += cLengths.back() + ( i > nFirst ? BAND_GAP : 0.0f );
				vThick = std::max( vThick, bVertical ? cWant.x : cWant.y );
			}
			const bool bFits = vTotal <= vLength;
			for( int i = int( cLengths.size() ) - 1; i >= 0 && vTotal > vLength; --i )
			{
				float vCut = std::min( vTotal - vLength, cLengths[i] - cMins[i] );
				cLengths[i] -= vCut;
				vTotal -= vCut;
			}
			// Where they go: at their offsets if there is room, else packed
			float vPos = 0.0f;
			for( size_t i = nFirst; i < nEnd; ++i )
			{
				const size_t k = i - nFirst;
				float vStart = vPos;
				if( bFits )
				{
					float vAfter = 0.0f;	// what the rest need
					for( size_t j = k; j < cLengths.size(); ++j )
						vAfter += cLengths[j] + ( j > k ? BAND_GAP : 0.0f );
					vStart = std::max( vPos, std::min( cShown[i]->vOffset, vLength - vAfter ) );
				}
				cShown[i]->vLaidStart = vStart;
				vPos = vStart + cLengths[k] + BAND_GAP;
			}
			// A toolbar with an item that grows takes the room up to the next
			for( size_t i = nFirst; i < nEnd; ++i )
			{
				const size_t k = i - nFirst;
				if( bFits && cShown[i]->pcBar->HasFreeWidthItems() )
				{
					const float vNext = i + 1 < nEnd ? cShown[i + 1]->vLaidStart - BAND_GAP : vLength;
					cLengths[k] = std::max( cLengths[k], vNext - cShown[i]->vLaidStart );
				}
				if( bApply )
				{
					const float vStart = cShown[i]->vLaidStart;
					Rect cFrame = bVertical ? Rect( vAcross, vStart, vAcross + vThick - 1.0f, vStart + cLengths[k] - 1.0f )
											: Rect( vStart, vAcross, vStart + cLengths[k] - 1.0f, vAcross + vThick - 1.0f );
					cShown[i]->pcBar->SetFrame( cFrame );
				}
			}
			vAcross += vThick;
			nFirst = nEnd;
		}
		if( pcSpans != NULL )
			pcSpans->push_back( std::make_pair( vRowStart, vAcross - vRowStart ) );
	}
	return vAcross;
}

float ToolBarHost::GetThickness( float vLength ) const
{
	std::vector<Row> cRows = m->m_cRows;
	float vThick = layout_rows( cRows, NULL, m->m_eOrientation == VERTICAL, vLength, false );
	// Room for the strip's edge line
	return vThick > 0.0f ? vThick + 1.0f : 0.0f;
}

Point ToolBarHost::GetPreferredSize( bool bLargest ) const
{
	const Rect cBounds = GetBounds();
	if( m->m_eOrientation == VERTICAL )
		return Point( GetThickness( cBounds.Height() + 1.0f ), bLargest ? COORD_MAX : 0.0f );
	return Point( bLargest ? COORD_MAX : 0.0f, GetThickness( cBounds.Width() + 1.0f ) );
}

void ToolBarHost::_Layout()
{
	if( m->m_bLayingOut )
		return;
	m->m_bLayingOut = true;
	const bool bVertical = m->m_eOrientation == VERTICAL;
	const Rect cBounds = GetBounds();
	m->m_vThickness = layout_rows( m->m_cRows, &m->m_cRowSpans, bVertical, bVertical ? cBounds.Height() + 1.0f : cBounds.Width() + 1.0f, true );
	for( size_t r = 0; r < m->m_cRows.size(); ++r )
		for( size_t i = 0; i < m->m_cRows[r].size(); ++i )
		{
			Band& sBand = m->m_cRows[r][i];
			if( sBand.bShown == sBand.bHiddenByUs )
			{
				sBand.pcBar->Show( sBand.bShown );
				sBand.bHiddenByUs = !sBand.bShown;
			}
		}
	m->m_bLayingOut = false;
	Invalidate();
}

// Something moved or changed size: lay out, let the window fit its bars
// round a new thickness, and tell the app
void ToolBarHost::_Changed( bool bNotify )
{
	_Layout();
	Window* pcWindow = GetWindow();
	if( pcWindow != NULL && pcWindow->_IsToolBarHost( this ) )
		pcWindow->_LayoutBars();
	Flush();
	if( bNotify )
		m->m_cLayoutChanged();
}

void ToolBarHost::_ToolBarResized( ToolBar* pcToolBar )
{
	int r, i;
	if( !m->m_bLayingOut && m->Find( pcToolBar, &r, &i ) )
		_Changed( false );
}

// Dragging pcToolBar by its grip: cGrab is where in the toolbar it was taken
void ToolBarHost::_Drag( ToolBar* pcToolBar, const Point& cScreenPointer, const Point& cGrab )
{
	ToolBarHost* pcHost = pcToolBar->GetHost();
	if( pcHost == NULL || pcHost->IsLocked() )
		return;
	// This host, near enough; else another of the window's
	ToolBarHost* pcTarget = pcHost;
	Point cLocal = pcHost->ConvertFromScreen( cScreenPointer );
	Rect cNear = pcHost->GetBounds();
	if( pcHost->GetOrientation() == VERTICAL )
		cNear.Resize( -DROP_MARGIN, 0.0f, DROP_MARGIN, 0.0f );
	else
		cNear.Resize( 0.0f, -DROP_MARGIN, 0.0f, DROP_MARGIN );
	if( !cNear.DoIntersect( cLocal ) && pcHost->GetWindow() != NULL )
	{
		ToolBarHost* pcOther = pcHost->GetWindow()->_ToolBarHostAt( cScreenPointer );
		if( pcOther != NULL && !pcOther->IsLocked() )
			pcTarget = pcOther;
	}
	if( pcTarget != pcHost )
	{
		pcHost->RemoveToolBar( pcToolBar );
		pcTarget->AddToolBar( pcToolBar, -1 );
	}
	Point cPointer = pcTarget->ConvertFromScreen( cScreenPointer );
	Point cGrabbed = cGrab;
	if( pcTarget != pcHost )
		cGrabbed = Point( 4.0f, 4.0f );		// it turned: hold it by its start
	pcTarget->_DropAt( pcToolBar, cPointer, cPointer - cGrabbed );
}

bool ToolBarHost::_DropAt( ToolBar* pcToolBar, const Point& cPointer, const Point& cTopLeft )
{
	int r, i;
	if( !m->Find( pcToolBar, &r, &i ) )
		return false;
	const bool bVertical = m->m_eOrientation == VERTICAL;
	const float vAcross = bVertical ? cPointer.x : cPointer.y;
	const float vAlong = std::max( 0.0f, bVertical ? cTopLeft.y : cTopLeft.x );
	const bool bAlone = m->m_cRows[r].size() == 1;
	const int nRows = int( m->m_cRows.size() );

	int nRow = r;
	bool bNewRow = false;
	if( vAcross < 0.0f )
	{
		nRow = 0;
		bNewRow = !( bAlone && r == 0 );
	}
	else if( vAcross >= m->m_vThickness )
	{
		nRow = nRows;
		bNewRow = !( bAlone && r == nRows - 1 );
		if( !bNewRow )
			nRow = r;
	}
	else
	{
		for( size_t n = 0; n < m->m_cRowSpans.size(); ++n )
			if( vAcross >= m->m_cRowSpans[n].first && vAcross < m->m_cRowSpans[n].first + m->m_cRowSpans[n].second )
				nRow = int( n );
	}
	// Already where it would go
	if( !bNewRow && nRow == r && fabs( m->m_cRows[r][i].vOffset - vAlong ) < 1.0f )
		return false;
	move_band( m->m_cRows, r, i, nRow, bNewRow, vAlong );
	_Changed( false );
	return true;
}

Menu* ToolBarHost::MakeContextMenu()
{
	Menu* pcMenu = new Menu( Rect(), "toolbars", ITEMS_IN_COLUMN );
	std::vector<ToolBarHost*> cHosts;
	if( GetWindow() != NULL )
		cHosts = GetWindow()->_GetToolBarHosts();
	if( std::find( cHosts.begin(), cHosts.end(), this ) == cHosts.end() )
		cHosts.push_back( this );
	for( size_t h = 0; h < cHosts.size(); ++h )
	{
		for( int i = 0; i < cHosts[h]->GetToolBarCount(); ++i )
		{
			ToolBar* pcBar = cHosts[h]->GetToolBarAt( i );
			Message* pcMsg = new Message( M_TOGGLE_BAR );
			pcMsg->AddPointer( "toolbar", pcBar );
			pcMenu->AddItem( new CheckMenu( pcBar->GetTitle(), pcMsg, cHosts[h]->IsToolBarShown( pcBar ) ) );
		}
	}
	if( pcMenu->GetItemCount() > 0 )
		pcMenu->AddSeparator();
	if( m->m_pcContextBar != NULL )
	{
		if( Menu* pcCustomise = m->m_pcContextBar->_MakeCustomiseMenu() )
		{
			pcMenu->AddItem( pcCustomise );
			pcMenu->AddSeparator();
		}
	}
	pcMenu->AddItem( new CheckMenu( "Large icons", new Message( M_LARGE_ICONS ), m->m_vIconSize > 16.0f ) );
	pcMenu->AddItem( new CheckMenu( "Show labels", new Message( M_SHOW_LABELS ), m->m_bLabels ) );
	pcMenu->AddItem( new CheckMenu( "Lock toolbars", new Message( M_LOCK ), m->m_bLocked ) );
	pcMenu->SetTargetForItems( this );
	return pcMenu;
}

void ToolBarHost::HandleMessage( Message* pcMessage )
{
	std::vector<ToolBarHost*> cHosts;
	if( GetWindow() != NULL )
		cHosts = GetWindow()->_GetToolBarHosts();
	if( std::find( cHosts.begin(), cHosts.end(), this ) == cHosts.end() )
		cHosts.push_back( this );
	switch( pcMessage->GetCode() )
	{
		case M_TOGGLE_BAR:
		{
			void* pBar = NULL;
			pcMessage->FindPointer( "toolbar", &pBar );
			for( size_t h = 0; h < cHosts.size(); ++h )
				for( int i = 0; i < cHosts[h]->GetToolBarCount(); ++i )
					if( cHosts[h]->GetToolBarAt( i ) == pBar )
					{
						ToolBar* pcBar = cHosts[h]->GetToolBarAt( i );
						cHosts[h]->SetToolBarShown( pcBar, !cHosts[h]->IsToolBarShown( pcBar ) );
						return;
					}
			return;
		}
		case M_LARGE_ICONS:
		{
			const float vSize = m->m_vIconSize > 16.0f ? 16.0f : 24.0f;
			for( size_t h = 0; h < cHosts.size(); ++h )
				cHosts[h]->SetIconSize( vSize );
			return;
		}
		case M_SHOW_LABELS:
		{
			const bool bShow = !m->m_bLabels;
			for( size_t h = 0; h < cHosts.size(); ++h )
				cHosts[h]->SetLabelsShown( bShow );
			return;
		}
		case M_LOCK:
		{
			const bool bLock = !m->m_bLocked;
			for( size_t h = 0; h < cHosts.size(); ++h )
				cHosts[h]->SetLocked( bLock );
			return;
		}
	}
	View::HandleMessage( pcMessage );
}

void ToolBarHost::FrameSized( const Point& cDelta )
{
	_Layout();
	View::FrameSized( cDelta );
}

void ToolBarHost::Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics )
{
	graphics::ControlLook::Get()->DrawToolBar( cGraphics, this, GetBounds(), 0 );
}

void ToolBarHost::MouseDown( const Point& cPosition, uint32 nButtons )
{
	if( nButtons != 2 )
	{
		View::MouseDown( cPosition, nButtons );
		return;
	}
	_OpenContextMenu( ConvertToScreen( cPosition ), NULL );
}

void ToolBarHost::_OpenContextMenu( const Point& cScreenPos, ToolBar* pcToolBar )
{
	if( m->m_pcContextMenu != NULL && m->m_pcContextMenu->GetWindow() != NULL )
		return;		// Open
	delete m->m_pcContextMenu;
	m->m_pcContextBar = pcToolBar;
	m->m_pcContextMenu = MakeContextMenu();
	m->m_pcContextBar = NULL;
	m->m_pcContextMenu->Open( cScreenPos );
}

ToolBar* ToolBarHost::GetContextToolBar() const
{
	return m->m_pcContextBar;
}
