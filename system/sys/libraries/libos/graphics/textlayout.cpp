// Graphics (C)opyright 2008 Jonas Jarvoll
//
// This is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful, but
// WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
// See the GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program; if not, write to the Free Software
// Foundation, Inc., 675 Mass Ave, Cambridge, MA 02139, USA.

///////////////////////////////////////////////////////////////////////////////
/*																			 */
/* T E X T L A Y O U T    C L A S S		 									 */
/*																			 */
///////////////////////////////////////////////////////////////////////////////

#include <pango/pangocairo.h>

#include <graphics/textlayout.h>
#include "pangosupport.h"

using namespace os;
using namespace std;
using namespace graphics;

///////////////////////////////////////////////////////////////////////////////
//
// P R I V A T E
//
///////////////////////////////////////////////////////////////////////////////

class TextLayout :: _Private
{
public:

	_Private()
	{	
		psPangoContext = NULL;
		eTextType = TEXT_NONE;
		bFontSet = false;
	}

	void _ApplyFont( GFont& cNewFont )
	{
		cFont = cNewFont;

		// (the layout keeps a copy)
		PangoFontDescription* psDesc = pango_font_description_from_string( cNewFont.GetDescription().c_str() );
		pango_layout_set_font_description( psLayout, psDesc );
		pango_font_description_free( psDesc );
	}

	// The process's font map and font options (pangosupport.h), so this
	// measures as the text is drawn
	PangoContext* _GetPangoContext()
	{
		if( psPangoContext == NULL )
			psPangoContext = PangoCreateContext();

		return psPangoContext;
	}

	enum eTextType eTextType;
	String cText;
	String cAccel;
	
	eVertAlignmentMode eVertAlignment;

	GFont cFont;
	bool bFontSet;	// SetFont() was called (not just SetDefaultFont())

	PangoContext* psPangoContext;
	PangoLayout* psLayout;
};

///////////////////////////////////////////////////////////////////////////////
//
// T H E   C L A S S
//
///////////////////////////////////////////////////////////////////////////////
TextLayout :: TextLayout()
{
	PangoLocker cLock;

	m = new _Private();
	
	m->psLayout = pango_layout_new( m->_GetPangoContext() );
	m->eVertAlignment = TEXTLAYOUT_ALIGN_TOP;
}

TextLayout :: ~TextLayout()
{
	PangoLocker cLock;

	g_object_unref( m->psLayout );
	g_object_unref( m->psPangoContext );
	delete m;
}


// cText if Pango can parse it as markup (with nAccel as the accelerator
// marker), else cText with &, < and > escaped: a plain label such as
// "Lists & Trees" would otherwise draw nothing
static String usable_markup( const String& cText, gunichar nAccel )
{
	GError* psError = NULL;
	if( pango_parse_markup( cText.c_str(), -1, nAccel, NULL, NULL, NULL, &psError ) )
		return cText;
	g_clear_error( &psError );
	gchar* pzEscaped = g_markup_escape_text( cText.c_str(), -1 );
	String cEscaped( pzEscaped );
	g_free( pzEscaped );
	return cEscaped;
}

void TextLayout :: SetText( const String& cText )
{
	PangoLocker cLock;

	m->cText = cText;
	m->eTextType = TEXT_NO_MARKUP;

	pango_layout_set_text( m->psLayout, cText.c_str(), -1 );
}

String TextLayout :: GetText() const
{
	PangoLocker cLock;

	return String( pango_layout_get_text( m->psLayout ) );
}

void TextLayout :: GetTextWithType( enum eTextType& eType, String& cText )
{
	eType = m->eTextType;
	cText = m->cText;
}

void TextLayout :: SetMarkup( const String& cText )
{
	PangoLocker cLock;

	m->cText = usable_markup( cText, 0 );
	m->eTextType = TEXT_MARKUP;

	pango_layout_set_markup( m->psLayout, m->cText.c_str(), -1 );
}

void TextLayout :: SetMarkupWithAccel( const String& cText, String& zAccelMarker, String& zFirstAccelMarker )
{
	PangoLocker cLock;

	m->eTextType = TEXT_MARKUP_ACCEL;
	m->cAccel = zAccelMarker;

	gunichar* accel_marker = g_utf8_to_ucs4( zAccelMarker.c_str(), -1, NULL, NULL, NULL );
	gunichar accel_char = 0;
	m->cText = usable_markup( cText, accel_marker != NULL ? *accel_marker : 0 );

	pango_layout_set_markup_with_accel( m->psLayout, m->cText.c_str(), -1,
		accel_marker != NULL ? *accel_marker : 0, &accel_char );

	// Convert unicode to string (g_unichar_to_utf8() doesn't terminate it)
	char t[ 8 ] = { 0 };
	if( accel_char != 0 )
		g_unichar_to_utf8( accel_char, t );
	zFirstAccelMarker = String( t );

	// Cleanup
	g_free( accel_marker );
}

void TextLayout :: SetFont( GFont& cFont )
{
	PangoLocker cLock;

	m->_ApplyFont( cFont );
	m->bFontSet = true;
}

void TextLayout :: SetDefaultFont( GFont& cFont )
{
	PangoLocker cLock;

	if( !m->bFontSet )
		m->_ApplyFont( cFont );
}

bool TextLayout :: HasFont() const
{
	return m->bFontSet;
}

GFont TextLayout :: GetFont()
{
	return m->cFont;
}

String TextLayout :: GetFontDescription()
{
	return m->cFont.GetDescription();
}

void TextLayout :: SetWidth( double nWidth )
{
	PangoLocker cLock;

	pango_layout_set_width( m->psLayout, pango_units_from_double( nWidth ) );
}

double TextLayout :: GetWidth()
{
	PangoLocker cLock;

	return pango_units_to_double( pango_layout_get_width( m->psLayout ) );
}

void TextLayout :: SetHeight( double nHeight )
{
	PangoLocker cLock;

	pango_layout_set_height( m->psLayout, pango_units_from_double( nHeight ) );
}

double TextLayout :: GetHeight()
{
	PangoLocker cLock;

	return pango_units_to_double( pango_layout_get_height( m->psLayout ) );
}

void TextLayout :: SetWrap( enum eWrapMode eWrap )
{
	PangoLocker cLock;

	pango_layout_set_wrap( m->psLayout, (PangoWrapMode) eWrap );
}

enum eWrapMode TextLayout :: GetWrap()
{
	PangoLocker cLock;

	return (enum eWrapMode) pango_layout_get_wrap( m->psLayout );
}

bool TextLayout :: IsWrapped()
{
	PangoLocker cLock;

	return pango_layout_is_wrapped( m->psLayout );
}

void TextLayout :: SetEllipsize( enum eEllipsizeMode eEllipsize )
{
	PangoLocker cLock;

	pango_layout_set_ellipsize( m->psLayout, (PangoEllipsizeMode) eEllipsize );
}

enum eEllipsizeMode TextLayout :: GetEllipsize()
{
	PangoLocker cLock;

	return (enum eEllipsizeMode) pango_layout_get_ellipsize( m->psLayout );
}

bool TextLayout :: IsEllipsize()
{
	PangoLocker cLock;

	return pango_layout_is_ellipsized( m->psLayout );
}

void TextLayout :: SetIndent( int nIndent )
{
	PangoLocker cLock;

	pango_layout_set_indent( m->psLayout, nIndent );
}

int TextLayout :: GetIndent()
{
	PangoLocker cLock;

	return pango_layout_get_indent( m->psLayout );
}

void TextLayout :: SetSpacing( int nSpacing )
{
	PangoLocker cLock;

	pango_layout_set_spacing( m->psLayout, nSpacing );
}

int TextLayout :: GetSpacing()
{
	PangoLocker cLock;

	return pango_layout_get_spacing( m->psLayout );
}

void TextLayout :: SetJustify( bool bJustify )
{
	PangoLocker cLock;

	pango_layout_set_justify( m->psLayout, bJustify );
}

bool TextLayout :: GetJustify()
{
	PangoLocker cLock;

	return pango_layout_get_justify( m->psLayout );
}

void TextLayout :: SetAutoDir( bool bAutoDir )
{
	PangoLocker cLock;

	pango_layout_set_auto_dir( m->psLayout, bAutoDir );
}

bool TextLayout :: GetAutoDir()
{
	PangoLocker cLock;

	return pango_layout_get_auto_dir( m->psLayout );
}

void TextLayout :: SetAlignment( eAlignmentMode eAlignment )
{
	PangoLocker cLock;

	pango_layout_set_alignment( m->psLayout, (PangoAlignment) eAlignment );
}

eAlignmentMode TextLayout :: GetAlignment()
{
	PangoLocker cLock;

	return (eAlignmentMode) pango_layout_get_alignment( m->psLayout );
}

void TextLayout :: SetVertAlignment( eVertAlignmentMode eAlignment )
{
	m->eVertAlignment = eAlignment;
}

eVertAlignmentMode TextLayout :: GetVertAlignment()
{
	return m->eVertAlignment;
}

void TextLayout :: SetSingleParagraphMode( bool bMode )
{
	PangoLocker cLock;

	pango_layout_set_single_paragraph_mode( m->psLayout, bMode );
}

bool TextLayout :: GetSingleParagraphMode()
{
	PangoLocker cLock;

	return pango_layout_get_single_paragraph_mode( m->psLayout );
}

Point TextLayout :: GetPixelSize()
{
	PangoLocker cLock;

	int width, height;
	
	pango_layout_get_pixel_size( m->psLayout, &width, &height );

	return Point( width, height );
}

String TextLayout :: GetAccel()
{
	return m->cAccel;
}

PangoLayout* TextLayout :: GetPangoLayout() const
{
	return m->psLayout;
}

