/*  libos - the on-screen display: OSDView and OSD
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

#include <gui/osd.h>
#include <gui/window.h>
#include <gui/animate.h>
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

const float OSDView::WIDTH = 220.0f;
const bigtime_t OSD::FADE_IN_TIME = 120000;
const bigtime_t OSD::FADE_OUT_TIME = 300000;

static const float OSD_ICON = 64.0f;
static const float OSD_GAP = 12.0f;
static const float OSD_LEVEL_HEIGHT = 8.0f;
static const int OSD_MAX_SEGMENTS = 50;
static const int OSD_DEFAULT_TIMEOUT = 1500;

static OSDInfo clamp_info( const OSDInfo& sInfo )
{
	OSDInfo s = sInfo;
	if( s.vLevel >= 0.0f )
		s.vLevel = std::min( 1.0f, s.vLevel );
	else
		s.vLevel = -1.0f;
	s.nSegments = std::max( 0, std::min( OSD_MAX_SEGMENTS, s.nSegments ) );
	s.nTimeout = std::max( 0, s.nTimeout );
	return s;
}

static void osd_title_font( graphics::GFont& cFont )
{
	cFont.SetWeight( graphics::FONT_WEIGHT_SEMIBOLD );
}

static float osd_line( const graphics::GFont& cFont )
{
	return ceil( graphics::MeasureText( "Ag", cFont, false ).y );
}

// The pieces of the card: the icon, the title and the level (or text)
struct OSDLayout
{
	Rect cIcon, cTitle, cLevel, cText;
	Point cSize;
};

static OSDLayout layout_osd( const OSDInfo& sInfo, View* pcView )
{
	const Rect cInsets = graphics::ControlLook::Get()->GetOSDInsets( pcView );
	OSDLayout s;
	const float vWidth = OSDView::WIDTH;
	const float vLeft = cInsets.left;
	const float vRight = vWidth - 1.0f - cInsets.right;
	float y = cInsets.top;
	const bool bIcon = sInfo.pcSVG || sInfo.pcBitmap || sInfo.pcImage;
	if( bIcon )
	{
		const float x = floor( ( vWidth - OSD_ICON ) / 2.0f );
		s.cIcon = Rect( x, y, x + OSD_ICON - 1.0f, y + OSD_ICON - 1.0f );
		y += OSD_ICON;
	}
	else
		s.cIcon = Rect();
	if( !sInfo.cTitle.empty() )
	{
		graphics::GFont cFont;
		osd_title_font( cFont );
		if( bIcon )
			y += OSD_GAP - 2.0f;
		const float h = osd_line( cFont );
		s.cTitle = Rect( vLeft, y, vRight, y + h - 1.0f );
		y += h;
	}
	else
		s.cTitle = Rect();
	s.cLevel = Rect();
	s.cText = Rect();
	if( sInfo.vLevel >= 0.0f )
	{
		if( y > cInsets.top )
			y += OSD_GAP;
		s.cLevel = Rect( vLeft, y, vRight, y + OSD_LEVEL_HEIGHT - 1.0f );
		y += OSD_LEVEL_HEIGHT;
	}
	else if( !sInfo.cText.empty() )
	{
		graphics::GFont cFont;
		if( y > cInsets.top )
			y += OSD_GAP - 4.0f;
		const float h = ceil( graphics::MeasureText( sInfo.cText, cFont, false, vRight - vLeft + 1.0f ).y );
		s.cText = Rect( vLeft, y, vRight, y + h - 1.0f );
		y += h;
	}
	s.cSize = Point( vWidth, ceil( y + cInsets.bottom ) );
	return s;
}

//----------------------------------------------------------------------------
// OSDView
//----------------------------------------------------------------------------

class OSDView::Private
{
public:
	OSDInfo sInfo;
	OSDLayout sLayout;
};

OSDView::OSDView( const Rect& cFrame, const String& cName, const OSDInfo& sInfo, uint32 nResizeMask )
	: View( cFrame, cName, nResizeMask, WID_WILL_DRAW | WID_FULL_UPDATE_ON_RESIZE )
{
	m = new Private;
	SetEraseColor( get_default_color( COL_NORMAL ) );
	SetInfo( sInfo );
}

OSDView::~OSDView()
{
	delete m;
}

void OSDView::SetInfo( const OSDInfo& sInfo )
{
	m->sInfo = clamp_info( sInfo );
	m->sLayout = layout_osd( m->sInfo, this );
	Invalidate( true );
}

const OSDInfo& OSDView::GetInfo() const
{
	return m->sInfo;
}

Point OSDView::GetSizeFor( const OSDInfo& sInfo )
{
	return layout_osd( clamp_info( sInfo ), NULL ).cSize;
}

Point OSDView::GetPreferredSize( bool bLargest ) const
{
	return m->sLayout.cSize;
}

void OSDView::Paint( const Rect& cUpdateRect )
{
	// Drawn in Paint( const Rect&, graphics::Graphics& )
}

void OSDView::Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics )
{
	graphics::ControlLook* pcLook = graphics::ControlLook::Get();
	const OSDLayout& s = m->sLayout;
	// The card, centred in the view when it is larger
	const Rect cBounds = GetBounds();
	graphics::FillStyleSolid cBack( graphics::Colour( graphics::Colour::COL_NORMAL ) );
	cGraphics.SetFillStyle( cBack );
	cGraphics.FillRectangle( cBounds );
	pcLook->DrawOSD( cGraphics, this, cBounds, 0 );
	cGraphics.SetOperator( graphics::OPERATOR_OVER );

	graphics::Colour cText( graphics::Colour::COL_TEXT );
	if( s.cIcon.IsValid() )
	{
		if( m->sInfo.pcSVG )
			m->sInfo.pcSVG->Draw( cGraphics, s.cIcon, cText );
		else if( m->sInfo.pcBitmap )
			cGraphics.DrawBitmap( m->sInfo.pcBitmap.get(), m->sInfo.pcBitmap->GetBounds(), s.cIcon );
		else if( m->sInfo.pcImage )
		{
			const Point cSize = m->sInfo.pcImage->GetSize();
			m->sInfo.pcImage->Draw( Rect( 0.0f, 0.0f, cSize.x - 1.0f, cSize.y - 1.0f ), s.cIcon, this );
		}
	}
	graphics::PenStyle cPen( cText );
	if( s.cTitle.IsValid() )
	{
		graphics::GFont cFont;
		osd_title_font( cFont );
		graphics::TextLayout cLayout;
		cLayout.SetFont( cFont );
		cLayout.SetText( m->sInfo.cTitle );
		cLayout.SetSingleParagraphMode( true );
		cLayout.SetEllipsize( graphics::TEXTLAYOUT_ELLIPSIZE_END );
		cLayout.SetAlignment( graphics::TEXTLAYOUT_ALIGN_CENTER );
		cGraphics.SetPen( cPen );
		cGraphics.DrawTextLayout( s.cTitle, cLayout );
	}
	if( s.cLevel.IsValid() )
		pcLook->DrawOSDLevel( cGraphics, this, s.cLevel, m->sInfo.vLevel, m->sInfo.nSegments, 0 );
	else if( s.cText.IsValid() )
	{
		graphics::GFont cFont;
		graphics::TextLayout cLayout;
		cLayout.SetFont( cFont );
		cLayout.SetText( m->sInfo.cText );
		cLayout.SetWrap( graphics::TEXTLAYOUT_WRAP_WORD_CHAR );
		cLayout.SetAlignment( graphics::TEXTLAYOUT_ALIGN_CENTER );
		cGraphics.SetPen( cPen );
		Rect cRect = s.cText;
		cRect.bottom += 1.0f;
		cGraphics.DrawTextLayout( cRect, cLayout );
	}
}

//----------------------------------------------------------------------------
// OSD
//----------------------------------------------------------------------------

namespace
{

enum { OSD_KICK = 0x70415d01 };

enum OSDPhase { OSD_HIDDEN, OSD_IN, OSD_SHOWN, OSD_OUT };

class OSDWindow : public Window
{
public:
	OSDWindow( const Rect& cFrame, const OSDInfo& sInfo )
		: Window( cFrame, "osd", "osd", WND_NO_BORDER | WND_FRONTMOST | WND_NO_FOCUS )
	{
		m_pcView = new OSDView( GetBounds(), "osd_view", sInfo, CF_FOLLOW_ALL );
		AddChild( m_pcView );
	}
	OSDView* GetView() { return m_pcView; }

	void UpdateShape( float vAlpha )
	{
		const Rect cBounds = GetBounds();
		const int nW = int( cBounds.Width() + 1.0f );
		const int nH = int( cBounds.Height() + 1.0f );
		vAlpha = floor( vAlpha * 32.0f + 0.5f ) / 32.0f;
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
		graphics::ControlLook::Get()->OSDPath( cShape, m_pcView, cRect );
		graphics::Colour cSolid( 0.0, 0.0, 0.0, std::max( 0.02f, vAlpha ) );
		graphics::FillStyleSolid cFill( cSolid );
		cMask.SetFillStyle( cFill );
		cMask.FillShape( cShape );
		cMask.SetOperator( graphics::OPERATOR_SOURCE );
		graphics::PenStyle cPen( cSolid, 1.0 );
		cMask.SetPen( cPen );
		cMask.DrawShape( cShape );
		SetShapeMask( cMask.GetImage() );
	}

private:
	OSDView* m_pcView;
	int m_nShapeW = -1, m_nShapeH = -1;
	float m_vAlpha = -1.0f;
};

float osd_ease( float v )
{
	v = std::max( 0.0f, std::min( 1.0f, v ) );
	return 1.0f - ( 1.0f - v ) * ( 1.0f - v );
}

}	// namespace

class OSD::Private
{
public:
	Private() : cLock( "osd" ) {}

	Locker cLock;
	bool bWindows;
	Looper* pcLooper;
	OSDWindow* pcWindow;
	OSDInfo sInfo;
	bool bInfoChanged;
	OSDPhase ePhase;
	float vProgress;
	bigtime_t nRemaining;
	int nCurrentId;
	int nNextId;
	int nDefaultTimeout;
	Point cPosition;
	Rect cScreen;
	bool bHaveScreen;
	Animator cOwnClock;		// Without windows: Advance() moves it
	Animator* pcClock;		// That, or the OSD looper's
	bool bSyncPosted;
	Animation cIn;			// vProgress to 1
	Animation cOut;			// vProgress to 0
	Animation cTimeout;		// Waits out nRemaining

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
	Rect Frame()
	{
		const Point cSize = OSDView::GetSizeFor( sInfo );
		const Rect cScr = Screen();
		const float cx = cScr.left + ( cScr.Width() + 1.0f ) * cPosition.x;
		const float cy = cScr.top + ( cScr.Height() + 1.0f ) * cPosition.y;
		float l = floor( cx - cSize.x / 2.0f );
		float t = floor( cy - cSize.y / 2.0f );
		// On the screen, whatever the position
		l = std::max( cScr.left, std::min( l, cScr.right - cSize.x + 1.0f ) );
		t = std::max( cScr.top, std::min( t, cScr.bottom - cSize.y + 1.0f ) );
		return Rect( l, t, l + cSize.x - 1.0f, t + cSize.y - 1.0f );
	}
	bigtime_t Timeout() const
	{
		return bigtime_t( sInfo.nTimeout > 0 ? sInfo.nTimeout : nDefaultTimeout ) * 1000;
	}
	void Animate();
	void RequestSync();
	void Changed();
	void Sync();
};

class OSDLooper : public Looper
{
public:
	OSDLooper( OSD* pcOSD ) : Looper( "osd" ), m_pcOSD( pcOSD ) {}
	void HandleMessage( Message* pcMsg )
	{
		if( pcMsg->GetCode() == OSD_KICK )
			m_pcOSD->Advance( get_system_time() );
		else
			Looper::HandleMessage( pcMsg );
	}
private:
	OSD* m_pcOSD;
};

// Starts what the OSD needs: its fade in, its timeout, its fade out.  With
// cLock held, on the OSD's looper (the caller's thread without windows).
// A then() can run in here (motion off), so it goes round until settled
void OSD::Private::Animate()
{
	for( int nRound = 0; nRound < 4; ++nRound )
	{
		const OSDPhase eWas = ePhase;
		auto fnSet = [this]( float v ) {
			AutoLocker cGuard( &cLock );
			vProgress = v;
			RequestSync();
		};
		switch( ePhase )
		{
			case OSD_IN:
				if( !cIn.is_running() )
				{
					cOut.cancel();
					cIn = animate( vProgress, 1.0f, fnSet ).on( pcClock ).kind( ANIM_FADE ).ease( ease::linear )
						.over( int( float( OSD::FADE_IN_TIME / 1000 ) * ( 1.0f - vProgress ) + 0.5f ) ).then( [this]() {
						AutoLocker cGuard( &cLock );
						if( ePhase == OSD_IN )
							ePhase = OSD_SHOWN;
						RequestSync();
					} );
				}
				break;
			case OSD_SHOWN:
				if( !cTimeout.is_running() )
				{
					// The timeout counts whatever the motion setting
					cTimeout = animate( 0.0f, 1.0f, std::function<void( float )>() ).on( pcClock ).force().ease( ease::linear )
						.over( int( nRemaining / 1000 ) ).then( [this]() {
						AutoLocker cGuard( &cLock );
						if( ePhase == OSD_SHOWN )
							ePhase = OSD_OUT;
						RequestSync();
					} );
				}
				break;
			case OSD_OUT:
				if( !cOut.is_running() )
				{
					cIn.cancel();
					cTimeout.cancel();
					cOut = animate( vProgress, 0.0f, fnSet ).on( pcClock ).kind( ANIM_FADE ).ease( ease::linear )
						.over( int( float( OSD::FADE_OUT_TIME / 1000 ) * vProgress + 0.5f ) ).then( [this]() {
						AutoLocker cGuard( &cLock );
						if( ePhase == OSD_OUT )
						{
							ePhase = OSD_HIDDEN;
							nCurrentId = 0;
						}
						RequestSync();
					} );
				}
				break;
			default:
				break;
		}
		if( ePhase == eWas )
			break;
	}
}

// After a frame of a fade: the window follows, once per batch
void OSD::Private::RequestSync()
{
	if( !bWindows || bSyncPosted )
		return;
	bSyncPosted = true;
	pcLooper->Post( [this]() {
		bSyncPosted = false;
		Changed();
	} );
}

void OSD::Private::Sync()
{
	if( !bWindows )
		return;
	if( ePhase == OSD_HIDDEN )
	{
		if( pcWindow != NULL && pcWindow->Lock() == 0 )
		{
			if( pcWindow->IsVisible() )
				pcWindow->Hide();
			pcWindow->Unlock();
		}
		return;
	}
	const Rect cFrame = Frame();
	if( pcWindow == NULL )
	{
		pcWindow = new OSDWindow( cFrame, sInfo );
		pcWindow->Lock();
		pcWindow->UpdateShape( osd_ease( vProgress ) );
		pcWindow->Unlock();
		pcWindow->Start();
		pcWindow->Show();
		bInfoChanged = false;
		return;
	}
	if( pcWindow->Lock() != 0 )
		return;
	if( bInfoChanged )
	{
		pcWindow->GetView()->SetInfo( sInfo );
		bInfoChanged = false;
	}
	const Rect cNow = pcWindow->GetFrame();
	if( cNow.Width() != cFrame.Width() || cNow.Height() != cFrame.Height() )
		pcWindow->ResizeTo( cFrame.Width(), cFrame.Height() );
	if( cNow.left != cFrame.left || cNow.top != cFrame.top )
		pcWindow->MoveTo( cFrame.LeftTop() );
	pcWindow->UpdateShape( osd_ease( vProgress ) );
	if( !pcWindow->IsVisible() )
		pcWindow->Show();
	pcWindow->Unlock();
}

void OSD::Private::Changed()
{
	if( !bWindows )
	{
		cLock.Lock();
		Animate();
		cLock.Unlock();
		return;
	}
	if( get_thread_id( NULL ) == pcLooper->GetThread() )
	{
		cLock.Lock();
		Animate();
		Sync();
		cLock.Unlock();
	}
	else
		pcLooper->PostMessage( OSD_KICK );
}

OSD::OSD( bool bWindows )
{
	m = new Private;
	m->bWindows = bWindows;
	m->pcLooper = NULL;
	m->pcWindow = NULL;
	m->bInfoChanged = false;
	m->ePhase = OSD_HIDDEN;
	m->vProgress = 0.0f;
	m->nRemaining = 0;
	m->nCurrentId = 0;
	m->nNextId = 1;
	m->nDefaultTimeout = OSD_DEFAULT_TIMEOUT;
	m->cPosition = Point( 0.5f, 0.8f );
	m->bHaveScreen = false;
	m->pcClock = &m->cOwnClock;
	m->bSyncPosted = false;
	if( bWindows )
	{
		m->pcLooper = new OSDLooper( this );
		m->pcClock = Animator::ForLooper( m->pcLooper );
		m->pcLooper->Run();
	}
}

OSD::~OSD()
{
	if( m->pcLooper != NULL )
	{
		m->pcLooper->Lock();
		m->cIn.cancel();
		m->cOut.cancel();
		m->cTimeout.cancel();
		if( m->pcWindow != NULL )
			m->pcWindow->PostMessage( M_QUIT );
		m->pcLooper->Unlock();
		m->pcLooper->Terminate();
	}
	delete m;
}

OSD* OSD::Get()
{
	static Locker s_cLock( "osd_get" );
	static OSD* s_pcOSD = NULL;
	AutoLocker cLock( &s_cLock );
	if( s_pcOSD == NULL )
		s_pcOSD = new OSD( true );
	return s_pcOSD;
}

int OSD::Show( const OSDInfo& sInfo )
{
	m->cLock.Lock();
	const bool bUp = m->ePhase != OSD_HIDDEN;
	const bool bSame = bUp && !sInfo.cKind.empty() && sInfo.cKind == m->sInfo.cKind;
	m->sInfo = clamp_info( sInfo );
	m->bInfoChanged = true;
	if( !bSame )
		m->nCurrentId = m->nNextId++;
	// Up already (the same kind or another): it stays up, coming back in
	// if it was fading; hidden: it fades in
	if( m->ePhase != OSD_SHOWN )
		m->ePhase = OSD_IN;
	m->nRemaining = m->Timeout();
	m->cTimeout.cancel();	// The time again, from now
	const int nId = m->nCurrentId;
	m->cLock.Unlock();
	m->Changed();
	return nId;
}

void OSD::Hide()
{
	m->cLock.Lock();
	if( m->ePhase == OSD_IN || m->ePhase == OSD_SHOWN )
		m->ePhase = OSD_OUT;
	m->cTimeout.cancel();
	m->cLock.Unlock();
	m->Changed();
}

bool OSD::IsShown() const
{
	AutoLocker cLock( &m->cLock );
	return m->ePhase == OSD_IN || m->ePhase == OSD_SHOWN;
}

int OSD::GetCurrentId() const
{
	AutoLocker cLock( &m->cLock );
	return m->nCurrentId;
}

OSDInfo OSD::GetCurrentInfo() const
{
	AutoLocker cLock( &m->cLock );
	return m->sInfo;
}

void OSD::SetDefaultTimeout( int nMilliseconds )
{
	AutoLocker cLock( &m->cLock );
	m->nDefaultTimeout = std::max( 1, nMilliseconds );
}

int OSD::GetDefaultTimeout() const
{
	return m->nDefaultTimeout;
}

void OSD::SetPosition( const Point& cRelative )
{
	m->cLock.Lock();
	m->cPosition = Point( std::max( 0.0f, std::min( 1.0f, cRelative.x ) ), std::max( 0.0f, std::min( 1.0f, cRelative.y ) ) );
	m->cLock.Unlock();
	m->Changed();
}

Point OSD::GetPosition() const
{
	return m->cPosition;
}

void OSD::SetScreen( const Rect& cScreen )
{
	m->cLock.Lock();
	m->cScreen = cScreen;
	m->bHaveScreen = true;
	m->cLock.Unlock();
	m->Changed();
}

void OSD::Advance( bigtime_t nNow )
{
	if( !m->bWindows )
	{
		m->cLock.Lock();
		m->cOwnClock.Advance( nNow );
		m->cLock.Unlock();
	}
	m->Changed();
}

float OSD::GetOpacity() const
{
	AutoLocker cLock( &m->cLock );
	return m->ePhase == OSD_HIDDEN ? 0.0f : osd_ease( m->vProgress );
}

Rect OSD::GetFrame() const
{
	AutoLocker cLock( &m->cLock );
	if( m->ePhase == OSD_HIDDEN )
		return Rect();
	return m->Frame();
}
