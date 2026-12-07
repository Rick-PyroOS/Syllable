#include <gui/tooltip.h>
#include <graphics/controllook.h>
#include <graphics/graphics.h>
#include <graphics/gfont.h>
#include <graphics/textlayout.h>
#include <graphics/textmetrics.h>
#include <graphics/fillstyle.h>
#include <graphics/penstyle.h>

#include <math.h>

using namespace os;

// The tip's padding around its text, and the width it wraps at
static const float TIP_PADDING_X = 8.0f;
static const float TIP_PADDING_Y = 5.0f;
static const float TIP_WRAP_WIDTH = 280.0f;

static void tip_font( graphics::GFont& cFont )
{
	// A little smaller than the body text
	cFont.SetSize( int( cFont.GetSize() * 0.92 ) );
}

ToolTipView::ToolTipView(const os::Rect& cRect,const os::String& cName, const os::String& cText) : os::View(cRect,cName,CF_FOLLOW_ALL, WID_WILL_DRAW | WID_FULL_UPDATE_ON_RESIZE)
{
	m_cText = cText;
	m_sToolTipBgColor = get_default_color( COL_NORMAL );
	m_sToolTipFgColor = get_default_color( COL_TEXT );
	m_bCustomBg = false;
	m_bCustomFg = false;
	// The window is square: its corners show this behind the rounded card
	SetEraseColor( get_default_color( COL_NORMAL ) );
}
		
void ToolTipView::Paint(const os::Rect& cRect)
{
	// Drawn in Paint( const Rect&, graphics::Graphics& ), by the control look
}

void ToolTipView::Paint(const os::Rect& cRect, graphics::Graphics& cGraphics)
{
	const os::Rect cBounds = GetBounds();
	if( m_bCustomBg )
	{
		graphics::Colour cBg( m_sToolTipBgColor.red / 255.0, m_sToolTipBgColor.green / 255.0, m_sToolTipBgColor.blue / 255.0, 1.0 );
		graphics::FillStyleSolid cFill( cBg );
		cGraphics.SetFillStyle( cFill );
		cGraphics.FillRectangle( cBounds );
	}
	else
	{
		graphics::FillStyleSolid cFill( graphics::Colour( graphics::Colour::COL_NORMAL ) );
		cGraphics.SetFillStyle( cFill );
		cGraphics.FillRectangle( cBounds );
		graphics::ControlLook::Get()->DrawToolTip( cGraphics, this, cBounds, 0 );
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

ToolTip::ToolTip(const os::String& t) : os::Window( os::Rect(0,0,1,1), "tooltip_window", "tooltip_window2",WND_NO_BORDER)
{
	pcView = new ToolTipView(GetBounds(),"tool_tip_string",t);
	AddChild(pcView);
}
	
	
void ToolTip::SetTip(const os::String& t)
{
	pcView->SetText(t);
}
	
os::String ToolTip::GetTip() const
{
	return pcView->GetText();
}
	
void ToolTip::TimerTick(int nID)
{
	if (nID == TIP_TIMER)
	{
		Hide();
	}
}

void ToolTip::ShowTip()
{
	if (!IsVisible() && pcView->GetText() != "")
	{
		ResizeTo(pcView->GetPreferredSize(false) - os::Point(1.0f, 1.0f));
		Show();
		AddTimer(this,TIP_TIMER,3000000);
	}
}
