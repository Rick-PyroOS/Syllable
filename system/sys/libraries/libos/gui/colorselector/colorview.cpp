#include <gui/bitmap.h>
#include <gui/guidefines.h>
#include <gui/tabview.h>
#include <gui/layoutview.h>
#include <util/message.h>

#include <math.h>

#include "colorview.h"
#include <graphics/controllook.h>
#include <graphics/graphics.h>
#include <graphics/textlayout.h>

using namespace os;

class ColorView::Private
{
	public:
	Private() {
	}
	~Private() {
	}
	public:
	Color32_s	m_cColor;
	String		m_cText;
	Point		m_cTextSize;
};

ColorView::ColorView( const Rect& cRect, const String& cName, Color32_s cColor, uint32 nResizeMask, uint32 nFlags )
:View( cRect, cName, nResizeMask, nFlags )
{
	m = new Private;

	SetColor( cColor );
}

ColorView::~ColorView()
{
	delete m;
}

void ColorView::SetColor( const Color32_s &cColor )
{
	m->m_cColor = cColor;
	String s;
	m->m_cText = s.Format("R: %d\nG: %d\nB: %d\n\n#%02X%02X%02X",
		cColor.red, cColor.green, cColor.blue,
		cColor.red, cColor.green, cColor.blue );
	m->m_cTextSize = GetTextExtent( m->m_cText );
	Invalidate();
}

Point ColorView::GetPreferredSize( bool bLargest ) const
{
	if( bLargest ) {
		return Point( COORD_MAX, COORD_MAX );
	} else {
		String s1, s2;
		s2 = s1.Format("R: 000\nG: 000\nB: 000\n\n#000000" );
		return GetTextExtent( s2 ) + Point( 5, 15 );
	}
}

void ColorView::Paint( const Rect& cUpdateRect )
{
	// Drawn in Paint( const Rect&, graphics::Graphics& ), with the control look
}

void ColorView::Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics )
{
	graphics::ControlLook* pcLook = graphics::ControlLook::Get();
	Rect cBounds = GetBounds();
	pcLook->DrawBackground( cGraphics, this, cBounds, 0 );

	// The values above the sample, when there is room
	Rect cTextBox = cBounds;
	cTextBox.bottom = m->m_cTextSize.y + 5;
	Rect cColorBox = cBounds;
	cColorBox.top = cTextBox.bottom + 4;

	if( cColorBox.top < cColorBox.bottom - 10 ) {
		graphics::TextLayout cLayout;
		cLayout.SetText( m->m_cText );
		cLayout.SetAlignment( graphics::TEXTLAYOUT_ALIGN_LEFT );
		cLayout.SetVertAlignment( graphics::TEXTLAYOUT_ALIGN_TOP );
		graphics::PenStyle cPen( graphics::Colour( graphics::Colour::COL_TEXT ) );
		cGraphics.SetPen( cPen );
		cGraphics.DrawTextLayout( cTextBox, cLayout );
	} else {
		cColorBox = cBounds;
	}

	const Color32_s& c = m->m_cColor;
	pcLook->DrawColourSwatch( cGraphics, this, cColorBox,
		graphics::Colour( c.red / 255.0, c.green / 255.0, c.blue / 255.0 ), 0 );
}

/***************************************************************************************************/

void ColorView::_reserved1() {}
void ColorView::_reserved2() {}
void ColorView::_reserved3() {}
void ColorView::_reserved4() {}
void ColorView::_reserved5() {}



