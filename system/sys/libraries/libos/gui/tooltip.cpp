
#include <gui/tooltip.h>
#include <gui/desktop.h>
#include <gui/bitmap.h>
#include <util/locker.h>
#include <graphics/controllook.h>
#include <graphics/graphics.h>
#include <graphics/graphics_image.h>
#include <graphics/gfont.h>
#include <graphics/textlayout.h>
#include <graphics/textmetrics.h>
#include <graphics/fillstyle.h>
#include <graphics/penstyle.h>

#include <math.h>
#include <algorithm>

using namespace os;

// The text's padding inside the tip's card (the look's insets add to it), and
// the width it wraps at
static const float TIP_PADDING_X = 4.0f;
static const float TIP_PADDING_Y = 1.0f;
static const float TIP_WRAP_WIDTH = 280.0f;

const float ToolTip::GAP = 4.0f;
const float ToolTip::MAX_WIDTH = 360.0f;
const float ToolTip::POINTER_HEIGHT = 20.0f;
const bigtime_t ToolTip::SHOW_DELAY = 500000;
const bigtime_t ToolTip::HIDE_DELAY = 2500000;

static void tip_font( graphics::GFont& cFont )
{
	// A little smaller than the body text.  Keep an absolute (pixel) size
	// absolute: made a point size, it would be measured and drawn at
	// different resolutions, and the text would not fit the tip
	if( cFont.IsAbsoluteSize() )
		cFont.SetAbsoluteSize( cFont.GetSize() * 0.92 );
	else
		cFont.SetSize( int( cFont.GetSize() * 0.92 ) );
}

ToolTipView::ToolTipView(const os::Rect& cRect,const os::String& cName, const os::String& cText) : os::View(cRect,cName,CF_FOLLOW_ALL, WID_WILL_DRAW | WID_TRANSPARENT | WID_FULL_UPDATE_ON_RESIZE)
{
	m_cText = cText;
	m_sToolTipBgColor = get_default_color( COL_NORMAL );
	m_sToolTipFgColor = get_default_color( COL_TEXT );
	m_bCustomBg = false;
	m_bCustomFg = false;
}

void ToolTipView::Paint(const os::Rect& cRect)
{
	// Drawn in Paint( const Rect&, graphics::Graphics& )
}

void ToolTipView::Paint(const os::Rect& cRect, graphics::Graphics& cGraphics)
{
	// The tip's card is drawn by the tip window, under this
	const os::Rect cBounds = GetBounds();
	if( m_bCustomBg )
	{
		graphics::Colour cBg( m_sToolTipBgColor.red / 255.0, m_sToolTipBgColor.green / 255.0, m_sToolTipBgColor.blue / 255.0, 1.0 );
		graphics::FillStyleSolid cFill( cBg );
		cGraphics.SetFillStyle( cFill );
		cGraphics.FillRectangle( cBounds );
	}

	graphics::TextLayout cLayout;
	cLayout.SetText( m_cText );
	graphics::GFont cFont;
	tip_font( cFont );
	cLayout.SetFont( cFont );
	cLayout.SetWrap( graphics::TEXTLAYOUT_WRAP_WORD_CHAR );
	cLayout.SetAlignment( graphics::TEXTLAYOUT_ALIGN_LEFT );
	cLayout.SetVertAlignment( graphics::TEXTLAYOUT_ALIGN_MIDDLE );
	os::Rect cText = cBounds;
	cText.Resize( TIP_PADDING_X, TIP_PADDING_Y, -TIP_PADDING_X, -TIP_PADDING_Y );
	graphics::Colour cColour( graphics::Colour::COL_TEXT );
	if( m_bCustomFg )
		cColour = graphics::Colour( m_sToolTipFgColor.red / 255.0, m_sToolTipFgColor.green / 255.0, m_sToolTipFgColor.blue / 255.0, 1.0 );
	graphics::PenStyle cPen( cColour );
	cGraphics.SetPen( cPen );
	cGraphics.DrawTextLayout( cText, cLayout );
}

void ToolTipView::SetToolTipBgColor(const Color32_s& sBgColor)
{
	m_sToolTipBgColor = sBgColor;
	m_bCustomBg = true;
	Invalidate();
}

void ToolTipView::SetToolTipFgColor(const Color32_s& sFgColor)
{
	m_sToolTipFgColor = sFgColor;
	m_bCustomFg = true;
	Invalidate();
}

void ToolTipView::SetText(const os::String& cText)
{
	m_cText = cText;
	Invalidate();
}

os::String ToolTipView::GetText() const
{
	return m_cText;
}

os::Point ToolTipView::GetPreferredSize(bool b) const
{
	// The text, wrapped at TIP_WRAP_WIDTH, and the padding round it
	graphics::GFont cFont;
	tip_font( cFont );
	os::Point cSize = graphics::MeasureText( m_cText, cFont, false, TIP_WRAP_WIDTH );
	return os::Point( ceil( cSize.x + TIP_PADDING_X * 2.0f ), ceil( cSize.y + TIP_PADDING_Y * 2.0f ) );
}

//----------------------------------------------------------------------------
// Placement
//----------------------------------------------------------------------------

static tooltip_placement opposite( tooltip_placement eSide )
{
	switch( eSide )
	{
		case TIP_ABOVE: return TIP_BELOW;
		case TIP_BELOW: return TIP_ABOVE;
		case TIP_LEFT:  return TIP_RIGHT;
		case TIP_RIGHT: return TIP_LEFT;
		default:        return eSide;
	}
}

/** Where a tip of cSize goes.
 * \par Description:
 *	A tip beside the view goes on side eWanted of cAnchor (the view's frame
 *	on the screen), vGap from it and centred on it.  TIP_AT_POINTER puts it
 *	below cPointer, POINTER_HEIGHT down to clear the pointer's image:
 *	from the pointer rightwards for a plain tip, centred on it for an
 *	arrow.  Where cScreen has no room on that side, the tip goes to the
 *	opposite side; where it has none there either, to the side with more
 *	room.  Then it is moved inside cScreen.  The arrow points at the middle
 *	of cAnchor (at cPointer for TIP_AT_POINTER), kept vArrowMargin from
 *	the ends of its edge.
 *****************************************************************************/
ToolTip::Placement ToolTip::Place( const Rect& cAnchorIn, const Point& cPointer, const Point& cSize,
				   tooltip_placement eWanted, tooltip_style eStyle, const Rect& cScreen,
				   float vGap, float vArrowMargin )
{
	const float w = cSize.x, h = cSize.y;
	Rect cAnchor = cAnchorIn;
	bool bPointer = eWanted == TIP_AT_POINTER;
	if( bPointer )
	{
		// The pointer's image: the tip goes below it, or above its point
		cAnchor = Rect( cPointer.x, cPointer.y, cPointer.x, cPointer.y + POINTER_HEIGHT - vGap - 1.0f );
		eWanted = TIP_BELOW;
	}
	const float vCentreX = bPointer ? cPointer.x : ( cAnchor.left + cAnchor.right + 1.0f ) / 2.0f;
	const float vCentreY = ( cAnchor.top + cAnchor.bottom + 1.0f ) / 2.0f;

	// The tip's top left on each side, and the room the screen has there
	auto origin = [&]( tooltip_placement eSide ) -> Point {
		float x = 0.0f, y = 0.0f;
		if( bPointer && eStyle != TIP_STYLE_ARROW )
			x = cPointer.x;
		else
			x = floor( vCentreX - w / 2.0f );
		y = floor( vCentreY - h / 2.0f );
		switch( eSide )
		{
			case TIP_ABOVE: y = ( bPointer ? cPointer.y : cAnchor.top ) - vGap - h; break;
			case TIP_BELOW: y = cAnchor.bottom + 1.0f + vGap; break;
			case TIP_LEFT:  x = cAnchor.left - vGap - w; break;
			case TIP_RIGHT: x = cAnchor.right + 1.0f + vGap; break;
			default: break;
		}
		return Point( x, y );
	};
	auto room = [&]( tooltip_placement eSide ) -> float {
		switch( eSide )
		{
			case TIP_ABOVE: return ( bPointer ? cPointer.y : cAnchor.top ) - vGap - cScreen.top;
			case TIP_BELOW: return cScreen.bottom + 1.0f - ( cAnchor.bottom + 1.0f + vGap );
			case TIP_LEFT:  return cAnchor.left - vGap - cScreen.left;
			case TIP_RIGHT: return cScreen.right + 1.0f - ( cAnchor.right + 1.0f + vGap );
			default:        return 0.0f;
		}
	};
	auto need = [&]( tooltip_placement eSide ) -> float {
		return ( eSide == TIP_ABOVE || eSide == TIP_BELOW ) ? h : w;
	};

	tooltip_placement eSide = eWanted;
	if( room( eSide ) < need( eSide ) )
	{
		tooltip_placement eOther = opposite( eSide );
		if( room( eOther ) >= need( eOther ) || room( eOther ) > room( eSide ) )
			eSide = eOther;
	}
	Point cPos = origin( eSide );
	// Inside the screen
	cPos.x = std::max( cScreen.left, std::min( cPos.x, cScreen.right + 1.0f - w ) );
	cPos.y = std::max( cScreen.top, std::min( cPos.y, cScreen.bottom + 1.0f - h ) );

	Placement sPlace;
	sPlace.cFrame = Rect( cPos.x, cPos.y, cPos.x + w - 1.0f, cPos.y + h - 1.0f );
	sPlace.eSide = eSide;
	// The arrow: at what it points at, clear of the corners
	float vLength = ( eSide == TIP_ABOVE || eSide == TIP_BELOW ) ? w : h;
	float vTarget = ( eSide == TIP_ABOVE || eSide == TIP_BELOW ) ? vCentreX - cPos.x : vCentreY - cPos.y;
	if( vLength <= vArrowMargin * 2.0f )
		vTarget = floor( vLength / 2.0f );
	else
		vTarget = std::max( vArrowMargin, std::min( vTarget, vLength - vArrowMargin ) );
	sPlace.vArrowPos = floor( vTarget );
	return sPlace;
}

//----------------------------------------------------------------------------
// The tip window
//----------------------------------------------------------------------------

namespace
{

// The card (and arrow) the content sits on
class TipFrameView : public View
{
public:
	TipFrameView() : View( Rect( 0, 0, 1, 1 ), "tooltip_frame", CF_FOLLOW_ALL, WID_WILL_DRAW | WID_FULL_UPDATE_ON_RESIZE )
	{
		m_eStyle = TIP_STYLE_PLAIN;
		m_eSide = TIP_BELOW;
		m_vArrowPos = 0.0f;
		SetEraseColor( get_default_color( COL_NORMAL ) );
	}
	void Set( tooltip_style eStyle, tooltip_placement eSide, float vArrowPos )
	{
		m_eStyle = eStyle;
		m_eSide = eSide;
		m_vArrowPos = vArrowPos;
		Invalidate();
	}
	void Paint( const Rect& cUpdateRect )
	{
		// Drawn in Paint( const Rect&, graphics::Graphics& ), by the control look
	}
	void Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics )
	{
		// Behind the card: what the window's shape cuts away, but for its
		// soft edge
		graphics::FillStyleSolid cFill( graphics::Colour( graphics::Colour::COL_NORMAL ) );
		cGraphics.SetFillStyle( cFill );
		cGraphics.FillRectangle( GetBounds() );
		graphics::ControlLook::Get()->DrawToolTip( cGraphics, this, GetBounds(), 0, m_eStyle, m_eSide, m_vArrowPos );
	}
private:
	tooltip_style m_eStyle;
	tooltip_placement m_eSide;
	float m_vArrowPos;
};

class TipWindow;
Locker g_cTipLock( "tooltip_lock" );
TipWindow* g_pcTipWindow = NULL;

class TipWindow : public Window
{
public:
	enum { HIDE_TIMER = 1021 };

	TipWindow() : Window( Rect( 0, 0, 1, 1 ), "tooltip_window", "tooltip", WND_NO_BORDER | WND_NO_FOCUS )
	{
		m_pcFrame = new TipFrameView();
		AddChild( m_pcFrame );
		m_pcContent = NULL;
		m_pcOwner = NULL;
		m_nShapeW = m_nShapeH = -1;
		m_eShapeStyle = TIP_STYLE_PLAIN;
		m_eShapeSide = TIP_AT_POINTER;
		m_vShapeArrow = -1.0f;
	}
	~TipWindow()
	{
		// Quit with the application: the next tip makes a new window
		if( g_pcTipWindow == this )
			g_pcTipWindow = NULL;
	}

	void TimerTick( int nID )
	{
		if( nID == HIDE_TIMER )
			HideTip();
	}

	// With the window locked
	void ShowTip( const View* pcOwner, const ToolTipFactory& fnContent, tooltip_placement ePlacement,
		      tooltip_style eStyle, const Rect& cAnchor, const Point& cPointer )
	{
		_ClearContent();
		View* pcContent = fnContent ? fnContent() : NULL;
		if( pcContent == NULL )
		{
			HideTip();
			return;
		}
		m_pcOwner = pcOwner;
		graphics::ControlLook* pcLook = graphics::ControlLook::Get();

		// Its size: the content's (not too wide), and the card round it.
		// Opposite sides have the same insets, so flipping keeps the size
		Point cPref = pcContent->GetPreferredSize( false );
		cPref.x = ceil( std::min( std::max( cPref.x, 1.0f ), ToolTip::MAX_WIDTH ) );
		cPref.y = ceil( std::max( cPref.y, 1.0f ) );
		tooltip_placement eFor = ePlacement == TIP_AT_POINTER ? TIP_BELOW : ePlacement;
		Rect cInsets = pcLook->GetToolTipInsets( m_pcFrame, eStyle, eFor );
		Point cSize( cPref.x + cInsets.left + cInsets.right, cPref.y + cInsets.top + cInsets.bottom );

		Desktop cDesktop;
		IPoint cRes = cDesktop.GetResolution();
		Rect cScreen( 0, 0, cRes.x - 1, cRes.y - 1 );
		ToolTip::Placement sPlace = ToolTip::Place( cAnchor, cPointer, cSize, ePlacement, eStyle, cScreen,
							    ToolTip::GAP, pcLook->GetToolTipArrowMargin( m_pcFrame ) );
		cInsets = pcLook->GetToolTipInsets( m_pcFrame, eStyle, sPlace.eSide );

		ResizeTo( cSize.x - 1.0f, cSize.y - 1.0f );
		MoveTo( sPlace.cFrame.LeftTop() );
		m_pcFrame->SetFrame( Rect( 0, 0, cSize.x - 1.0f, cSize.y - 1.0f ) );
		m_pcFrame->Set( eStyle, sPlace.eSide, sPlace.vArrowPos );
		pcContent->SetFrame( Rect( cInsets.left, cInsets.top, cSize.x - 1.0f - cInsets.right, cSize.y - 1.0f - cInsets.bottom ) );
		m_pcFrame->AddChild( pcContent );
		m_pcContent = pcContent;
		_UpdateShape( ( int )cSize.x, ( int )cSize.y, eStyle, sPlace.eSide, sPlace.vArrowPos );

		if( !IsVisible() )
			Show();
		m_pcFrame->Invalidate( true );
		Flush();
		RemoveTimer( this, HIDE_TIMER );
		AddTimer( this, HIDE_TIMER, ToolTip::HIDE_DELAY, true );
	}

	void HideTip()
	{
		RemoveTimer( this, HIDE_TIMER );
		_ClearContent();
		m_pcOwner = NULL;
		if( IsVisible() )
			Hide();
		Flush();
	}

	const View* GetOwner() const { return m_pcOwner; }

private:
	void _ClearContent()
	{
		if( m_pcContent != NULL )
		{
			m_pcFrame->RemoveChild( m_pcContent );
			delete m_pcContent;
			m_pcContent = NULL;
		}
	}

	// The window's shape: the card's outline, antialiased.  Made again only
	// when it changes
	void _UpdateShape( int nWidth, int nHeight, tooltip_style eStyle, tooltip_placement eSide, float vArrowPos )
	{
		if( eStyle != TIP_STYLE_ARROW )
		{
			eSide = TIP_AT_POINTER;	// No arrow: the side doesn't change the shape
			vArrowPos = 0.0f;
		}
		if( nWidth == m_nShapeW && nHeight == m_nShapeH && eStyle == m_eShapeStyle &&
		    eSide == m_eShapeSide && vArrowPos == m_vShapeArrow )
			return;
		m_nShapeW = nWidth;
		m_nShapeH = nHeight;
		m_eShapeStyle = eStyle;
		m_eShapeSide = eSide;
		m_vShapeArrow = vArrowPos;

		graphics::GraphicsImage cMask( IPoint( nWidth, nHeight ) );
		Rect cBounds( 0, 0, nWidth - 1, nHeight - 1 );
		cMask.SetOperator( graphics::OPERATOR_CLEAR );
		cMask.FillRectangle( cBounds );
		cMask.SetOperator( graphics::OPERATOR_OVER );
		graphics::Shape cShape;
		graphics::ControlLook::Get()->ToolTipPath( cShape, m_pcFrame, cBounds, eStyle, eSide, vArrowPos );
		graphics::Colour cSolid( 0.0, 0.0, 0.0, 1.0 );
		graphics::FillStyleSolid cFill( cSolid );
		cMask.SetFillStyle( cFill );
		cMask.FillShape( cShape );
		graphics::PenStyle cPen( cSolid, 1.0 );	// The hairline is inside the shape too
		cMask.SetPen( cPen );
		cMask.DrawShape( cShape );
		SetShapeMask( cMask.GetImage() );
	}

	TipFrameView* m_pcFrame;
	View* m_pcContent;
	const View* m_pcOwner;
	int m_nShapeW, m_nShapeH;
	tooltip_style m_eShapeStyle;
	tooltip_placement m_eShapeSide;
	float m_vShapeArrow;
};

// The tip window, made (and started) if bMake; NULL if there is none
TipWindow* tip_window( bool bMake )
{
	AutoLocker cLock( &g_cTipLock );
	if( g_pcTipWindow == NULL && bMake )
	{
		g_pcTipWindow = new TipWindow();
		g_pcTipWindow->Start();
	}
	return g_pcTipWindow;
}

}	// namespace

/** Show pcOwner's tip, made by fnContent, for cAnchor (pcOwner's frame on
 *  the screen) and cPointer (the pointer, on the screen).  Any tip shown
 *  is replaced. */
void ToolTip::Show( const View* pcOwner, const ToolTipFactory& fnContent, tooltip_placement ePlacement,
		    tooltip_style eStyle, const Rect& cAnchor, const Point& cPointer )
{
	TipWindow* pcWnd = tip_window( true );
	if( pcWnd == NULL || pcWnd->Lock() != 0 )
		return;
	pcWnd->ShowTip( pcOwner, fnContent, ePlacement, eStyle, cAnchor, cPointer );
	pcWnd->Unlock();
}

/** Hide the tip if it is pcOwner's (any tip, for NULL). */
void ToolTip::Hide( const View* pcOwner )
{
	TipWindow* pcWnd = tip_window( false );
	if( pcWnd == NULL || pcWnd->Lock() != 0 )
		return;
	if( pcOwner == NULL || pcWnd->GetOwner() == pcOwner )
	{
		if( pcWnd->GetOwner() != NULL || pcWnd->IsVisible() )
			pcWnd->HideTip();
	}
	pcWnd->Unlock();
}

/** Hide the tip if it is for a view in pcWindow. */
void ToolTip::HideForWindow( const Window* pcWindow )
{
	TipWindow* pcWnd = tip_window( false );
	if( pcWnd == NULL || pcWnd == pcWindow || pcWnd->Lock() != 0 )
		return;
	const View* pcOwner = pcWnd->GetOwner();
	if( pcOwner != NULL && pcOwner->GetWindow() == pcWindow )
		pcWnd->HideTip();
	pcWnd->Unlock();
}

/** Whether a tip shows (pcOwner's, if not NULL). */
bool ToolTip::IsShown( const View* pcOwner )
{
	TipWindow* pcWnd = tip_window( false );
	if( pcWnd == NULL || pcWnd->Lock() != 0 )
		return false;
	bool bShown = pcWnd->IsVisible() && pcWnd->GetOwner() != NULL && ( pcOwner == NULL || pcWnd->GetOwner() == pcOwner );
	pcWnd->Unlock();
	return bShown;
}

/** The tip window, NULL before the first tip showed. */
Window* ToolTip::GetWindow()
{
	return tip_window( false );
}
