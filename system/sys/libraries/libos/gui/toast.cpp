/*  libos - toast notifications: ToastView and ToastStack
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
 */

#include <gui/toast.h>
#include <gui/window.h>
#include <gui/animate.h>
#include <gui/button.h>
#include <gui/desktop.h>
#include <gui/bitmap.h>
#include <gui/image.h>
#include <util/looper.h>
#include <util/locker.h>
#include <util/message.h>
#include <graphics/controllook.h>
#include <graphics/graphics.h>
#include <graphics/graphics_image.h>
#include <graphics/gfont.h>
#include <graphics/textlayout.h>
#include <graphics/textmetrics.h>
#include <graphics/fillstyle.h>
#include <graphics/penstyle.h>
#include <graphics/shape.h>
#include <graphics/svgimage.h>
#include <atheos/time.h>

#include <math.h>
#include <algorithm>

using namespace os;

const float ToastView::WIDTH = 360.0f;

const float ToastStack::MARGIN = 12.0f;
const float ToastStack::SPACING = 8.0f;
const bigtime_t ToastStack::ANIMATION_TIME = 220000;
const float ToastStack::DRAG_DISMISS = 90.0f;

// The pieces of a toast: the icon's size, the gaps, the close button's size
// and the progress bar's thickness
static const float ICON_SIZE = 32.0f;
static const float ICON_GAP = 12.0f;
static const float LINE_GAP = 4.0f;
static const float CLOSE_SIZE = 16.0f;
static const float PROGRESS_HEIGHT = 6.0f;
static const float SECTION_GAP = 10.0f;
static const float BUTTON_GAP = 8.0f;
// How far a press must move before it is a drag
static const float DRAG_START = 4.0f;

static void title_font( graphics::GFont& cFont )
{
	cFont.SetWeight( graphics::FONT_WEIGHT_SEMIBOLD );
}

static void small_font( graphics::GFont& cFont )
{
	if( cFont.IsAbsoluteSize() )
		cFont.SetAbsoluteSize( cFont.GetSize() * 0.88 );
	else
		cFont.SetSize( int( cFont.GetSize() * 0.88 ) );
}

static float line_height( const graphics::GFont& cFont )
{
	return ceil( graphics::MeasureText( "Ag", cFont, false ).y );
}

// The pieces of a toast laid out in a card of width vWidth, from (0, 0)
struct ToastLayout
{
	Rect cIcon;
	Rect cTitle;
	Rect cTime;
	Rect cClose;
	Rect cBody;
	Rect cProgress;
	Rect cButtons;		// The row the buttons go in, right-aligned
	Point cButtonSize;	// Each button's size
	float vHeight;
};

static ToastLayout layout_toast( const ToastInfo& sInfo, float vWidth, View* pcView )
{
	graphics::ControlLook* pcLook = graphics::ControlLook::Get();
	const Rect cInsets = pcLook->GetToastInsets( pcView );
	ToastLayout s;
	const float vLeft = cInsets.left;
	const float vRight = vWidth - 1.0f - cInsets.right;
	float y = cInsets.top;

	s.cIcon = Rect( vLeft, y, vLeft + ICON_SIZE - 1.0f, y + ICON_SIZE - 1.0f );
	const float vText = vLeft + ICON_SIZE + ICON_GAP;

	graphics::GFont cTitleFont;
	title_font( cTitleFont );
	graphics::GFont cBodyFont;
	graphics::GFont cSmallFont;
	small_font( cSmallFont );

	// The title row: the title, the time after it and the close button at
	// the end
	const float vTitleH = line_height( cTitleFont );
	float vTitleRight = vRight;
	if( sInfo.bClosable )
	{
		const float vTop = y + floor( ( vTitleH - CLOSE_SIZE ) / 2.0f );
		s.cClose = Rect( vRight - CLOSE_SIZE + 1.0f, vTop, vRight, vTop + CLOSE_SIZE - 1.0f );
		vTitleRight = s.cClose.left - 6.0f;
	}
	else
		s.cClose = Rect();
	if( !sInfo.cTimestamp.empty() )
	{
		const float vTimeW = ceil( graphics::MeasureText( sInfo.cTimestamp, cSmallFont, false ).x );
		s.cTime = Rect( vTitleRight - vTimeW + 1.0f, y, vTitleRight, y + vTitleH - 1.0f );
		vTitleRight = s.cTime.left - 8.0f;
	}
	else
		s.cTime = Rect();
	s.cTitle = Rect( vText, y, std::max( vText, vTitleRight ), y + vTitleH - 1.0f );
	y += vTitleH;

	// The body, wrapped, at most MAX_BODY_LINES lines
	if( !sInfo.cBody.empty() )
	{
		y += LINE_GAP;
		const float vBodyW = vRight - vText + 1.0f;
		const float vLine = line_height( cBodyFont );
		float vBodyH = ceil( graphics::MeasureText( sInfo.cBody, cBodyFont, false, vBodyW ).y );
		vBodyH = std::min( vBodyH, vLine * ToastInfo::MAX_BODY_LINES );
		s.cBody = Rect( vText, y, vRight, y + vBodyH - 1.0f );
		y += vBodyH;
	}
	else
		s.cBody = Rect();
	y = std::max( y, s.cIcon.bottom + 1.0f );

	if( sInfo.vProgress >= 0.0f )
	{
		y += SECTION_GAP;
		s.cProgress = Rect( vText, y, vRight, y + PROGRESS_HEIGHT - 1.0f );
		y += PROGRESS_HEIGHT;
	}
	else
		s.cProgress = Rect();

	const int nActions = std::min( ( int )sInfo.cActions.size(), ToastInfo::MAX_ACTIONS );
	if( nActions > 0 )
	{
		y += SECTION_GAP + 2.0f;
		// Buttons as wide as the widest label, side by side at the end
		float vMaxLabel = 0.0f;
		for( int i = 0; i < nActions; ++i )
			vMaxLabel = std::max( vMaxLabel, graphics::MeasureText( sInfo.cActions[i], cBodyFont, false ).x );
		const float vButtonH = ceil( line_height( cBodyFont ) + 12.0f );
		float vButtonW = ceil( std::max( 72.0f, vMaxLabel + 28.0f ) );
		const float vRoom = vRight - vText + 1.0f;
		vButtonW = std::min( vButtonW, floor( ( vRoom - BUTTON_GAP * ( nActions - 1 ) ) / nActions ) );
		s.cButtonSize = Point( vButtonW, vButtonH );
		s.cButtons = Rect( vText, y, vRight, y + vButtonH - 1.0f );
		y += vButtonH;
	}
	else
	{
		s.cButtons = Rect();
		s.cButtonSize = Point( 0.0f, 0.0f );
	}
	s.vHeight = ceil( y + cInsets.bottom );
	return s;
}

//----------------------------------------------------------------------------
// ToastView
//----------------------------------------------------------------------------

class ToastView::Private
{
public:
	ToastInfo sInfo;
	ToastLayout sLayout;
	std::vector<Button*> cButtons;
	bool bHovered;
	bool bPressed;
	bool bPressOnClose;
	bool bDragging;
	bool bCloseHover;
	Point cPressScreen;
	CallbackList<int> cActionHandlers;
	CallbackList<> cClickHandlers;
	CallbackList<> cCloseHandlers;
	CallbackList<bool> cHoverHandlers;
	CallbackList<float, bool> cDragHandlers;
	int nNextHandler;
};

ToastView::ToastView( const Rect& cFrame, const String& cName, const ToastInfo& sInfo, uint32 nResizeMask )
	: View( cFrame, cName, nResizeMask, WID_WILL_DRAW | WID_FULL_UPDATE_ON_RESIZE )
{
	m = new Private;
	m->bHovered = false;
	m->bPressed = false;
	m->bPressOnClose = false;
	m->bDragging = false;
	m->bCloseHover = false;
	m->nNextHandler = 1;
	SetEraseColor( get_default_color( COL_NORMAL ) );
	SetInfo( sInfo );
}

ToastView::~ToastView()
{
	delete m;
}

void ToastView::SetInfo( const ToastInfo& sInfo )
{
	m->sInfo = sInfo;
	if( ( int )m->sInfo.cActions.size() > ToastInfo::MAX_ACTIONS )
		m->sInfo.cActions.resize( ToastInfo::MAX_ACTIONS );

	// The buttons: as many as the actions, with their labels
	const int nActions = m->sInfo.cActions.size();
	while( ( int )m->cButtons.size() > nActions )
	{
		Button* pcButton = m->cButtons.back();
		m->cButtons.pop_back();
		RemoveChild( pcButton );
		delete pcButton;
	}
	for( int i = 0; i < nActions; ++i )
	{
		if( i < ( int )m->cButtons.size() )
		{
			m->cButtons[i]->SetLabel( m->sInfo.cActions[i] );
			continue;
		}
		Button* pcButton = new Button( Rect( 0, 0, 1, 1 ), "toast_action", m->sInfo.cActions[i], NULL, CF_FOLLOW_LEFT | CF_FOLLOW_TOP );
		pcButton->on_click( [this, i]() { m->cActionHandlers( i ); } );
		m->cButtons.push_back( pcButton );
		AddChild( pcButton );
	}
	_Layout();
	Invalidate( true );
}

const ToastInfo& ToastView::GetInfo() const
{
	return m->sInfo;
}

void ToastView::SetProgress( float vProgress )
{
	const bool bHad = m->sInfo.vProgress >= 0.0f;
	m->sInfo.vProgress = vProgress;
	if( bHad != ( vProgress >= 0.0f ) )
		_Layout();
	Invalidate( true );
}

void ToastView::SetHovered( bool bHovered )
{
	if( m->bHovered == bHovered )
		return;
	m->bHovered = bHovered;
	Invalidate( true );
}

float ToastView::GetHeightFor( const ToastInfo& sInfo, float vWidth )
{
	return layout_toast( sInfo, vWidth, NULL ).vHeight;
}

HandlerId ToastView::on_action( std::function<void( int )> fnHandler )
{
	return m->cActionHandlers.Add( std::move( fnHandler ), m->nNextHandler++ );
}

HandlerId ToastView::on_clicked( std::function<void()> fnHandler )
{
	return m->cClickHandlers.Add( std::move( fnHandler ), m->nNextHandler++ );
}

HandlerId ToastView::on_close( std::function<void()> fnHandler )
{
	return m->cCloseHandlers.Add( std::move( fnHandler ), m->nNextHandler++ );
}

HandlerId ToastView::on_hover( std::function<void( bool )> fnHandler )
{
	return m->cHoverHandlers.Add( std::move( fnHandler ), m->nNextHandler++ );
}

HandlerId ToastView::on_drag( std::function<void( float, bool )> fnHandler )
{
	return m->cDragHandlers.Add( std::move( fnHandler ), m->nNextHandler++ );
}

bool ToastView::remove_handler( HandlerId nId )
{
	return m->cActionHandlers.Remove( nId ) || m->cClickHandlers.Remove( nId ) || m->cCloseHandlers.Remove( nId ) ||
	       m->cHoverHandlers.Remove( nId ) || m->cDragHandlers.Remove( nId );
}

Rect ToastView::GetCloseRect() const
{
	return m->sLayout.cClose;
}

Point ToastView::GetPreferredSize( bool bLargest ) const
{
	return Point( WIDTH, layout_toast( m->sInfo, WIDTH, const_cast<ToastView*>( this ) ).vHeight );
}

void ToastView::_Layout()
{
	const float vWidth = GetBounds().Width() + 1.0f;
	m->sLayout = layout_toast( m->sInfo, vWidth, this );
	// The buttons at the end of their row, the first (the main one) last
	const int nButtons = m->cButtons.size();
	float x = m->sLayout.cButtons.right + 1.0f;
	for( int i = nButtons - 1; i >= 0; --i )
	{
		const Point& cSize = m->sLayout.cButtonSize;
		Rect cFrame( x - cSize.x, m->sLayout.cButtons.top, x - 1.0f, m->sLayout.cButtons.top + cSize.y - 1.0f );
		m->cButtons[i]->SetFrame( cFrame );
		m->cButtons[i]->SetStyle( i == 0 ? Button::STYLE_ACCENT : Button::STYLE_NORMAL );
		x = cFrame.left - BUTTON_GAP;
	}
}

void ToastView::FrameSized( const Point& cDelta )
{
	_Layout();
	Invalidate( true );
}

void ToastView::Paint( const Rect& cUpdateRect )
{
	// Drawn in Paint( const Rect&, graphics::Graphics& )
}

void ToastView::Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics )
{
	graphics::ControlLook* pcLook = graphics::ControlLook::Get();
	const Rect cBounds = GetBounds();
	const ToastLayout& s = m->sLayout;

	// Behind the card: what a toast window's shape cuts away
	graphics::FillStyleSolid cBack( graphics::Colour( graphics::Colour::COL_NORMAL ) );
	cGraphics.SetFillStyle( cBack );
	cGraphics.FillRectangle( cBounds );
	const graphics::ControlLook::ToastKind eKind = ( graphics::ControlLook::ToastKind )m->sInfo.eKind;
	pcLook->DrawToast( cGraphics, this, cBounds, eKind, m->bHovered ? graphics::ControlLook::STATE_HOVER : 0 );
	cGraphics.SetOperator( graphics::OPERATOR_OVER );

	// The icon: the toast's own, else the look's for its kind
	graphics::Colour cText( graphics::Colour::COL_TEXT );
	if( m->sInfo.pcSVG )
		m->sInfo.pcSVG->Draw( cGraphics, s.cIcon, cText );
	else if( m->sInfo.pcBitmap )
		cGraphics.DrawBitmap( m->sInfo.pcBitmap.get(), m->sInfo.pcBitmap->GetBounds(), s.cIcon );
	else if( m->sInfo.pcImage )
	{
		const Point cSize = m->sInfo.pcImage->GetSize();
		m->sInfo.pcImage->Draw( Rect( 0.0f, 0.0f, cSize.x - 1.0f, cSize.y - 1.0f ), s.cIcon, this );
	}
	else
		pcLook->DrawToastIcon( cGraphics, this, s.cIcon, eKind, 0 );

	// The title, on one line
	graphics::GFont cTitleFont;
	title_font( cTitleFont );
	graphics::TextLayout cTitle;
	cTitle.SetFont( cTitleFont );
	cTitle.SetText( m->sInfo.cTitle );
	cTitle.SetSingleParagraphMode( true );
	cTitle.SetEllipsize( graphics::TEXTLAYOUT_ELLIPSIZE_END );
	cTitle.SetVertAlignment( graphics::TEXTLAYOUT_ALIGN_MIDDLE );
	graphics::PenStyle cTextPen( cText );
	cGraphics.SetPen( cTextPen );
	cGraphics.DrawTextLayout( s.cTitle, cTitle );

	// The time, quieter
	if( s.cTime.IsValid() )
	{
		graphics::GFont cSmall;
		small_font( cSmall );
		graphics::TextLayout cTime;
		cTime.SetFont( cSmall );
		cTime.SetText( m->sInfo.cTimestamp );
		cTime.SetAlignment( graphics::TEXTLAYOUT_ALIGN_RIGHT );
		cTime.SetVertAlignment( graphics::TEXTLAYOUT_ALIGN_MIDDLE );
		graphics::Colour cQuiet( cText.m_nRed, cText.m_nGreen, cText.m_nBlue, 0.6 );
		graphics::PenStyle cQuietPen( cQuiet );
		cGraphics.SetPen( cQuietPen );
		cGraphics.DrawTextLayout( s.cTime, cTime );
	}

	// The body, wrapped, with an ellipsis after the last line that fits
	if( s.cBody.IsValid() )
	{
		graphics::GFont cBodyFont;
		graphics::TextLayout cBody;
		cBody.SetFont( cBodyFont );
		cBody.SetText( m->sInfo.cBody );
		cBody.SetWrap( graphics::TEXTLAYOUT_WRAP_WORD_CHAR );
		cBody.SetEllipsize( graphics::TEXTLAYOUT_ELLIPSIZE_END );
		graphics::Colour cSoft( cText.m_nRed, cText.m_nGreen, cText.m_nBlue, 0.82 );
		graphics::PenStyle cSoftPen( cSoft );
		cGraphics.SetPen( cSoftPen );
		Rect cBodyRect = s.cBody;
		cBodyRect.bottom += 1.0f;	// The last line's descenders
		cGraphics.DrawTextLayout( cBodyRect, cBody );
	}

	if( s.cProgress.IsValid() )
		pcLook->DrawProgressBar( cGraphics, this, s.cProgress, std::min( 1.0f, m->sInfo.vProgress ), HORIZONTAL, 0 );

	if( s.cClose.IsValid() )
	{
		uint32 nState = 0;
		if( m->bCloseHover )
			nState |= graphics::ControlLook::STATE_HOVER;
		if( m->bPressed && m->bPressOnClose && m->bCloseHover )
			nState |= graphics::ControlLook::STATE_ACTIVE;
		pcLook->DrawFieldGlyph( cGraphics, this, s.cClose, graphics::ControlLook::FIELD_GLYPH_CLEAR, nState );
	}
}

void ToastView::MouseDown( const Point& cPosition, uint32 nButtons )
{
	if( nButtons != 1 )
	{
		View::MouseDown( cPosition, nButtons );
		return;
	}
	m->bPressed = true;
	m->bDragging = false;
	m->bPressOnClose = m->sLayout.cClose.IsValid() && m->sLayout.cClose.DoIntersect( cPosition );
	m->cPressScreen = ConvertToScreen( cPosition );
	if( m->bPressOnClose )
		Invalidate( m->sLayout.cClose, true );
}

void ToastView::MouseUp( const Point& cPosition, uint32 nButtons, Message* pcData )
{
	if( !m->bPressed )
	{
		View::MouseUp( cPosition, nButtons, pcData );
		return;
	}
	m->bPressed = false;
	if( m->bDragging )
	{
		m->bDragging = false;
		const Point cNow = ConvertToScreen( cPosition );
		m->cDragHandlers( cNow.x - m->cPressScreen.x, true );
		return;
	}
	const bool bOnClose = m->sLayout.cClose.IsValid() && m->sLayout.cClose.DoIntersect( cPosition );
	if( m->bPressOnClose )
	{
		Invalidate( m->sLayout.cClose, true );
		if( bOnClose )
			m->cCloseHandlers();
		return;
	}
	if( GetBounds().DoIntersect( cPosition ) )
		m->cClickHandlers();
}

void ToastView::MouseMove( const Point& cPosition, int nCode, uint32 nButtons, Message* pcData )
{
	if( nCode == MOUSE_ENTERED || nCode == MOUSE_EXITED )
		m->cHoverHandlers( nCode == MOUSE_ENTERED );

	const bool bCloseHover = nCode != MOUSE_EXITED && m->sLayout.cClose.IsValid() && m->sLayout.cClose.DoIntersect( cPosition );
	if( bCloseHover != m->bCloseHover )
	{
		m->bCloseHover = bCloseHover;
		Invalidate( m->sLayout.cClose, true );
	}

	if( m->bPressed && !m->bPressOnClose && ( nButtons & 1 ) )
	{
		const Point cNow = ConvertToScreen( cPosition );
		const float vDelta = cNow.x - m->cPressScreen.x;
		if( !m->bDragging && fabs( vDelta ) >= DRAG_START )
			m->bDragging = true;
		if( m->bDragging )
			m->cDragHandlers( vDelta, false );
	}
}

//----------------------------------------------------------------------------
// ToastStack
//----------------------------------------------------------------------------

namespace
{

enum
{
	TOAST_KICK = 0x7041a001,	// The state changed: sync the windows and run the handlers
	TOAST_HOVER,
	TOAST_CLICK,
	TOAST_ACTION,
	TOAST_CLOSE,
	TOAST_DRAG
};

class ToastWindow;

enum Phase { QUEUED, ENTERING, SHOWN, LEAVING };

struct Entry
{
	int nId;
	ToastInfo sInfo;
	Phase ePhase;
	float vProgress;		// 0 hidden to 1 in
	bigtime_t nRemaining;	// Its timeout, in microseconds, to start when it is in
	bool bHovered;
	bool bDragging;
	float vDragX;
	float vY;				// Where it is, sliding to cTarget.top
	bool bPlaced;
	Rect cTarget;			// Where it goes
	float vHeight;
	int nOutward;			// The way it slides away: 1 right, -1 left
	bool bChanged;			// Its info changed since the windows were synced
	bool bGone;				// Gone out: destroyed at the next Animate()
	ToastWindow* pcWindow;
	Animation cIn;			// vProgress to 1
	Animation cOut;			// vProgress to 0
	Animation cMove;		// vY to vMoveTo
	float vMoveTo;
	Animation cTimeout;		// Waits out nRemaining, paused while hovered
};

struct Event
{
	enum Type { ACTION, CLICKED, DISMISSED } eType;
	int nId;
	int nArg;
};

}	// namespace

class ToastStack::Private
{
public:
	Private() : cLock( "toast_stack" ) {}

	Locker cLock;
	bool bWindows;
	Looper* pcLooper;
	std::vector<Entry> cEntries;	// Oldest first
	std::vector<Event> cEvents;
	int nNextId;
	Corner eCorner;
	int nMaxVisible;
	Rect cScreen;
	bool bHaveScreen;
	Animator cOwnClock;		// Without windows: Advance() moves it
	Animator* pcClock;		// That, or the stack looper's
	bool bSyncPosted;
	CallbackList<int, int> cActionHandlers;
	CallbackList<int> cClickHandlers;
	CallbackList<int, ToastStack::DismissReason> cDismissHandlers;
	int nNextHandler;

	Entry* Find( int nId )
	{
		for( size_t i = 0; i < cEntries.size(); ++i )
			if( cEntries[i].nId == nId )
				return &cEntries[i];
		return NULL;
	}
	int CountActive() const
	{
		int n = 0;
		for( size_t i = 0; i < cEntries.size(); ++i )
			if( cEntries[i].ePhase == ENTERING || cEntries[i].ePhase == SHOWN )
				++n;
		return n;
	}
	Rect Screen()
	{
		if( !bHaveScreen )
		{
			if( bWindows )
			{
				Desktop cDesktop;
				IPoint cRes = cDesktop.GetResolution();
				cScreen = Rect( 0, 0, cRes.x - 1, cRes.y - 1 );
			}
			else
				cScreen = Rect( 0, 0, 1023, 767 );
			bHaveScreen = true;
		}
		return cScreen;
	}

	void Promote();
	void Reflow();
	void StartLeaving( Entry* pcEntry, ToastStack::DismissReason eReason );
	void Animate();
	void RequestSync();
	void Changed();
	void Fire();
	void SyncWindows();
	void Destroy( Entry& sEntry );
};

namespace
{

class ToastWindow : public Window
{
public:
	ToastWindow( Looper* pcTarget, int nId, const ToastInfo& sInfo, const Rect& cFrame )
		: Window( cFrame, "toast", "toast", WND_NO_BORDER | WND_FRONTMOST | WND_NO_FOCUS )
	{
		m_pcTarget = pcTarget;
		m_nId = nId;
		m_vAlpha = -1.0f;
		m_pcView = new ToastView( GetBounds(), "toast_view", sInfo, CF_FOLLOW_ALL );
		AddChild( m_pcView );
		m_pcView->on_hover( [this]( bool bInside ) { _Post( TOAST_HOVER, "inside", bInside ); } );
		m_pcView->on_clicked( [this]() { _Post( TOAST_CLICK ); } );
		m_pcView->on_close( [this]() { _Post( TOAST_CLOSE ); } );
		m_pcView->on_action( [this]( int nAction ) {
			Message cMsg( TOAST_ACTION );
			cMsg.AddInt32( "id", m_nId );
			cMsg.AddInt32( "action", nAction );
			m_pcTarget->PostMessage( &cMsg );
		} );
		m_pcView->on_drag( [this]( float vDelta, bool bReleased ) {
			Message cMsg( TOAST_DRAG );
			cMsg.AddInt32( "id", m_nId );
			cMsg.AddFloat( "dx", vDelta );
			cMsg.AddBool( "released", bReleased );
			m_pcTarget->PostMessage( &cMsg );
		} );
	}

	ToastView* GetView() { return m_pcView; }

	/** The window cut to the card, see-through by vAlpha (with the
	 *  appserver's compositing) */
	void UpdateShape( float vAlpha )
	{
		const Rect cBounds = GetBounds();
		const int nW = int( cBounds.Width() + 1.0f );
		const int nH = int( cBounds.Height() + 1.0f );
		vAlpha = floor( vAlpha * 32.0f + 0.5f ) / 32.0f;	// Fewer masks while fading
		if( nW == m_nShapeW && nH == m_nShapeH && vAlpha == m_vAlpha )
			return;
		m_nShapeW = nW;
		m_nShapeH = nH;
		m_vAlpha = vAlpha;
		graphics::GraphicsImage cMask( IPoint( nW, nH ) );
		Rect cRect( 0, 0, nW - 1, nH - 1 );
		cMask.SetOperator( graphics::OPERATOR_CLEAR );
		cMask.FillRectangle( cRect );
		cMask.SetOperator( graphics::OPERATOR_OVER );
		graphics::Shape cShape;
		graphics::ControlLook::Get()->ToastPath( cShape, m_pcView, cRect );
		graphics::Colour cSolid( 0.0, 0.0, 0.0, std::max( 0.02f, vAlpha ) );
		graphics::FillStyleSolid cFill( cSolid );
		cMask.SetFillStyle( cFill );
		cMask.FillShape( cShape );
		cMask.SetOperator( graphics::OPERATOR_SOURCE );	// The hairline at the same alpha, not doubled
		graphics::PenStyle cPen( cSolid, 1.0 );
		cMask.SetPen( cPen );
		cMask.DrawShape( cShape );
		SetShapeMask( cMask.GetImage() );
	}

private:
	void _Post( uint32 nCode, const char* pzBool = NULL, bool bValue = false )
	{
		Message cMsg( nCode );
		cMsg.AddInt32( "id", m_nId );
		if( pzBool != NULL )
			cMsg.AddBool( pzBool, bValue );
		m_pcTarget->PostMessage( &cMsg );
	}

	Looper* m_pcTarget;
	ToastView* m_pcView;
	int m_nId;
	int m_nShapeW = -1, m_nShapeH = -1;
	float m_vAlpha;
};

class StackLooper : public Looper
{
public:
	StackLooper( ToastStack* pcStack ) : Looper( "toast_stack" ), m_pcStack( pcStack ) {}

	void HandleMessage( Message* pcMsg )
	{
		int32 nId = 0;
		pcMsg->FindInt32( "id", &nId );
		switch( pcMsg->GetCode() )
		{
			case TOAST_KICK:
				m_pcStack->Advance( get_system_time() );
				break;
			case TOAST_HOVER:
			{
				bool bInside = false;
				pcMsg->FindBool( "inside", &bInside );
				m_pcStack->PointerOver( nId, bInside );
				break;
			}
			case TOAST_CLICK:
				m_pcStack->Clicked( nId );
				break;
			case TOAST_CLOSE:
				m_pcStack->CloseClicked( nId );
				break;
			case TOAST_ACTION:
			{
				int32 nAction = 0;
				pcMsg->FindInt32( "action", &nAction );
				m_pcStack->ActionClicked( nId, nAction );
				break;
			}
			case TOAST_DRAG:
			{
				float vDelta = 0.0f;
				bool bReleased = false;
				pcMsg->FindFloat( "dx", &vDelta );
				pcMsg->FindBool( "released", &bReleased );
				m_pcStack->Dragged( nId, vDelta, bReleased );
				break;
			}
			default:
				Looper::HandleMessage( pcMsg );
				break;
		}
	}

private:
	ToastStack* m_pcStack;
};

float ease_out( float v )
{
	v = std::max( 0.0f, std::min( 1.0f, v ) );
	return 1.0f - ( 1.0f - v ) * ( 1.0f - v ) * ( 1.0f - v );
}

// How far a toast slides as it comes in or goes
const float SLIDE = 60.0f;

// The frame of a toast now: where it goes, slid out while it comes in or
// goes (only faded with motion reduced), and moved by a drag
Rect entry_frame( const Entry& s )
{
	const float vDistance = get_motion() == motion::full ? SLIDE : 0.0f;
	const float vSlide = ( 1.0f - ease_out( s.vProgress ) ) * vDistance * s.nOutward;
	const float x = s.cTarget.left + vSlide + s.vDragX;
	return Rect( x, s.vY, x + s.cTarget.Width(), s.vY + s.cTarget.Height() );
}

}	// namespace

std::vector<Rect> ToastStack::Place( const Rect& cScreen, Corner eCorner, const std::vector<Point>& cSizes, float vMargin, float vSpacing )
{
	std::vector<Rect> cFrames( cSizes.size() );
	const bool bRight = eCorner == TOP_RIGHT || eCorner == BOTTOM_RIGHT;
	const bool bTop = eCorner == TOP_RIGHT || eCorner == TOP_LEFT;
	float y = bTop ? cScreen.top + vMargin : cScreen.bottom - vMargin;
	// The newest (the last) nearest the corner
	for( int i = int( cSizes.size() ) - 1; i >= 0; --i )
	{
		const Point& cSize = cSizes[i];
		const float vLeft = bRight ? cScreen.right - vMargin - cSize.x + 1.0f : cScreen.left + vMargin;
		if( bTop )
		{
			cFrames[i] = Rect( vLeft, y, vLeft + cSize.x - 1.0f, y + cSize.y - 1.0f );
			y += cSize.y + vSpacing;
		}
		else
		{
			cFrames[i] = Rect( vLeft, y - cSize.y + 1.0f, vLeft + cSize.x - 1.0f, y );
			y -= cSize.y + vSpacing;
		}
	}
	return cFrames;
}

void ToastStack::Private::Promote()
{
	// The oldest queued toasts come up while there is room
	int nActive = CountActive();
	for( size_t i = 0; i < cEntries.size() && nActive < nMaxVisible; ++i )
	{
		Entry& s = cEntries[i];
		if( s.ePhase != QUEUED )
			continue;
		s.ePhase = ENTERING;
		s.vProgress = 0.0f;
		s.nRemaining = bigtime_t( s.sInfo.nTimeout ) * 1000;
		s.bPlaced = false;
		++nActive;
	}
}

void ToastStack::Private::Reflow()
{
	// The toasts that are up, stacked from the corner; going ones stay put
	std::vector<Point> cSizes;
	std::vector<Entry*> cPlaced;
	for( size_t i = 0; i < cEntries.size(); ++i )
	{
		Entry& s = cEntries[i];
		if( s.ePhase != ENTERING && s.ePhase != SHOWN )
			continue;
		cSizes.push_back( Point( ToastView::WIDTH, s.vHeight ) );
		cPlaced.push_back( &s );
	}
	std::vector<Rect> cFrames = ToastStack::Place( Screen(), eCorner, cSizes );
	const int nOutward = ( eCorner == TOP_RIGHT || eCorner == BOTTOM_RIGHT ) ? 1 : -1;
	for( size_t i = 0; i < cPlaced.size(); ++i )
	{
		Entry& s = *cPlaced[i];
		s.cTarget = cFrames[i];
		if( !s.bPlaced )
		{
			// It comes in where it goes, sliding sideways only
			s.vY = s.cTarget.top;
			s.nOutward = nOutward;
			s.bPlaced = true;
		}
	}
}

void ToastStack::Private::StartLeaving( Entry* pcEntry, ToastStack::DismissReason eReason )
{
	if( pcEntry->ePhase == LEAVING )
		return;
	Event sEvent = { Event::DISMISSED, pcEntry->nId, int( eReason ) };
	if( pcEntry->ePhase == QUEUED )
	{
		// Never shown: just gone
		const int nId = pcEntry->nId;
		for( size_t i = 0; i < cEntries.size(); ++i )
		{
			if( cEntries[i].nId == nId )
			{
				Destroy( cEntries[i] );
				cEntries.erase( cEntries.begin() + i );
				break;
			}
		}
	}
	else
	{
		pcEntry->ePhase = LEAVING;
		pcEntry->cIn.cancel();
		pcEntry->cTimeout.cancel();
		if( pcEntry->vDragX != 0.0f )
			pcEntry->nOutward = pcEntry->vDragX > 0.0f ? 1 : -1;	// On the way it was dragged
		pcEntry->bDragging = false;
	}
	cEvents.push_back( sEvent );
	Promote();
	Reflow();
}

// Starts what each toast needs to move: in, out, to its place, and its
// timeout.  On the stack's looper (or the caller's thread without
// windows), with cLock held.  An animation's then() may run in here (with
// motion off it ends as it is made), so this goes round until nothing more
// changes
void ToastStack::Private::Animate()
{
	const int nSlide = int( ToastStack::ANIMATION_TIME / 1000 );
	for( int nRound = 0; nRound < 8; ++nRound )
	{
		bool bAgain = false;
		for( size_t i = 0; i < cEntries.size(); ++i )
		{
			Entry& s = cEntries[i];
			const int nId = s.nId;
			switch( s.ePhase )
			{
				case ENTERING:
					if( !s.cIn.is_running() && s.vProgress < 1.0f )
					{
						s.cIn = animate( s.vProgress, 1.0f, [this, nId]( float v ) {
							AutoLocker cGuard( &cLock );
							Entry* pcEntry = Find( nId );
							if( pcEntry != NULL )
								pcEntry->vProgress = v;
							RequestSync();
						} ).on( pcClock ).kind( ANIM_FADE ).ease( ease::linear ).over( int( nSlide * ( 1.0f - s.vProgress ) + 0.5f ) ).then( [this, nId]() {
							AutoLocker cGuard( &cLock );
							Entry* pcEntry = Find( nId );
							if( pcEntry != NULL && pcEntry->ePhase == ENTERING )
								pcEntry->ePhase = SHOWN;
							RequestSync();
						} );
						// With motion off it is in already: its timeout next
						bAgain = bAgain || !s.cIn.is_running();
					}
					break;
				case SHOWN:
					if( s.sInfo.nTimeout > 0 && !s.cTimeout.is_running() )
					{
						// The timeout counts whatever the motion setting
						s.cTimeout = animate( 0.0f, 1.0f, std::function<void( float )>() ).on( pcClock ).force()
							.over( int( std::max( bigtime_t( 0 ), s.nRemaining ) / 1000 ) ).ease( ease::linear ).then( [this, nId]() {
							AutoLocker cGuard( &cLock );
							Entry* pcEntry = Find( nId );
							if( pcEntry != NULL && pcEntry->ePhase == SHOWN )
							{
								StartLeaving( pcEntry, ToastStack::TIMEOUT );
								RequestSync();
							}
						} );
					}
					if( s.cTimeout.is_running() )
					{
						if( s.bHovered || s.bDragging )
							s.cTimeout.pause();
						else
							s.cTimeout.resume();
					}
					break;
				case LEAVING:
					if( !s.cOut.is_running() && !s.bGone )
					{
						s.cOut = animate( s.vProgress, 0.0f, [this, nId]( float v ) {
							AutoLocker cGuard( &cLock );
							Entry* pcEntry = Find( nId );
							if( pcEntry != NULL )
								pcEntry->vProgress = v;
							RequestSync();
						} ).on( pcClock ).kind( ANIM_FADE ).ease( ease::linear ).over( int( nSlide * s.vProgress + 0.5f ) ).then( [this, nId]() {
							AutoLocker cGuard( &cLock );
							Entry* pcEntry = Find( nId );
							if( pcEntry != NULL )
								pcEntry->bGone = true;
							RequestSync();
						} );
					}
					break;
				default:
					break;
			}
			// To its place, when others came or went
			Entry& e = cEntries[i];
			if( e.ePhase != QUEUED && e.vY != e.cTarget.top && ( !e.cMove.is_running() || e.vMoveTo != e.cTarget.top ) )
			{
				e.cMove.cancel();
				e.vMoveTo = e.cTarget.top;
				e.cMove = animate( e.vY, e.cTarget.top, [this, nId]( float v ) {
					AutoLocker cGuard( &cLock );
					Entry* pcEntry = Find( nId );
					if( pcEntry != NULL )
						pcEntry->vY = v;
					RequestSync();
				} ).on( pcClock ).kind( ANIM_MOVE ).over( nSlide );
			}
		}
		// The ones gone out
		for( size_t i = 0; i < cEntries.size(); )
		{
			if( cEntries[i].bGone )
			{
				Destroy( cEntries[i] );
				cEntries.erase( cEntries.begin() + i );
				bAgain = true;
				continue;
			}
			++i;
		}
		if( !bAgain )
			break;
	}
}

// After a frame of an animation: the windows follow, once per batch
void ToastStack::Private::RequestSync()
{
	if( !bWindows || bSyncPosted )
		return;
	bSyncPosted = true;
	pcLooper->Post( [this]() {
		bSyncPosted = false;
		Changed();
	} );
}

void ToastStack::Private::Destroy( Entry& sEntry )
{
	sEntry.cIn.cancel();
	sEntry.cOut.cancel();
	sEntry.cMove.cancel();
	sEntry.cTimeout.cancel();
	if( sEntry.pcWindow != NULL )
	{
		sEntry.pcWindow->PostMessage( M_QUIT );
		sEntry.pcWindow = NULL;
	}
}

void ToastStack::Private::SyncWindows()
{
	if( !bWindows )
		return;
	for( size_t i = 0; i < cEntries.size(); ++i )
	{
		Entry& s = cEntries[i];
		if( s.ePhase == QUEUED )
			continue;
		const Rect cFrame = entry_frame( s );
		if( s.pcWindow == NULL )
		{
			s.pcWindow = new ToastWindow( pcLooper, s.nId, s.sInfo, cFrame );
			s.pcWindow->Lock();
			s.pcWindow->UpdateShape( s.vProgress );
			s.pcWindow->Unlock();
			s.pcWindow->Start();
			s.pcWindow->Show();
			s.bChanged = false;
			continue;
		}
		if( s.pcWindow->Lock() != 0 )
			continue;
		if( s.bChanged )
		{
			s.pcWindow->GetView()->SetInfo( s.sInfo );
			s.bChanged = false;
		}
		s.pcWindow->GetView()->SetHovered( s.bHovered );
		const Rect cNow = s.pcWindow->GetFrame();
		if( cNow.Height() != cFrame.Height() || cNow.Width() != cFrame.Width() )
			s.pcWindow->ResizeTo( cFrame.Width(), cFrame.Height() );
		if( cNow.left != cFrame.left || cNow.top != cFrame.top )
			s.pcWindow->MoveTo( cFrame.LeftTop() );
		s.pcWindow->UpdateShape( ease_out( s.vProgress ) );
		s.pcWindow->Unlock();
	}
}

void ToastStack::Private::Fire()
{
	std::vector<Event> cFire;
	cLock.Lock();
	cFire.swap( cEvents );
	cLock.Unlock();
	for( size_t i = 0; i < cFire.size(); ++i )
	{
		const Event& s = cFire[i];
		switch( s.eType )
		{
			case Event::ACTION:
				cActionHandlers( s.nId, s.nArg );
				break;
			case Event::CLICKED:
				cClickHandlers( s.nId );
				break;
			case Event::DISMISSED:
				cDismissHandlers( s.nId, ToastStack::DismissReason( s.nArg ) );
				break;
		}
	}
}

// After a change, from any thread: without windows, run the handlers now;
// with them, have the stack's looper sync the windows and run them
void ToastStack::Private::Changed()
{
	if( !bWindows )
	{
		cLock.Lock();
		Animate();
		cLock.Unlock();
		Fire();
		return;
	}
	if( get_thread_id( NULL ) == pcLooper->GetThread() )
	{
		cLock.Lock();
		Animate();
		SyncWindows();
		cLock.Unlock();
		Fire();
	}
	else
		pcLooper->PostMessage( TOAST_KICK );
}

ToastStack::ToastStack( bool bWindows )
{
	m = new Private;
	m->bWindows = bWindows;
	m->pcLooper = NULL;
	m->nNextId = 1;
	m->eCorner = TOP_RIGHT;
	m->nMaxVisible = 4;
	m->bHaveScreen = false;
	m->pcClock = &m->cOwnClock;
	m->bSyncPosted = false;
	m->nNextHandler = 1;
	if( bWindows )
	{
		m->pcLooper = new StackLooper( this );
		m->pcClock = Animator::ForLooper( m->pcLooper );
		m->pcLooper->Run();
	}
}

ToastStack::~ToastStack()
{
	if( m->pcLooper != NULL )
	{
		m->pcLooper->Lock();
		m->cLock.Lock();
		for( size_t i = 0; i < m->cEntries.size(); ++i )
			m->Destroy( m->cEntries[i] );
		m->cEntries.clear();
		m->cLock.Unlock();
		m->pcLooper->Unlock();
		m->pcLooper->Terminate();
	}
	delete m;
}

ToastStack* ToastStack::Get()
{
	static Locker s_cLock( "toast_stack_get" );
	static ToastStack* s_pcStack = NULL;
	AutoLocker cLock( &s_cLock );
	if( s_pcStack == NULL )
		s_pcStack = new ToastStack( true );
	return s_pcStack;
}

int ToastStack::Show( const ToastInfo& sInfo )
{
	m->cLock.Lock();
	Entry s;
	s.nId = m->nNextId++;
	s.sInfo = sInfo;
	if( ( int )s.sInfo.cActions.size() > ToastInfo::MAX_ACTIONS )
		s.sInfo.cActions.resize( ToastInfo::MAX_ACTIONS );
	s.ePhase = QUEUED;
	s.vProgress = 0.0f;
	s.nRemaining = bigtime_t( sInfo.nTimeout ) * 1000;
	s.bHovered = false;
	s.bDragging = false;
	s.vDragX = 0.0f;
	s.vY = 0.0f;
	s.bPlaced = false;
	s.vHeight = ToastView::GetHeightFor( s.sInfo );
	s.nOutward = 1;
	s.bChanged = false;
	s.bGone = false;
	s.vMoveTo = 0.0f;
	s.pcWindow = NULL;
	m->cEntries.push_back( s );
	m->Promote();
	m->Reflow();
	const int nId = s.nId;
	m->cLock.Unlock();
	m->Changed();
	return nId;
}

bool ToastStack::Update( int nId, const ToastInfo& sInfo )
{
	m->cLock.Lock();
	Entry* pcEntry = m->Find( nId );
	if( pcEntry == NULL || pcEntry->ePhase == LEAVING )
	{
		m->cLock.Unlock();
		return false;
	}
	pcEntry->sInfo = sInfo;
	if( ( int )pcEntry->sInfo.cActions.size() > ToastInfo::MAX_ACTIONS )
		pcEntry->sInfo.cActions.resize( ToastInfo::MAX_ACTIONS );
	pcEntry->nRemaining = bigtime_t( sInfo.nTimeout ) * 1000;
	pcEntry->cTimeout.cancel();	// The time again, from now
	pcEntry->vHeight = ToastView::GetHeightFor( pcEntry->sInfo );
	pcEntry->bChanged = true;
	m->Reflow();
	m->cLock.Unlock();
	m->Changed();
	return true;
}

bool ToastStack::SetProgress( int nId, float vProgress )
{
	m->cLock.Lock();
	Entry* pcEntry = m->Find( nId );
	if( pcEntry == NULL || pcEntry->ePhase == LEAVING )
	{
		m->cLock.Unlock();
		return false;
	}
	const bool bResize = ( pcEntry->sInfo.vProgress >= 0.0f ) != ( vProgress >= 0.0f );
	pcEntry->sInfo.vProgress = vProgress;
	pcEntry->bChanged = true;
	if( bResize )
	{
		pcEntry->vHeight = ToastView::GetHeightFor( pcEntry->sInfo );
		m->Reflow();
	}
	m->cLock.Unlock();
	m->Changed();
	return true;
}

bool ToastStack::Dismiss( int nId )
{
	m->cLock.Lock();
	Entry* pcEntry = m->Find( nId );
	if( pcEntry == NULL || pcEntry->ePhase == LEAVING )
	{
		m->cLock.Unlock();
		return false;
	}
	m->StartLeaving( pcEntry, PROGRAM );
	m->cLock.Unlock();
	m->Changed();
	return true;
}

void ToastStack::DismissAll()
{
	m->cLock.Lock();
	// The queue first, so none of it comes up as the others go
	for( size_t i = 0; i < m->cEntries.size(); )
	{
		if( m->cEntries[i].ePhase == QUEUED )
		{
			m->cEvents.push_back( Event{ Event::DISMISSED, m->cEntries[i].nId, int( PROGRAM ) } );
			m->cEntries.erase( m->cEntries.begin() + i );
		}
		else
			++i;
	}
	for( size_t i = 0; i < m->cEntries.size(); ++i )
		m->StartLeaving( &m->cEntries[i], PROGRAM );
	m->cLock.Unlock();
	m->Changed();
}

bool ToastStack::IsShown( int nId ) const
{
	AutoLocker cLock( &m->cLock );
	Entry* pcEntry = m->Find( nId );
	return pcEntry != NULL && ( pcEntry->ePhase == ENTERING || pcEntry->ePhase == SHOWN );
}

bool ToastStack::IsQueued( int nId ) const
{
	AutoLocker cLock( &m->cLock );
	Entry* pcEntry = m->Find( nId );
	return pcEntry != NULL && pcEntry->ePhase == QUEUED;
}

int ToastStack::GetShownCount() const
{
	AutoLocker cLock( &m->cLock );
	return m->CountActive();
}

int ToastStack::GetQueuedCount() const
{
	AutoLocker cLock( &m->cLock );
	int n = 0;
	for( size_t i = 0; i < m->cEntries.size(); ++i )
		if( m->cEntries[i].ePhase == QUEUED )
			++n;
	return n;
}

void ToastStack::SetCorner( Corner eCorner )
{
	m->cLock.Lock();
	m->eCorner = eCorner;
	// Every toast moves to the new corner at once
	for( size_t i = 0; i < m->cEntries.size(); ++i )
		m->cEntries[i].bPlaced = false;
	m->Reflow();
	m->cLock.Unlock();
	m->Changed();
}

ToastStack::Corner ToastStack::GetCorner() const
{
	return m->eCorner;
}

void ToastStack::SetMaxVisible( int nCount )
{
	m->cLock.Lock();
	m->nMaxVisible = std::max( 1, nCount );
	m->Promote();
	m->Reflow();
	m->cLock.Unlock();
	m->Changed();
}

int ToastStack::GetMaxVisible() const
{
	return m->nMaxVisible;
}

void ToastStack::SetScreen( const Rect& cScreen )
{
	m->cLock.Lock();
	m->cScreen = cScreen;
	m->bHaveScreen = true;
	m->Reflow();
	m->cLock.Unlock();
	m->Changed();
}

HandlerId ToastStack::on_action( std::function<void( int, int )> fnHandler )
{
	return m->cActionHandlers.Add( std::move( fnHandler ), m->nNextHandler++ );
}

HandlerId ToastStack::on_clicked( std::function<void( int )> fnHandler )
{
	return m->cClickHandlers.Add( std::move( fnHandler ), m->nNextHandler++ );
}

HandlerId ToastStack::on_dismissed( std::function<void( int, DismissReason )> fnHandler )
{
	return m->cDismissHandlers.Add( std::move( fnHandler ), m->nNextHandler++ );
}

bool ToastStack::remove_handler( HandlerId nId )
{
	return m->cActionHandlers.Remove( nId ) || m->cClickHandlers.Remove( nId ) || m->cDismissHandlers.Remove( nId );
}

void ToastStack::Advance( bigtime_t nNow )
{
	if( !m->bWindows )
	{
		m->cLock.Lock();
		m->cOwnClock.Advance( nNow );
		m->cLock.Unlock();
	}
	m->Changed();
}

void ToastStack::PointerOver( int nId, bool bInside )
{
	m->cLock.Lock();
	Entry* pcEntry = m->Find( nId );
	if( pcEntry != NULL )
		pcEntry->bHovered = bInside;
	m->cLock.Unlock();
	m->Changed();
}

void ToastStack::Clicked( int nId )
{
	m->cLock.Lock();
	Entry* pcEntry = m->Find( nId );
	if( pcEntry != NULL && pcEntry->ePhase != LEAVING && pcEntry->ePhase != QUEUED )
	{
		m->cEvents.push_back( Event{ Event::CLICKED, nId, 0 } );
		m->StartLeaving( pcEntry, USER );
	}
	m->cLock.Unlock();
	m->Changed();
}

void ToastStack::ActionClicked( int nId, int nAction )
{
	m->cLock.Lock();
	Entry* pcEntry = m->Find( nId );
	if( pcEntry != NULL && pcEntry->ePhase != LEAVING && pcEntry->ePhase != QUEUED &&
	    nAction >= 0 && nAction < ( int )pcEntry->sInfo.cActions.size() )
	{
		m->cEvents.push_back( Event{ Event::ACTION, nId, nAction } );
		m->StartLeaving( pcEntry, USER );
	}
	m->cLock.Unlock();
	m->Changed();
}

void ToastStack::CloseClicked( int nId )
{
	m->cLock.Lock();
	Entry* pcEntry = m->Find( nId );
	if( pcEntry != NULL && pcEntry->ePhase != LEAVING && pcEntry->ePhase != QUEUED )
		m->StartLeaving( pcEntry, USER );
	m->cLock.Unlock();
	m->Changed();
}

void ToastStack::Dragged( int nId, float vDeltaX, bool bReleased )
{
	m->cLock.Lock();
	Entry* pcEntry = m->Find( nId );
	if( pcEntry != NULL && pcEntry->ePhase != LEAVING && pcEntry->ePhase != QUEUED )
	{
		pcEntry->vDragX = vDeltaX;
		pcEntry->bDragging = !bReleased;
		if( bReleased )
		{
			if( fabs( vDeltaX ) >= DRAG_DISMISS )
				m->StartLeaving( pcEntry, USER );
			else
				pcEntry->vDragX = 0.0f;	// Back to its place
		}
	}
	m->cLock.Unlock();
	m->Changed();
}

Rect ToastStack::GetFrame( int nId ) const
{
	AutoLocker cLock( &m->cLock );
	Entry* pcEntry = m->Find( nId );
	if( pcEntry == NULL || pcEntry->ePhase == QUEUED )
		return Rect();
	return entry_frame( *pcEntry );
}

float ToastStack::GetOpacity( int nId ) const
{
	AutoLocker cLock( &m->cLock );
	Entry* pcEntry = m->Find( nId );
	if( pcEntry == NULL || pcEntry->ePhase == QUEUED )
		return 0.0f;
	return ease_out( pcEntry->vProgress );
}
