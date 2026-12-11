// Graphics (C)opyright 2026 The Pyro developers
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

// graphics::TextEngine (textengine.h)

#include <graphics/textengine.h>
#include <graphics/texthighlight.h>

#include <pango/pangocairo.h>

#include <algorithm>
#include <list>
#include <memory>
#include <math.h>
#include <string.h>
#include <sys/time.h>

#ifdef TEXTENGINE_HOST
// The host build (tests and benchmarks): Pango's own default font map, no lock
namespace
{
	struct PangoLocker { PangoLocker() {} ~PangoLocker() {} };
}
static PangoContext* create_context()
{
	PangoContext* psContext = pango_font_map_create_context( pango_cairo_font_map_get_default() );
	pango_cairo_context_set_resolution( psContext, 96.0 );
	pango_context_set_round_glyph_positions( psContext, TRUE );
	return psContext;
}
static PangoFontDescription* default_font()
{
	return pango_font_description_from_string( "Sans 10" );
}
#else
#include "pangosupport.h"
using graphics::PangoLocker;
static PangoContext* create_context()
{
	return graphics::PangoCreateContext();
}
static PangoFontDescription* default_font()
{
	return graphics::PangoDefaultFont();
}
#endif

using namespace graphics;

static uint64_t now_micros()
{
	struct timeval sTime;

	gettimeofday( &sTime, NULL );
	return ( uint64_t )sTime.tv_sec * 1000000 + sTime.tv_usec;
}

// Strips bigger than this are not cached: the paragraph is drawn directly
static const double MAX_STRIP_SIDE = 8192.0;
static const double MAX_STRIP_PIXELS = 4.0 * 1024 * 1024;
// Layouts within this many paragraphs of the viewport are never evicted
static const size_t MIN_KEPT = 32;

namespace
{

// One paragraph and its caches
struct Paragraph
{
	std::string cText;
	uint64_t nTextGen;		// bumped on every change to cText

	// Layout cache
	PangoLayout* psLayout;
	uint64_t nLayoutTextGen;	// cText generation the layout has
	uint64_t nLayoutGen;		// engine layout generation (font, width...)

	// Height, exact once laid out at the current layout generation
	double vHeight;
	double vWidth;			// widest line, once laid out
	bool bHeightExact;

	// Grapheme and word boundaries (pango_get_log_attrs())
	std::vector<PangoLogAttr> cAttrs;
	uint64_t nAttrsGen;
	bool bAttrsValid;

	// Strip cache: the text drawn once, in sText's colour
	cairo_surface_t* psStrip;
	double vStripX, vStripY;	// the strip's top left, relative to the paragraph
	uint64_t nStripTextGen;
	uint64_t nStripLayoutGen;
	uint32_t nStripColour;
	size_t nStripBytes;

	// Rich text: one style id per byte (empty: all 0), the paragraph's
	// style, and where its text sits in its box (set by _Layout())
	std::vector<uint16_t> cStyles;
	ParagraphStyle sStyle;
	double vX;			// left indent
	double vPadTop, vPadBottom;	// space above and below (headings)

	// Syntax highlighting: one TextTokenKind per byte, made by psHighlighter
	// from cText at nHlTextGen, starting in state nHlIn
	std::vector<uint8_t> cTokens;
	const TextHighlighter* psHighlighter;
	uint32_t nHlIn, nHlOut;
	uint64_t nHlTextGen;
	uint32_t nCodeEdges;		// a code block's first (1) and last (2) line, at layout

	// LRU
	std::list<Paragraph*>::iterator cLru;
	bool bInLru;
	int nIndex;			// kept current by Private::_Renumber()

	explicit Paragraph( const std::string& cStr = std::string() )
		: cText( cStr ), nTextGen( 1 ), psLayout( NULL ), nLayoutTextGen( 0 ), nLayoutGen( 0 ),
		  vHeight( 0 ), vWidth( 0 ), bHeightExact( false ), nAttrsGen( 0 ), bAttrsValid( false ),
		  psStrip( NULL ), vStripX( 0 ), vStripY( 0 ), nStripTextGen( 0 ), nStripLayoutGen( 0 ),
		  nStripColour( 0 ), nStripBytes( 0 ), vX( 0 ), vPadTop( 0 ), vPadBottom( 0 ), psHighlighter( NULL ), nHlIn( 0 ),
		  nHlOut( 0 ), nHlTextGen( 0 ), nCodeEdges( 0 ), bInLru( false ), nIndex( 0 )
	{
	}
};

// A Fenwick tree of paragraph heights: prefix sums and "which paragraph is
// at y" in O(log n), an update in O(log n), a rebuild in O(n)
class OffsetTable
{
public:
	void Rebuild( const std::vector<double>& cHeights )
	{
		m_cHeights = cHeights;
		size_t n = cHeights.size();
		m_cTree.assign( n + 1, 0.0 );
		for( size_t i = 1; i <= n; ++i )
		{
			m_cTree[i] += cHeights[i - 1];
			size_t j = i + ( i & ( ~i + 1 ) );
			if( j <= n )
				m_cTree[j] += m_cTree[i];
		}
		m_nTop = 1;
		while( m_nTop * 2 <= n )
			m_nTop *= 2;
	}
	size_t Size() const { return m_cHeights.size(); }
	double Height( size_t i ) const { return m_cHeights[i]; }
	void Set( size_t i, double vHeight )
	{
		double vDelta = vHeight - m_cHeights[i];
		if( vDelta == 0.0 )
			return;
		m_cHeights[i] = vHeight;
		for( size_t j = i + 1; j < m_cTree.size(); j += j & ( ~j + 1 ) )
			m_cTree[j] += vDelta;
	}
	// The sum of the heights before paragraph i
	double Prefix( size_t i ) const
	{
		double vSum = 0.0;
		for( size_t j = i; j > 0; j -= j & ( ~j + 1 ) )
			vSum += m_cTree[j];
		return vSum;
	}
	double Total() const { return Prefix( m_cHeights.size() ); }
	// The paragraph that y falls in (clamped to the first and last)
	size_t Find( double vY ) const
	{
		size_t n = m_cHeights.size();
		if( n == 0 || vY < 0.0 )
			return 0;
		size_t nPos = 0;
		double vRest = vY;
		for( size_t nStep = m_nTop; nStep > 0; nStep /= 2 )
		{
			size_t nNext = nPos + nStep;
			if( nNext <= n && m_cTree[nNext] <= vRest )
			{
				nPos = nNext;
				vRest -= m_cTree[nNext];
			}
		}
		return std::min( nPos, n - 1 );
	}
private:
	std::vector<double> m_cHeights;
	std::vector<double> m_cTree;
	size_t m_nTop;
};

// One change, as undo replays it
enum OpType
{
	OP_TEXT,	// insert or delete cText at cPos
	OP_STYLE,	// the character styles of cText at cPos: cStyles to cNewStyles
	OP_PARA		// paragraph styles from cPos.nParagraph: cParas to cNewParas
};

struct EditOp
{
	int eType;
	bool bInsert;
	TextPos cPos;
	std::string cText;
	// Rich text, empty when the engine isn't rich: one style per byte of
	// cText ('\n' bytes 0), and the style of each paragraph a '\n' starts
	std::vector<uint16_t> cStyles;
	std::vector<ParagraphStyle> cParas;
	std::vector<uint16_t> cNewStyles;
	std::vector<ParagraphStyle> cNewParas;

	EditOp() : eType( OP_TEXT ), bInsert( false ) {}
};

static const double g_avHeadingScale[6] = { 1.8, 1.5, 1.25, 1.1, 1.0, 0.9 };
// A code block's text inset from its shading, and its padding above and below
static const double CODE_INSET = 10.0;
static const double CODE_PAD = 6.0;

enum EditKind
{
	EDIT_OTHER,
	EDIT_TYPING,
	EDIT_BACKSPACE,
	EDIT_DELETE
};

struct UndoStep
{
	std::vector<EditOp> cOps;
	EditKind eKind;
	TextPos cCaretBefore, cAnchorBefore;
	TextPos cCaretAfter, cAnchorAfter;
};

uint32_t pack_colour( const TextColour& c )
{
	return ( ( uint32_t )( c.a * 255 ) << 24 ) | ( ( uint32_t )( c.r * 255 ) << 16 ) |
	       ( ( uint32_t )( c.g * 255 ) << 8 ) | ( uint32_t )( c.b * 255 );
}

bool is_space_text( const std::string& c )
{
	return !c.empty() && ( c[c.size() - 1] == ' ' || c[c.size() - 1] == '\t' );
}

} // anonymous namespace

class TextEngine::Private
{
public:
	PangoContext* m_psContext;
	PangoFontDescription* m_psFont;

	std::vector<std::unique_ptr<Paragraph>> m_cParas;
	OffsetTable m_cOffsets;
	uint64_t m_nGeneration;
	uint64_t m_nNextTextGen;
	uint64_t m_nLayoutGen;		// font, width, wrap, alignment, mask

	bool m_bSingleLine;
	double m_vWidth;
	int m_nAlignment;
	uint32_t m_nMaskChar;
	int m_nTabSpaces;
	bool m_bLigatures;
	double m_vLineHeight;		// of the font, for estimates
	double m_vCharWidth;

	TextPos m_cCaret;
	TextPos m_cAnchor;
	double m_vGoalX;		// for MOVE_LINE; < 0 when unset

	std::vector<UndoStep> m_cUndo;
	std::vector<UndoStep> m_cRedo;
	bool m_bCanCoalesce;
	int m_nUndoLimit;

	std::list<Paragraph*> m_cLru;
	size_t m_nMaxLayouts;
	size_t m_nMaxStripBytes;
	size_t m_nStripBytes;
	double m_vViewTop;
	double m_vViewHeight;

	mutable TextEngineStats m_sStats;

	// Rich text
	std::vector<TextStyle> m_cStyleTable;	// [0] is TextStyle()
	bool m_bRich;
	bool m_bLightText;	// drawn last with light text (a dark theme): the link colour
	int m_nTypingStyle;

	// Syntax highlighting
	const TextHighlighter* m_psHighlighter;	// the whole text's, or NULL
	const TextHighlightTheme* m_psTheme;	// NULL: by the text colour
	size_t m_nHlValid;	// paragraphs before this have current tokens

	Private( PangoContext* psContext )
	{
		PangoLocker cLock;

		if( psContext != NULL )
		{
			m_psContext = psContext;
			g_object_ref( m_psContext );
		}
		else
		{
			m_psContext = create_context();
		}
		m_psFont = default_font();
		m_nGeneration = 1;
		m_nNextTextGen = 2;
		m_nLayoutGen = 1;
		m_bSingleLine = false;
		m_bLightText = false;
		m_vWidth = -1.0;
		m_nAlignment = PANGO_ALIGN_LEFT;
		m_nMaskChar = 0;
		m_nTabSpaces = 0;
		m_bLigatures = true;
		m_vGoalX = -1.0;
		m_bCanCoalesce = false;
		m_nUndoLimit = 1000;
		m_nMaxLayouts = 256;
		m_nMaxStripBytes = 32 * 1024 * 1024;
		m_nStripBytes = 0;
		m_vViewTop = 0.0;
		m_vViewHeight = 0.0;
		m_cStyleTable.push_back( TextStyle() );
		m_bRich = false;
		m_nTypingStyle = -1;
		m_psHighlighter = NULL;
		m_psTheme = NULL;
		m_nHlValid = 0;
		_UpdateFontMetrics();
		m_cParas.push_back( std::unique_ptr<Paragraph>( new Paragraph() ) );
		_Rebuild();
	}

	~Private()
	{
		PangoLocker cLock;

		for( size_t i = 0; i < m_cParas.size(); ++i )
			_DropCaches( m_cParas[i].get() );
		pango_font_description_free( m_psFont );
		g_object_unref( m_psContext );
	}

	// --- Font metrics, for height estimates -----------------------------

	void _UpdateFontMetrics()
	{
		PangoFontMetrics* psMetrics = pango_context_get_metrics( m_psContext, m_psFont, NULL );
		m_vLineHeight = ( double )( pango_font_metrics_get_ascent( psMetrics ) + pango_font_metrics_get_descent( psMetrics ) ) / PANGO_SCALE;
		m_vCharWidth = ( double )pango_font_metrics_get_approximate_char_width( psMetrics ) / PANGO_SCALE;
		pango_font_metrics_unref( psMetrics );
		if( m_vLineHeight <= 0.0 )
			m_vLineHeight = 16.0;
		if( m_vCharWidth <= 0.0 )
			m_vCharWidth = 8.0;
	}

	// A heading's size and padding and a list's or quote's indent count, as
	// in _Layout(): a too-low estimate hides the scroll bar of a text that
	// doesn't fit
	double _EstimateHeight( const Paragraph* p ) const
	{
		const ParagraphStyle& ps = p->sStyle;
		bool bHeading = ps.nHeading >= 1 && ps.nHeading <= 6;
		double vScale = bHeading ? g_avHeadingScale[ps.nHeading - 1] : 1.0;
		double vPad = bHeading ? floor( m_vLineHeight * 0.6 ) + floor( m_vLineHeight * 0.25 ) : 0.0;
		double vLine = m_vLineHeight * vScale;
		if( m_vWidth <= 0.0 || p->cText.empty() )
			return vLine + vPad;
		double vWidth = std::max( m_vCharWidth, m_vWidth - _IndentOf( ps ) );
		double vChars = ( double )g_utf8_strlen( p->cText.c_str(), p->cText.size() );
		double vLines = ceil( vChars * m_vCharWidth * vScale / vWidth );
		return vLine * std::max( 1.0, vLines ) + vPad;
	}

	// --- Structure ----------------------------------------------------

	// After paragraphs were added or removed: indices and offsets.  O(n),
	// but only copies: heights are estimated once, when a paragraph is made.
	void _Rebuild()
	{
		std::vector<double> cHeights( m_cParas.size() );
		for( size_t i = 0; i < m_cParas.size(); ++i )
		{
			Paragraph* p = m_cParas[i].get();
			p->nIndex = ( int )i;
			if( p->vHeight <= 0.0 )
				p->vHeight = _EstimateHeight( p );
			cHeights[i] = p->vHeight;
		}
		m_cOffsets.Rebuild( cHeights );
	}

	// The text changed: the old height stays as the estimate until the
	// paragraph is laid out again
	void _Touched( Paragraph* p )
	{
		p->nTextGen = m_nNextTextGen++;
		p->bAttrsValid = false;
		p->bHeightExact = false;
		// Its tokens, and those after it whose start state changes
		m_nHlValid = std::min( m_nHlValid, ( size_t )p->nIndex );
	}

	void _DropStrip( Paragraph* p )
	{
		if( p->psStrip != NULL )
		{
			cairo_surface_destroy( p->psStrip );
			p->psStrip = NULL;
			m_nStripBytes -= p->nStripBytes;
			p->nStripBytes = 0;
		}
	}

	void _DropCaches( Paragraph* p )
	{
		_DropStrip( p );
		if( p->psLayout != NULL )
		{
			g_object_unref( p->psLayout );
			p->psLayout = NULL;
		}
		if( p->bInLru )
		{
			m_cLru.erase( p->cLru );
			p->bInLru = false;
		}
	}

	void _UseInLru( Paragraph* p )
	{
		if( p->bInLru )
			m_cLru.splice( m_cLru.begin(), m_cLru, p->cLru );
		else
		{
			m_cLru.push_front( p );
			p->cLru = m_cLru.begin();
			p->bInLru = true;
		}
	}

	// Drop the oldest layouts and strips outside the viewport's margin
	void _Trim()
	{
		if( m_cLru.size() <= m_nMaxLayouts && m_nStripBytes <= m_nMaxStripBytes )
			return;
		int nFirst = 0, nLast = -1;
		if( m_vViewHeight > 0.0 )
		{
			nFirst = ( int )m_cOffsets.Find( m_vViewTop - m_vViewHeight );
			nLast = ( int )m_cOffsets.Find( m_vViewTop + 2.0 * m_vViewHeight );
		}
		nFirst = std::max( 0, nFirst - ( int )MIN_KEPT / 2 );
		nLast = nLast + ( int )MIN_KEPT / 2;

		std::list<Paragraph*>::iterator i = m_cLru.end();
		while( i != m_cLru.begin() && ( m_cLru.size() > m_nMaxLayouts || m_nStripBytes > m_nMaxStripBytes ) )
		{
			--i;
			Paragraph* p = *i;
			if( p->nIndex >= nFirst && p->nIndex <= nLast )
				continue;
			if( m_cLru.size() > m_nMaxLayouts )
			{
				std::list<Paragraph*>::iterator iNext = i;
				++iNext;
				_DropCaches( p );	// erases i
				i = iNext;
				m_sStats.nEvictions++;
			}
			else
			{
				_DropStrip( p );
			}
		}
	}

	// --- Layout -------------------------------------------------------

	PangoLayout* _Layout( Paragraph* p )
	{
		_EnsureTokens( p->nIndex );
		uint32_t nEdges = _CodeEdges( p );
		if( p->psLayout != NULL && p->nLayoutGen == m_nLayoutGen && p->nLayoutTextGen == p->nTextGen && p->nCodeEdges == nEdges )
		{
			m_sStats.nLayoutHits++;
			_UseInLru( p );
			return p->psLayout;
		}
		uint64_t nStart = now_micros();
		if( p->psLayout == NULL )
		{
			p->psLayout = pango_layout_new( m_psContext );
		}
		if( m_nMaskChar != 0 )
		{
			char zChar[8];
			int nLen = g_unichar_to_utf8( m_nMaskChar, zChar );
			// One mask character per character, so byte offsets map 1:1 by index
			long nChars = g_utf8_strlen( p->cText.c_str(), p->cText.size() );
			std::string cMasked;
			for( long i = 0; i < nChars; ++i )
				cMasked.append( zChar, nLen );
			pango_layout_set_text( p->psLayout, cMasked.c_str(), cMasked.size() );
		}
		else
		{
			pango_layout_set_text( p->psLayout, p->cText.c_str(), p->cText.size() );
		}
		const ParagraphStyle& ps = p->sStyle;
		p->vX = _IndentOf( ps );
		double vRight = ps.bCode && m_bRich ? CODE_INSET : 0.0;
		double vWidth = m_vWidth > 0.0 ? std::max( 1.0, m_vWidth - p->vX - vRight ) : -1.0;
		pango_layout_set_font_description( p->psLayout, m_psFont );
		pango_layout_set_width( p->psLayout, vWidth > 0.0 ? ( int )( vWidth * PANGO_SCALE ) : -1 );
		pango_layout_set_wrap( p->psLayout, PANGO_WRAP_WORD_CHAR );
		pango_layout_set_alignment( p->psLayout, ( PangoAlignment )( ps.nAlignment >= 0 ? ps.nAlignment : m_nAlignment ) );
		pango_layout_set_justify( p->psLayout, ps.bJustify );
		pango_layout_set_auto_dir( p->psLayout, TRUE );
		pango_layout_set_single_paragraph_mode( p->psLayout, TRUE );
		if( m_nTabSpaces > 0 )
		{
			PangoTabArray* psTabs = pango_tab_array_new_with_positions( 1, TRUE, PANGO_TAB_LEFT, ( int )( m_vCharWidth * m_nTabSpaces + 0.5 ) );
			pango_layout_set_tabs( p->psLayout, psTabs );
			pango_tab_array_free( psTabs );
		}
		else
			pango_layout_set_tabs( p->psLayout, NULL );
		_SetAttributes( p );
		bool bHeading = ps.nHeading >= 1 && ps.nHeading <= 6;
		p->vPadTop = bHeading ? floor( m_vLineHeight * 0.6 ) : ( nEdges & 1 ) ? CODE_PAD : 0.0;
		p->vPadBottom = bHeading ? floor( m_vLineHeight * 0.25 ) : ( nEdges & 2 ) ? CODE_PAD : 0.0;
		p->nCodeEdges = nEdges;

		PangoRectangle sLogical;
		pango_layout_get_extents( p->psLayout, NULL, &sLogical );
		p->vHeight = ( double )sLogical.height / PANGO_SCALE + p->vPadTop + p->vPadBottom;
		p->vWidth = p->vX + ( double )( sLogical.x + sLogical.width ) / PANGO_SCALE;
		p->bHeightExact = true;
		p->nLayoutGen = m_nLayoutGen;
		p->nLayoutTextGen = p->nTextGen;
		m_cOffsets.Set( p->nIndex, p->vHeight );
		_UseInLru( p );

		m_sStats.nLayoutMisses++;
		m_sStats.nLayoutMicros += now_micros() - nStart;
		return p->psLayout;
	}

	// --- Rich text layout --------------------------------------------

	double _IndentOf( const ParagraphStyle& ps ) const
	{
		int nLevels = ps.nIndent + ( ps.nList != ParagraphStyle::LIST_NONE ? 1 : 0 ) + ( ps.bQuote ? 1 : 0 );
		return nLevels * ( double )TextEngine::INDENT_STEP + ( ps.bCode && m_bRich ? CODE_INSET : 0.0 );
	}

	// --- Code blocks and syntax highlighting -------------------------

	// Whether a paragraph starts (1) or ends (2) a code block: those get
	// the block's padding
	uint32_t _CodeEdges( const Paragraph* p ) const
	{
		if( !m_bRich || !p->sStyle.bCode )
			return 0;
		size_t i = p->nIndex;
		uint32_t n = 0;
		if( i == 0 || !m_cParas[i - 1]->sStyle.bCode )
			n |= 1;
		if( i + 1 >= m_cParas.size() || !m_cParas[i + 1]->sStyle.bCode )
			n |= 2;
		return n;
	}

	const TextHighlighter* _HighlighterOf( const Paragraph* p ) const
	{
		if( m_nMaskChar != 0 )
			return NULL;
		if( m_psHighlighter != NULL )
			return m_psHighlighter;
		if( m_bRich && p->sStyle.bCode && !p->sStyle.cLanguage.empty() )
			return TextHighlighter::Find( p->sStyle.cLanguage );
		return NULL;
	}

	const TextHighlightTheme& _Theme() const
	{
		if( m_psTheme != NULL )
			return *m_psTheme;
		return m_bLightText ? TextHighlightTheme::Dark() : TextHighlightTheme::Light();
	}

	// Brings the tokens of paragraphs up to nLast up to date.  A line is
	// parsed again only if its text or its start state (the line before's
	// end state) changed; a laid-out line whose tokens changed gets its
	// attributes again.
	void _EnsureTokens( size_t nLast )
	{
		if( m_psHighlighter == NULL && !m_bRich )
			return;	// plain text: nothing to highlight
		nLast = std::min( nLast, m_cParas.size() - 1 );
		for( size_t i = m_nHlValid; i <= nLast; ++i )
		{
			Paragraph* p = m_cParas[i].get();
			const TextHighlighter* h = _HighlighterOf( p );
			uint32_t nIn = 0;
			if( h != NULL && i > 0 && m_cParas[i - 1]->psHighlighter == h )
				nIn = m_cParas[i - 1]->nHlOut;
			if( h == p->psHighlighter && ( h == NULL || ( p->nHlTextGen == p->nTextGen && p->nHlIn == nIn ) ) )
				continue;
			std::vector<uint8_t> cOld;
			cOld.swap( p->cTokens );
			uint32_t nOut = 0;
			if( h != NULL )
			{
				p->cTokens.resize( p->cText.size() );
				nOut = h->Parse( p->cText.data(), p->cText.size(), p->cTokens.data(), nIn );
			}
			p->psHighlighter = h;
			p->nHlIn = nIn;
			p->nHlOut = nOut;
			p->nHlTextGen = p->nTextGen;
			// A laid-out paragraph whose text didn't change: colours only
			if( cOld != p->cTokens && p->psLayout != NULL && p->nLayoutTextGen == p->nTextGen && p->nLayoutGen == m_nLayoutGen )
			{
				_SetAttributes( p );
				_DropStrip( p );
			}
		}
		m_nHlValid = std::max( m_nHlValid, nLast + 1 );
	}

	// Ligatures off: code reads character by character
	static PangoAttribute* _NoLigatures()
	{
		return pango_attr_font_features_new( "liga=0, clig=0, dlig=0, calt=0" );
	}

	static void _Insert( PangoAttrList* psList, PangoAttribute* psAttr, int nStart, int nEnd )
	{
		psAttr->start_index = nStart;
		psAttr->end_index = nEnd;
		pango_attr_list_insert( psList, psAttr );
	}

	static guint16 _C16( double v )
	{
		return ( guint16 )( std::max( 0.0, std::min( 1.0, v ) ) * 65535.0 + 0.5 );
	}

	// The paragraph's Pango attributes: its heading and its style runs
	void _SetAttributes( Paragraph* p )
	{
		const ParagraphStyle& ps = p->sStyle;
		bool bHeading = ps.nHeading >= 1 && ps.nHeading <= 6;
		bool bTokens = !p->cTokens.empty() && m_nMaskChar == 0;
		bool bRich = m_bRich && m_nMaskChar == 0 && ( bHeading || ps.bCode || !p->cStyles.empty() );
		bool bNoLigatures = !m_bLigatures && m_nMaskChar == 0;
		if( !bTokens && !bRich && !bNoLigatures )
		{
			pango_layout_set_attributes( p->psLayout, NULL );
			return;
		}
		PangoAttrList* psList = pango_attr_list_new();
		int nLen = p->cText.size();
		if( bNoLigatures || ( ps.bCode && bRich ) )
			_Insert( psList, _NoLigatures(), 0, G_MAXINT );
		if( ps.bCode && bRich )
			_Insert( psList, pango_attr_family_new( "Monospace" ), 0, G_MAXINT );
		// Token colours first: a character style's own colour wins
		if( bTokens )
		{
			const TextHighlightTheme& sTheme = _Theme();
			int nTokens = std::min( nLen, ( int )p->cTokens.size() );
			for( int i = 0; i < nTokens; )
			{
				int nKind = p->cTokens[i];
				int j = i + 1;
				while( j < nTokens && p->cTokens[j] == nKind )
					j++;
				if( nKind > TOKEN_TEXT && nKind < TOKEN_COUNT )
				{
					const TextTokenStyle& t = sTheme.asTokens[nKind];
					if( t.bColour )
						_Insert( psList, pango_attr_foreground_new( _C16( t.sColour.r ), _C16( t.sColour.g ), _C16( t.sColour.b ) ), i, j );
					if( t.bItalic )
						_Insert( psList, pango_attr_style_new( PANGO_STYLE_ITALIC ), i, j );
					if( t.bBold )
						_Insert( psList, pango_attr_weight_new( PANGO_WEIGHT_BOLD ), i, j );
				}
				i = j;
			}
		}
		if( !bRich )
		{
			pango_layout_set_attributes( p->psLayout, psList );
			pango_attr_list_unref( psList );
			return;
		}
		if( bHeading )
		{
			_Insert( psList, pango_attr_scale_new( g_avHeadingScale[ps.nHeading - 1] ), 0, G_MAXINT );
			_Insert( psList, pango_attr_weight_new( PANGO_WEIGHT_BOLD ), 0, G_MAXINT );
		}
		int nSize = pango_font_description_get_size( m_psFont );
		if( nSize <= 0 )
			nSize = 10 * PANGO_SCALE;
		for( int i = 0; i < ( int )p->cStyles.size(); )
		{
			int nStyle = p->cStyles[i];
			int j = i + 1;
			while( j < nLen && p->cStyles[j] == nStyle )
				j++;
			if( nStyle != 0 && nStyle < ( int )m_cStyleTable.size() )
			{
				const TextStyle& t = m_cStyleTable[nStyle];
				if( t.Has( TextStyle::BOLD ) )
					_Insert( psList, pango_attr_weight_new( PANGO_WEIGHT_BOLD ), i, j );
				if( t.Has( TextStyle::ITALIC ) )
					_Insert( psList, pango_attr_style_new( PANGO_STYLE_ITALIC ), i, j );
				if( t.Has( TextStyle::UNDERLINE ) || !t.cLink.empty() )
					_Insert( psList, pango_attr_underline_new( PANGO_UNDERLINE_SINGLE ), i, j );
				if( t.Has( TextStyle::STRIKETHROUGH ) )
					_Insert( psList, pango_attr_strikethrough_new( TRUE ), i, j );
				if( t.Has( TextStyle::MONOSPACE ) )
				{
					_Insert( psList, pango_attr_family_new( "Monospace" ), i, j );
					_Insert( psList, _NoLigatures(), i, j );
				}
				else if( !t.cFamily.empty() )
					_Insert( psList, pango_attr_family_new( t.cFamily.c_str() ), i, j );
				double vScale = t.vScale;
				if( t.Has( TextStyle::SUPERSCRIPT ) || t.Has( TextStyle::SUBSCRIPT ) )
				{
					vScale *= 0.7;
					int nRise = t.Has( TextStyle::SUPERSCRIPT ) ? nSize * 35 / 100 : -nSize * 20 / 100;
					_Insert( psList, pango_attr_rise_new( nRise ), i, j );
				}
				if( vScale != 1.0 )
					_Insert( psList, pango_attr_scale_new( vScale ), i, j );
				if( t.bForeground )
					_Insert( psList, pango_attr_foreground_new( _C16( t.sForeground.r ), _C16( t.sForeground.g ), _C16( t.sForeground.b ) ), i, j );
				else if( !t.cLink.empty() && m_bLightText )
					_Insert( psList, pango_attr_foreground_new( 0x7c7c, 0xb0b0, 0xffff ), i, j );
				else if( !t.cLink.empty() )
					_Insert( psList, pango_attr_foreground_new( 0x1a1a, 0x6060, 0xc8c8 ), i, j );
				if( t.bBackground )
				{
					_Insert( psList, pango_attr_background_new( _C16( t.sBackground.r ), _C16( t.sBackground.g ), _C16( t.sBackground.b ) ), i, j );
					// Highlighted text without a colour of its own: black or
					// white, whichever reads on the highlight (a dark theme's
					// light text doesn't, on yellow)
					if( !t.bForeground && t.cLink.empty() )
					{
						bool bLightBack = 0.299 * t.sBackground.r + 0.587 * t.sBackground.g + 0.114 * t.sBackground.b > 0.5;
						guint16 n = bLightBack ? 0 : 0xffff;
						_Insert( psList, pango_attr_foreground_new( n, n, n ), i, j );
					}
				}
			}
			i = j;
		}
		pango_layout_set_attributes( p->psLayout, psList );
		pango_attr_list_unref( psList );
	}

	// --- Rich text edits (no undo) -------------------------------------

	void _EnsureStyles( Paragraph* p )
	{
		if( p->cStyles.size() != p->cText.size() )
			p->cStyles.assign( p->cText.size(), 0 );
	}

	int _StyleAt( const TextPos& cPos ) const
	{
		if( !m_bRich )
			return 0;
		TextPos c = _Clamp( cPos );
		const Paragraph* p = m_cParas[c.nParagraph].get();
		if( p->cText.empty() )
		{
			// An empty paragraph: carry on from the one before
			if( c.nParagraph > 0 )
			{
				const Paragraph* q = m_cParas[c.nParagraph - 1].get();
				return q->cStyles.empty() || q->cText.empty() ? 0 : q->cStyles.back();
			}
			return 0;
		}
		if( p->cStyles.empty() )
			return 0;
		return c.nOffset > 0 ? p->cStyles[c.nOffset - 1] : p->cStyles[0];
	}

	// Per byte of _GetText( a, b ), '\n' as 0
	std::vector<uint16_t> _GetStyles( const TextPos& a, const TextPos& b ) const
	{
		std::vector<uint16_t> r;
		if( !m_bRich )
			return r;
		for( int n = a.nParagraph; n <= b.nParagraph; ++n )
		{
			const Paragraph* p = m_cParas[n].get();
			int s = n == a.nParagraph ? a.nOffset : 0;
			int e = n == b.nParagraph ? b.nOffset : p->cText.size();
			if( n > a.nParagraph )
				r.push_back( 0 );
			if( p->cStyles.empty() )
				r.insert( r.end(), e - s, 0 );
			else
				r.insert( r.end(), p->cStyles.begin() + s, p->cStyles.begin() + e );
		}
		return r;
	}

	// The styles of the paragraphs after a, up to b's
	std::vector<ParagraphStyle> _GetParas( const TextPos& a, const TextPos& b ) const
	{
		std::vector<ParagraphStyle> r;
		if( !m_bRich )
			return r;
		for( int n = a.nParagraph + 1; n <= b.nParagraph; ++n )
			r.push_back( m_cParas[n]->sStyle );
		return r;
	}

	// Set the styles of the text at cPos (cText says where the paragraphs break)
	void _SetStylesRaw( const TextPos& cPos, const std::string& cText, const std::vector<uint16_t>& cStyles )
	{
		int n = cPos.nParagraph, nOff = cPos.nOffset;
		Paragraph* p = m_cParas[n].get();
		_EnsureStyles( p );
		for( size_t i = 0; i < cText.size(); ++i )
		{
			if( cText[i] == '\n' )
			{
				_Touched( p );
				p = m_cParas[++n].get();
				_EnsureStyles( p );
				nOff = 0;
				continue;
			}
			p->cStyles[nOff++] = i < cStyles.size() ? cStyles[i] : 0;
		}
		_Touched( p );
		m_nGeneration++;
	}

	void _SetParasRaw( int nFirst, const std::vector<ParagraphStyle>& cStyles )
	{
		for( size_t i = 0; i < cStyles.size() && nFirst + i < m_cParas.size(); ++i )
		{
			Paragraph* p = m_cParas[nFirst + i].get();
			p->sStyle = cStyles[i];
			_Touched( p );
		}
		m_nGeneration++;
	}

	// Byte offset in the layout's text for a byte offset in the paragraph
	// (they differ only with a mask character)
	int _ToLayout( const Paragraph* p, int nOffset ) const
	{
		if( m_nMaskChar == 0 )
			return nOffset;
		char zChar[8];
		int nLen = g_unichar_to_utf8( m_nMaskChar, zChar );
		return ( int )g_utf8_pointer_to_offset( p->cText.c_str(), p->cText.c_str() + nOffset ) * nLen;
	}
	int _FromLayout( const Paragraph* p, int nIndex ) const
	{
		if( m_nMaskChar == 0 )
			return nIndex;
		char zChar[8];
		int nLen = g_unichar_to_utf8( m_nMaskChar, zChar );
		long nChar = nIndex / nLen;
		return ( int )( g_utf8_offset_to_pointer( p->cText.c_str(), nChar ) - p->cText.c_str() );
	}

	// --- Boundaries ---------------------------------------------------

	const std::vector<PangoLogAttr>& _Attrs( Paragraph* p )
	{
		if( !p->bAttrsValid || p->nAttrsGen != p->nTextGen )
		{
			long nChars = g_utf8_strlen( p->cText.c_str(), p->cText.size() );
			p->cAttrs.resize( nChars + 1 );
			pango_get_log_attrs( p->cText.c_str(), p->cText.size(), -1, pango_language_get_default(), &p->cAttrs[0], nChars + 1 );
			p->nAttrsGen = p->nTextGen;
			p->bAttrsValid = true;
		}
		return p->cAttrs;
	}
	long _CharIndex( const Paragraph* p, int nOffset ) const
	{
		return g_utf8_pointer_to_offset( p->cText.c_str(), p->cText.c_str() + nOffset );
	}
	int _ByteOffset( const Paragraph* p, long nChar ) const
	{
		return ( int )( g_utf8_offset_to_pointer( p->cText.c_str(), nChar ) - p->cText.c_str() );
	}

	TextPos _Clamp( const TextPos& c ) const
	{
		TextPos r = c;
		if( r.nParagraph < 0 )
			return TextPos( 0, 0 );
		if( r.nParagraph >= ( int )m_cParas.size() )
		{
			r.nParagraph = m_cParas.size() - 1;
			r.nOffset = m_cParas.back()->cText.size();
			return r;
		}
		const std::string& s = m_cParas[r.nParagraph]->cText;
		if( r.nOffset < 0 )
			r.nOffset = 0;
		if( r.nOffset > ( int )s.size() )
			r.nOffset = s.size();
		// Back to the start of a UTF-8 character
		while( r.nOffset > 0 && r.nOffset < ( int )s.size() && ( ( unsigned char )s[r.nOffset] & 0xc0 ) == 0x80 )
			r.nOffset--;
		return r;
	}

	TextPos _NextCursor( const TextPos& c )
	{
		Paragraph* p = m_cParas[c.nParagraph].get();
		if( c.nOffset >= ( int )p->cText.size() )
		{
			if( c.nParagraph + 1 < ( int )m_cParas.size() )
				return TextPos( c.nParagraph + 1, 0 );
			return c;
		}
		const std::vector<PangoLogAttr>& a = _Attrs( p );
		long i = _CharIndex( p, c.nOffset ) + 1;
		while( i < ( long )a.size() - 1 && !a[i].is_cursor_position )
			i++;
		return TextPos( c.nParagraph, _ByteOffset( p, i ) );
	}

	TextPos _PrevCursor( const TextPos& c )
	{
		Paragraph* p = m_cParas[c.nParagraph].get();
		if( c.nOffset <= 0 )
		{
			if( c.nParagraph > 0 )
				return TextPos( c.nParagraph - 1, m_cParas[c.nParagraph - 1]->cText.size() );
			return c;
		}
		const std::vector<PangoLogAttr>& a = _Attrs( p );
		long i = _CharIndex( p, c.nOffset ) - 1;
		while( i > 0 && !a[i].is_cursor_position )
			i--;
		return TextPos( c.nParagraph, _ByteOffset( p, i ) );
	}

	TextPos _NextWordEnd( const TextPos& c )
	{
		Paragraph* p = m_cParas[c.nParagraph].get();
		const std::vector<PangoLogAttr>& a = _Attrs( p );
		long n = a.size() - 1;
		long i = _CharIndex( p, c.nOffset );
		if( i >= n )
		{
			if( c.nParagraph + 1 < ( int )m_cParas.size() )
				return _NextWordEnd( TextPos( c.nParagraph + 1, 0 ) );
			return c;
		}
		for( ++i; i < n && !a[i].is_word_end; ++i )
			;
		return TextPos( c.nParagraph, _ByteOffset( p, i ) );
	}

	TextPos _PrevWordStart( const TextPos& c )
	{
		Paragraph* p = m_cParas[c.nParagraph].get();
		const std::vector<PangoLogAttr>& a = _Attrs( p );
		long i = _CharIndex( p, c.nOffset );
		if( i <= 0 )
		{
			if( c.nParagraph > 0 )
			{
				TextPos cEnd( c.nParagraph - 1, m_cParas[c.nParagraph - 1]->cText.size() );
				return _PrevWordStart( cEnd );
			}
			return c;
		}
		for( --i; i > 0 && !a[i].is_word_start; --i )
			;
		return TextPos( c.nParagraph, _ByteOffset( p, i ) );
	}

	// --- Raw edits (no undo) --------------------------------------------

	std::string _Normalize( const std::string& cIn ) const
	{
		std::string c;
		if( !g_utf8_validate( cIn.c_str(), cIn.size(), NULL ) )
		{
			gchar* pz = g_utf8_make_valid( cIn.c_str(), cIn.size() );
			c = pz;
			g_free( pz );
		}
		else
			c = cIn;
		std::string r;
		r.reserve( c.size() );
		for( size_t i = 0; i < c.size(); ++i )
		{
			char ch = c[i];
			if( ch == '\r' )
			{
				if( i + 1 < c.size() && c[i + 1] == '\n' )
					continue;
				ch = '\n';
			}
			if( ch == '\n' && m_bSingleLine )
				ch = ' ';
			r += ch;
		}
		return r;
	}

	// pcStyles: one per byte of cText (NULL: nFill, or the style at cPos
	// if nFill < 0); pcParas: the style of each paragraph a '\n' starts
	// (NULL: the split paragraph's, but body text after a heading's end)
	TextPos _InsertRaw( const TextPos& cPos, const std::string& cText, const std::vector<uint16_t>* pcStyles = NULL,
			    const std::vector<ParagraphStyle>* pcParas = NULL, int nFill = -1 )
	{
		Paragraph* p = m_cParas[cPos.nParagraph].get();
		std::vector<uint16_t> cIns;
		if( m_bRich )
		{
			if( pcStyles != NULL && !pcStyles->empty() )
				cIns = *pcStyles;
			else
				cIns.assign( cText.size(), pcStyles != NULL ? 0 : nFill >= 0 ? nFill : _StyleAt( cPos ) );
			cIns.resize( cText.size(), 0 );
			_EnsureStyles( p );
		}
		size_t nNl = cText.find( '\n' );
		if( nNl == std::string::npos )
		{
			p->cText.insert( cPos.nOffset, cText );
			if( m_bRich )
				p->cStyles.insert( p->cStyles.begin() + cPos.nOffset, cIns.begin(), cIns.end() );
			_Touched( p );
			m_nGeneration++;
			return TextPos( cPos.nParagraph, cPos.nOffset + cText.size() );
		}
		std::string cTail = p->cText.substr( cPos.nOffset );
		std::vector<uint16_t> cTailStyles;
		if( m_bRich )
		{
			cTailStyles.assign( p->cStyles.begin() + cPos.nOffset, p->cStyles.end() );
			p->cStyles.erase( p->cStyles.begin() + cPos.nOffset, p->cStyles.end() );
			p->cStyles.insert( p->cStyles.end(), cIns.begin(), cIns.begin() + nNl );
		}
		p->cText.erase( cPos.nOffset );
		p->cText += cText.substr( 0, nNl );
		_Touched( p );

		ParagraphStyle sNewStyle = p->sStyle;
		if( cTail.empty() && sNewStyle.nHeading != 0 )
			sNewStyle.nHeading = 0;
		std::vector<std::unique_ptr<Paragraph>> cNew;
		size_t nStart = nNl + 1;
		for( ;; )
		{
			size_t nEnd = cText.find( '\n', nStart );
			std::string cLine = cText.substr( nStart, nEnd == std::string::npos ? std::string::npos : nEnd - nStart );
			cNew.push_back( std::unique_ptr<Paragraph>( new Paragraph( cLine ) ) );
			cNew.back()->nTextGen = m_nNextTextGen++;
			if( m_bRich )
			{
				size_t k = cNew.size() - 1;
				cNew.back()->sStyle = pcParas != NULL && k < pcParas->size() ? ( *pcParas )[k] : sNewStyle;
				cNew.back()->cStyles.assign( cIns.begin() + nStart, cIns.begin() + nStart + cLine.size() );
			}
			if( nEnd == std::string::npos )
				break;
			nStart = nEnd + 1;
		}
		TextPos cEnd( cPos.nParagraph + cNew.size(), cNew.back()->cText.size() );
		cNew.back()->cText += cTail;
		if( m_bRich )
			cNew.back()->cStyles.insert( cNew.back()->cStyles.end(), cTailStyles.begin(), cTailStyles.end() );
		m_cParas.insert( m_cParas.begin() + cPos.nParagraph + 1,
				 std::make_move_iterator( cNew.begin() ), std::make_move_iterator( cNew.end() ) );
		_Rebuild();
		m_nGeneration++;
		return cEnd;
	}

	std::string _GetText( const TextPos& a, const TextPos& b ) const
	{
		if( a.nParagraph == b.nParagraph )
			return m_cParas[a.nParagraph]->cText.substr( a.nOffset, b.nOffset - a.nOffset );
		std::string r = m_cParas[a.nParagraph]->cText.substr( a.nOffset );
		for( int i = a.nParagraph + 1; i < b.nParagraph; ++i )
		{
			r += '\n';
			r += m_cParas[i]->cText;
		}
		r += '\n';
		r += m_cParas[b.nParagraph]->cText.substr( 0, b.nOffset );
		return r;
	}

	void _DeleteRaw( const TextPos& a, const TextPos& b )
	{
		if( a == b )
			return;
		Paragraph* p = m_cParas[a.nParagraph].get();
		if( a.nParagraph == b.nParagraph )
		{
			if( !p->cStyles.empty() )
				p->cStyles.erase( p->cStyles.begin() + a.nOffset, p->cStyles.begin() + b.nOffset );
			p->cText.erase( a.nOffset, b.nOffset - a.nOffset );
			_Touched( p );
			m_nGeneration++;
			return;
		}
		Paragraph* q = m_cParas[b.nParagraph].get();
		if( !p->cStyles.empty() || !q->cStyles.empty() )
		{
			_EnsureStyles( p );
			_EnsureStyles( q );
			p->cStyles.erase( p->cStyles.begin() + a.nOffset, p->cStyles.end() );
			p->cStyles.insert( p->cStyles.end(), q->cStyles.begin() + b.nOffset, q->cStyles.end() );
		}
		p->cText.erase( a.nOffset );
		p->cText += q->cText.substr( b.nOffset );
		_Touched( p );
		for( int i = a.nParagraph + 1; i <= b.nParagraph; ++i )
			_DropCaches( m_cParas[i].get() );
		m_cParas.erase( m_cParas.begin() + a.nParagraph + 1, m_cParas.begin() + b.nParagraph + 1 );
		_Rebuild();
		m_nGeneration++;
	}

	// The end of cText inserted at cPos, without inserting it
	static TextPos _EndOf( const TextPos& cPos, const std::string& cText )
	{
		size_t nLast = cText.rfind( '\n' );
		if( nLast == std::string::npos )
			return TextPos( cPos.nParagraph, cPos.nOffset + cText.size() );
		int nLines = std::count( cText.begin(), cText.end(), '\n' );
		return TextPos( cPos.nParagraph + nLines, cText.size() - nLast - 1 );
	}

	// --- Undo -----------------------------------------------------------

	void _Record( const EditOp& sOp, EditKind eKind, const TextPos& cCaretBefore, const TextPos& cAnchorBefore )
	{
		m_cRedo.clear();
		m_nTypingStyle = -1;
		if( m_bCanCoalesce && eKind != EDIT_OTHER && !m_cUndo.empty() && m_cUndo.back().eKind == eKind &&
		    m_cUndo.back().cOps.back().eType == OP_TEXT && sOp.eType == OP_TEXT &&
		    m_cUndo.back().cOps.back().cStyles.size() == m_cUndo.back().cOps.back().cText.size() * ( m_bRich ? 1 : 0 ) &&
		    sOp.cStyles.size() == sOp.cText.size() * ( m_bRich ? 1 : 0 ) )
		{
			UndoStep& sLast = m_cUndo.back();
			EditOp& sPrev = sLast.cOps.back();
			bool bJoin = false;
			if( eKind == EDIT_TYPING && sPrev.bInsert && sOp.bInsert )
			{
				// Adjacent, and not starting a new word after a space
				bJoin = _EndOf( sPrev.cPos, sPrev.cText ) == sOp.cPos &&
					!( is_space_text( sPrev.cText ) && !is_space_text( sOp.cText ) );
				if( bJoin )
				{
					sPrev.cText += sOp.cText;
					sPrev.cStyles.insert( sPrev.cStyles.end(), sOp.cStyles.begin(), sOp.cStyles.end() );
					sPrev.cParas.insert( sPrev.cParas.end(), sOp.cParas.begin(), sOp.cParas.end() );
				}
			}
			else if( eKind == EDIT_BACKSPACE && !sPrev.bInsert && !sOp.bInsert )
			{
				bJoin = _EndOf( sOp.cPos, sOp.cText ) == sPrev.cPos;
				if( bJoin )
				{
					sPrev.cText = sOp.cText + sPrev.cText;
					sPrev.cStyles.insert( sPrev.cStyles.begin(), sOp.cStyles.begin(), sOp.cStyles.end() );
					sPrev.cParas.insert( sPrev.cParas.begin(), sOp.cParas.begin(), sOp.cParas.end() );
					sPrev.cPos = sOp.cPos;
				}
			}
			else if( eKind == EDIT_DELETE && !sPrev.bInsert && !sOp.bInsert )
			{
				bJoin = sOp.cPos == sPrev.cPos;
				if( bJoin )
				{
					sPrev.cText += sOp.cText;
					sPrev.cStyles.insert( sPrev.cStyles.end(), sOp.cStyles.begin(), sOp.cStyles.end() );
					sPrev.cParas.insert( sPrev.cParas.end(), sOp.cParas.begin(), sOp.cParas.end() );
				}
			}
			if( bJoin )
			{
				sLast.cCaretAfter = m_cCaret;
				sLast.cAnchorAfter = m_cAnchor;
				return;
			}
		}
		UndoStep sStep;
		sStep.cOps.push_back( sOp );
		sStep.eKind = eKind;
		sStep.cCaretBefore = cCaretBefore;
		sStep.cAnchorBefore = cAnchorBefore;
		sStep.cCaretAfter = m_cCaret;
		sStep.cAnchorAfter = m_cAnchor;
		m_cUndo.push_back( sStep );
		if( m_nUndoLimit > 0 && ( int )m_cUndo.size() > m_nUndoLimit )
			m_cUndo.erase( m_cUndo.begin() );
		m_bCanCoalesce = ( eKind != EDIT_OTHER );
	}

	// Appends an op to the last step (a replace: delete then insert)
	void _Append( const EditOp& sOp )
	{
		m_cUndo.back().cOps.push_back( sOp );
		m_cUndo.back().cCaretAfter = m_cCaret;
		m_cUndo.back().cAnchorAfter = m_cAnchor;
	}

	void _Apply( const EditOp& sOp, bool bForward )
	{
		if( sOp.eType == OP_STYLE )
		{
			_SetStylesRaw( sOp.cPos, sOp.cText, bForward ? sOp.cNewStyles : sOp.cStyles );
			return;
		}
		if( sOp.eType == OP_PARA )
		{
			_SetParasRaw( sOp.cPos.nParagraph, bForward ? sOp.cNewParas : sOp.cParas );
			return;
		}
		bool bInsert = ( sOp.bInsert == bForward );
		if( bInsert )
			_InsertRaw( sOp.cPos, sOp.cText, &sOp.cStyles, &sOp.cParas );
		else
			_DeleteRaw( sOp.cPos, _EndOf( sOp.cPos, sOp.cText ) );
	}

	// An insert's op, with the styles it was inserted with
	EditOp _InsertOp( const TextPos& cAt, const TextPos& cEnd, const std::string& cText )
	{
		EditOp sOp;
		sOp.bInsert = true;
		sOp.cPos = cAt;
		sOp.cText = cText;
		sOp.cStyles = _GetStyles( cAt, cEnd );
		sOp.cParas = _GetParas( cAt, cEnd );
		return sOp;
	}

	// Delete a range with undo; returns false if it was empty
	bool _DeleteWithUndo( const TextRange& cRange, EditKind eKind, bool bAppend )
	{
		TextRange r = cRange.Normalized();
		if( r.IsEmpty() )
			return false;
		TextPos cCaret = m_cCaret, cAnchor = m_cAnchor;
		EditOp sOp;
		sOp.bInsert = false;
		sOp.cPos = r.cStart;
		sOp.cText = _GetText( r.cStart, r.cEnd );
		sOp.cStyles = _GetStyles( r.cStart, r.cEnd );
		sOp.cParas = _GetParas( r.cStart, r.cEnd );
		_DeleteRaw( r.cStart, r.cEnd );
		m_cCaret = m_cAnchor = r.cStart;
		if( bAppend )
			_Append( sOp );
		else
			_Record( sOp, eKind, cCaret, cAnchor );
		return true;
	}

	void _SetCaret( const TextPos& c, bool bExtend )
	{
		m_nTypingStyle = -1;
		m_cCaret = _Clamp( c );
		if( !bExtend )
			m_cAnchor = m_cCaret;
		m_bCanCoalesce = false;
	}

	// --- Geometry -------------------------------------------------------

	TextRect _CaretRect( const TextPos& cPos )
	{
		TextPos c = _Clamp( cPos );
		Paragraph* p = m_cParas[c.nParagraph].get();
		PangoLayout* psLayout = _Layout( p );
		PangoRectangle sStrong;
		pango_layout_get_cursor_pos( psLayout, _ToLayout( p, c.nOffset ), &sStrong, NULL );
		double vY = m_cOffsets.Prefix( c.nParagraph ) + p->vPadTop;
		return TextRect( p->vX + ( double )sStrong.x / PANGO_SCALE, vY + ( double )sStrong.y / PANGO_SCALE, 0.0, ( double )sStrong.height / PANGO_SCALE );
	}

	TextPos _HitTest( double vX, double vY )
	{
		if( vY < 0.0 )
			vY = 0.0;
		int nPara = m_cOffsets.Find( vY );
		Paragraph* p = m_cParas[nPara].get();
		PangoLayout* psLayout = _Layout( p );
		// Laying out may have changed the height (and the paragraph at y)
		int nAgain = m_cOffsets.Find( vY );
		if( nAgain != nPara )
		{
			nPara = nAgain;
			p = m_cParas[nPara].get();
			psLayout = _Layout( p );
		}
		double vLocalY = vY - m_cOffsets.Prefix( nPara ) - p->vPadTop;
		double vTextHeight = p->vHeight - p->vPadTop - p->vPadBottom;
		if( vLocalY >= vTextHeight )
			vLocalY = vTextHeight - 0.5;
		if( vLocalY < 0.0 )
			vLocalY = 0.0;
		int nIndex = 0, nTrailing = 0;
		pango_layout_xy_to_index( psLayout, ( int )( ( vX - p->vX ) * PANGO_SCALE ), ( int )( vLocalY * PANGO_SCALE ), &nIndex, &nTrailing );
		TextPos c( nPara, _FromLayout( p, nIndex ) );
		for( int i = 0; i < nTrailing; ++i )
		{
			TextPos n = _NextCursor( c );
			if( n.nParagraph != nPara )
				break;
			c = n;
		}
		return c;
	}

	// Line ends: the start or end of the displayed line holding cPos
	TextPos _LineEnd( const TextPos& cPos, int nDir )
	{
		Paragraph* p = m_cParas[cPos.nParagraph].get();
		PangoLayout* psLayout = _Layout( p );
		int nLine = 0, nX = 0;
		pango_layout_index_to_line_x( psLayout, _ToLayout( p, cPos.nOffset ), FALSE, &nLine, &nX );
		PangoLayoutLine* psLine = pango_layout_get_line_readonly( psLayout, nLine );
		if( psLine == NULL )
			return cPos;
		if( nDir < 0 )
			return TextPos( cPos.nParagraph, _FromLayout( p, psLine->start_index ) );
		TextPos cEnd( cPos.nParagraph, _FromLayout( p, psLine->start_index + psLine->length ) );
		// A wrapped line ends before the space it broke at
		if( nLine < pango_layout_get_line_count( psLayout ) - 1 && cEnd.nOffset > 0 )
		{
			TextPos cPrev = _PrevCursor( cEnd );
			if( cPrev.nParagraph == cPos.nParagraph && cPrev.nOffset >= _FromLayout( p, psLine->start_index ) )
				cEnd = cPrev;
		}
		return cEnd;
	}

	TextPos _Visual( const TextPos& cPos, int nDir )
	{
		Paragraph* p = m_cParas[cPos.nParagraph].get();
		PangoLayout* psLayout = _Layout( p );
		int nIndex = _ToLayout( p, cPos.nOffset ), nTrailing = 0, nNew = 0;
		pango_layout_move_cursor_visually( psLayout, TRUE, nIndex, 0, nDir, &nNew, &nTrailing );
		if( nNew < 0 )
		{
			// Off the start (in visual order): the previous paragraph's end
			if( cPos.nParagraph > 0 )
				return TextPos( cPos.nParagraph - 1, m_cParas[cPos.nParagraph - 1]->cText.size() );
			return cPos;
		}
		if( nNew == G_MAXINT )
		{
			if( cPos.nParagraph + 1 < ( int )m_cParas.size() )
				return TextPos( cPos.nParagraph + 1, 0 );
			return cPos;
		}
		TextPos c( cPos.nParagraph, _FromLayout( p, nNew ) );
		for( int i = 0; i < nTrailing; ++i )
		{
			TextPos n = _NextCursor( c );
			if( n.nParagraph != c.nParagraph )
				break;
			c = n;
		}
		return c;
	}

	// The selection's rectangles in paragraph p, in engine coordinates
	void _SelectionRects( int nPara, const TextRange& cSel, std::vector<TextRect>* pcRects )
	{
		Paragraph* p = m_cParas[nPara].get();
		if( nPara < cSel.cStart.nParagraph || nPara > cSel.cEnd.nParagraph )
			return;
		int nStart = nPara == cSel.cStart.nParagraph ? cSel.cStart.nOffset : 0;
		int nEnd = nPara == cSel.cEnd.nParagraph ? cSel.cEnd.nOffset : p->cText.size();
		bool bNewline = nPara < cSel.cEnd.nParagraph;	// the selection runs past the end
		PangoLayout* psLayout = _Layout( p );
		double vY = m_cOffsets.Prefix( nPara ) + p->vPadTop;
		double vX = p->vX;
		int nLStart = _ToLayout( p, nStart ), nLEnd = _ToLayout( p, nEnd );

		PangoLayoutIter* psIter = pango_layout_get_iter( psLayout );
		do
		{
			PangoLayoutLine* psLine = pango_layout_iter_get_line_readonly( psIter );
			PangoRectangle sLine;
			pango_layout_iter_get_line_extents( psIter, NULL, &sLine );
			int nLineStart = psLine->start_index, nLineEnd = psLine->start_index + psLine->length;
			bool bLast = pango_layout_iter_at_last_line( psIter );
			int s = std::max( nLStart, nLineStart ), e = std::min( nLEnd, nLineEnd );
			double vTop = vY + ( double )sLine.y / PANGO_SCALE, vH = ( double )sLine.height / PANGO_SCALE;
			if( s < e )
			{
				int* pnRanges = NULL;
				int nRanges = 0;
				pango_layout_line_get_x_ranges( psLine, s, e, &pnRanges, &nRanges );
				for( int i = 0; i < nRanges; ++i )
				{
					double x0 = vX + ( double )pnRanges[i * 2] / PANGO_SCALE;
					double x1 = vX + ( double )pnRanges[i * 2 + 1] / PANGO_SCALE;
					if( x1 > x0 )
						pcRects->push_back( TextRect( x0, vTop, x1 - x0, vH ) );
				}
				g_free( pnRanges );
			}
			// The newline at the end of a selected paragraph: a small block
			if( bLast && bNewline && nLEnd >= nLineEnd && nLStart <= nLineEnd )
			{
				double x = vX + ( double )( sLine.x + sLine.width ) / PANGO_SCALE;
				pcRects->push_back( TextRect( x, vTop, m_vCharWidth / 2.0, vH ) );
			}
		}
		while( pango_layout_iter_next_line( psIter ) );
		pango_layout_iter_free( psIter );
	}

	// --- Drawing --------------------------------------------------------

	void _DrawParagraph( cairo_t* cr, Paragraph* p, double vX, double vY, const TextDrawStyle& sStyle )
	{
		PangoLayout* psLayout = _Layout( p );
		uint32_t nColour = pack_colour( sStyle.sText );

		if( p->psStrip != NULL && p->nStripTextGen == p->nTextGen && p->nStripLayoutGen == m_nLayoutGen && p->nStripColour == nColour )
		{
			m_sStats.nStripHits++;
			cairo_set_source_surface( cr, p->psStrip, vX + p->vStripX, vY + p->vStripY );
			cairo_paint( cr );
			return;
		}
		_DropStrip( p );

		PangoRectangle sInk, sLogical;
		pango_layout_get_pixel_extents( psLayout, &sInk, &sLogical );
		double x0 = std::min( sInk.x, sLogical.x ) - 1, y0 = std::min( sInk.y, sLogical.y ) - 1;
		double x1 = std::max( sInk.x + sInk.width, sLogical.x + sLogical.width ) + 1;
		double y1 = std::max( sInk.y + sInk.height, sLogical.y + sLogical.height ) + 1;
		double w = ceil( x1 - x0 ), h = ceil( y1 - y0 );

		if( w <= 0 || h <= 0 || w > MAX_STRIP_SIDE || h > MAX_STRIP_SIDE || w * h > MAX_STRIP_PIXELS )
		{
			m_sStats.nDirectDraws++;
			cairo_save( cr );
			cairo_set_source_rgba( cr, sStyle.sText.r, sStyle.sText.g, sStyle.sText.b, sStyle.sText.a );
			cairo_move_to( cr, vX, vY );
			pango_cairo_show_layout( cr, psLayout );
			cairo_restore( cr );
			return;
		}

		uint64_t nStart = now_micros();
		cairo_surface_t* psStrip = cairo_surface_create_similar_image( cairo_get_target( cr ), CAIRO_FORMAT_ARGB32, ( int )w, ( int )h );
		cairo_t* psStripCr = cairo_create( psStrip );
		cairo_set_source_rgba( psStripCr, sStyle.sText.r, sStyle.sText.g, sStyle.sText.b, sStyle.sText.a );
		cairo_move_to( psStripCr, -x0, -y0 );
		pango_cairo_show_layout( psStripCr, psLayout );
		cairo_destroy( psStripCr );
		cairo_surface_flush( psStrip );

		p->psStrip = psStrip;
		p->vStripX = x0;
		p->vStripY = y0;
		p->nStripTextGen = p->nTextGen;
		p->nStripLayoutGen = m_nLayoutGen;
		p->nStripColour = nColour;
		p->nStripBytes = ( size_t )cairo_image_surface_get_stride( psStrip ) * ( size_t )h;
		m_nStripBytes += p->nStripBytes;
		m_sStats.nStripMisses++;
		m_sStats.nStripMicros += now_micros() - nStart;

		cairo_set_source_surface( cr, psStrip, vX + x0, vY + y0 );
		cairo_paint( cr );
	}

	// A list marker and a quote's bar, left of the text
	void _DrawDecorations( cairo_t* cr, int nPara, double vX, double vY, const TextDrawStyle& sStyle )
	{
		Paragraph* p = m_cParas[nPara].get();
		const ParagraphStyle& ps = p->sStyle;
		if( ps.bCode && m_bRich )
		{
			// The block's shading, rounded at its first and last line
			double x0 = vX + p->vX - CODE_INSET;
			double x1 = m_vWidth > 0.0 ? vX + m_vWidth : vX + p->vWidth + CODE_INSET;
			double y0 = vY, y1 = vY + p->vHeight;
			double rt = ( p->nCodeEdges & 1 ) ? 4.0 : 0.0, rb = ( p->nCodeEdges & 2 ) ? 4.0 : 0.0;
			cairo_new_path( cr );
			cairo_move_to( cr, x0 + rt, y0 );
			cairo_line_to( cr, x1 - rt, y0 );
			if( rt > 0.0 )
				cairo_arc( cr, x1 - rt, y0 + rt, rt, -M_PI / 2, 0 );
			cairo_line_to( cr, x1, y1 - rb );
			if( rb > 0.0 )
				cairo_arc( cr, x1 - rb, y1 - rb, rb, 0, M_PI / 2 );
			cairo_line_to( cr, x0 + rb, y1 );
			if( rb > 0.0 )
				cairo_arc( cr, x0 + rb, y1 - rb, rb, M_PI / 2, M_PI );
			cairo_line_to( cr, x0, y0 + rt );
			if( rt > 0.0 )
				cairo_arc( cr, x0 + rt, y0 + rt, rt, M_PI, 3 * M_PI / 2 );
			cairo_close_path( cr );
			cairo_set_source_rgba( cr, sStyle.sText.r, sStyle.sText.g, sStyle.sText.b, sStyle.sText.a * 0.07 );
			cairo_fill( cr );
		}
		if( ps.bQuote )
		{
			double x = vX + ps.nIndent * ( double )TextEngine::INDENT_STEP + TextEngine::INDENT_STEP / 2 - 6;
			cairo_set_source_rgba( cr, sStyle.sText.r, sStyle.sText.g, sStyle.sText.b, sStyle.sText.a * 0.35 );
			cairo_rectangle( cr, floor( x ), vY + p->vPadTop, 3.0, p->vHeight - p->vPadTop - p->vPadBottom );
			cairo_fill( cr );
		}
		if( ps.nList == ParagraphStyle::LIST_NONE )
			return;
		std::string cMarker = _ListMarker( nPara );
		PangoLayout* psMarker = pango_layout_new( m_psContext );
		pango_layout_set_font_description( psMarker, m_psFont );
		pango_layout_set_text( psMarker, cMarker.c_str(), cMarker.size() );
		PangoRectangle sLogical;
		pango_layout_get_pixel_extents( psMarker, NULL, &sLogical );
		// Right-aligned in the last indent step, on the first line's baseline
		int nBaseline = 0;
		PangoLayoutIter* psIter = pango_layout_get_iter( p->psLayout );
		nBaseline = pango_layout_iter_get_baseline( psIter );
		pango_layout_iter_free( psIter );
		psIter = pango_layout_get_iter( psMarker );
		int nMarkerBaseline = pango_layout_iter_get_baseline( psIter );
		pango_layout_iter_free( psIter );
		double x = vX + p->vX - 6.0 - sLogical.width;
		double y = vY + p->vPadTop + ( double )( nBaseline - nMarkerBaseline ) / PANGO_SCALE;
		cairo_set_source_rgba( cr, sStyle.sText.r, sStyle.sText.g, sStyle.sText.b, sStyle.sText.a );
		cairo_move_to( cr, x, y );
		pango_cairo_show_layout( cr, psMarker );
		g_object_unref( psMarker );
	}

	static gboolean _IsColour( PangoAttribute* psAttr, gpointer )
	{
		return psAttr->klass->type == PANGO_ATTR_FOREGROUND || psAttr->klass->type == PANGO_ATTR_BACKGROUND;
	}

	std::string _ListMarker( int nPara ) const
	{
		const ParagraphStyle& ps = m_cParas[nPara]->sStyle;
		if( ps.nList == ParagraphStyle::LIST_BULLET )
		{
			static const char* const apzBullets[3] = { "\xe2\x80\xa2", "\xe2\x97\xa6", "\xe2\x96\xaa" };
			return apzBullets[ps.nIndent % 3];
		}
		if( ps.nList != ParagraphStyle::LIST_NUMBER )
			return std::string();
		int nNumber = 1;
		for( int i = nPara - 1; i >= 0; --i )
		{
			const ParagraphStyle& q = m_cParas[i]->sStyle;
			if( q.nList == ParagraphStyle::LIST_NONE || q.nIndent < ps.nIndent )
				break;
			if( q.nIndent > ps.nIndent )
				continue;
			if( q.nList != ParagraphStyle::LIST_NUMBER )
				break;
			nNumber++;
		}
		char zBuf[16];
		snprintf( zBuf, sizeof( zBuf ), "%d.", nNumber );
		return zBuf;
	}

	void _Draw( cairo_t* cr, double vOX, double vOY, double vTop, double vBottom, const TextDrawStyle& sStyle )
	{
		// Links are blue on a light background and a lighter blue on a dark
		// one: a theme change sets the laid-out paragraphs' attributes again
		bool bLight = 0.299 * sStyle.sText.r + 0.587 * sStyle.sText.g + 0.114 * sStyle.sText.b > 0.5;
		if( bLight != m_bLightText )
		{
			m_bLightText = bLight;
			for( size_t i = 0; i < m_cParas.size(); ++i )
				if( m_cParas[i]->psLayout != NULL )
				{
					_SetAttributes( m_cParas[i].get() );
					_DropStrip( m_cParas[i].get() );
				}
		}
		TextRange cSel = TextRange( m_cAnchor, m_cCaret ).Normalized();
		bool bSel = sStyle.bDrawSelection && !cSel.IsEmpty();

		int nPara = m_cOffsets.Find( vTop );
		cairo_save( cr );
		for( ; nPara < ( int )m_cParas.size(); ++nPara )
		{
			Paragraph* p = m_cParas[nPara].get();
			_Layout( p );	// before reading y: may change this height
			double vY = m_cOffsets.Prefix( nPara );
			if( vY >= vBottom )
				break;
			if( vY + p->vHeight <= vTop )
				continue;

			std::vector<TextRect> cRects;
			if( bSel )
				_SelectionRects( nPara, cSel, &cRects );
			if( !cRects.empty() )
			{
				cairo_set_source_rgba( cr, sStyle.sSelectionBackground.r, sStyle.sSelectionBackground.g,
						       sStyle.sSelectionBackground.b, sStyle.sSelectionBackground.a );
				for( size_t i = 0; i < cRects.size(); ++i )
					cairo_rectangle( cr, vOX + cRects[i].x, vOY + cRects[i].y, cRects[i].w, cRects[i].h );
				cairo_fill( cr );
			}
			_DrawDecorations( cr, nPara, vOX, vOY + vY, sStyle );
			_DrawParagraph( cr, p, vOX + p->vX, vOY + vY + p->vPadTop, sStyle );
			if( !cRects.empty() )
			{
				// The selected text again, in the selection's colour
				cairo_save( cr );
				for( size_t i = 0; i < cRects.size(); ++i )
					cairo_rectangle( cr, vOX + cRects[i].x, vOY + cRects[i].y, cRects[i].w, cRects[i].h );
				cairo_clip( cr );
				cairo_set_source_rgba( cr, sStyle.sSelectionText.r, sStyle.sSelectionText.g,
						       sStyle.sSelectionText.b, sStyle.sSelectionText.a );
				cairo_move_to( cr, vOX + p->vX, vOY + vY + p->vPadTop );
				// In the selection colour: without the text's own colours
				// (code tokens, coloured text), which may not read on it
				PangoAttrList* psOwn = pango_layout_get_attributes( p->psLayout );
				if( psOwn != NULL )
				{
					pango_attr_list_ref( psOwn );
					PangoAttrList* psPlain = pango_attr_list_copy( psOwn );
					PangoAttrList* psColours = pango_attr_list_filter( psPlain, _IsColour, NULL );
					if( psColours != NULL )
						pango_attr_list_unref( psColours );
					pango_layout_set_attributes( p->psLayout, psPlain );
					pango_attr_list_unref( psPlain );
					pango_cairo_show_layout( cr, p->psLayout );
					pango_layout_set_attributes( p->psLayout, psOwn );
					pango_attr_list_unref( psOwn );
				}
				else
					pango_cairo_show_layout( cr, p->psLayout );
				cairo_restore( cr );
			}
		}
		cairo_restore( cr );
		_Trim();
	}

	void _LayoutChanged()
	{
		// Every height is an estimate again, for the new font or width
		m_nLayoutGen++;
		m_nHlValid = 0;
		for( size_t i = 0; i < m_cParas.size(); ++i )
		{
			m_cParas[i]->bHeightExact = false;
			m_cParas[i]->vHeight = _EstimateHeight( m_cParas[i].get() );
		}
		_Rebuild();
	}
};

// ===========================================================================

TextEngine::TextEngine( PangoContext* psContext )
{
	m = new Private( psContext );
}

TextEngine::~TextEngine()
{
	delete m;
}

// --- Text ------------------------------------------------------------------

void TextEngine::SetText( const std::string& cText )
{
	PangoLocker cLock;
	std::string c = m->_Normalize( cText );

	for( size_t i = 0; i < m->m_cParas.size(); ++i )
		m->_DropCaches( m->m_cParas[i].get() );
	m->m_cParas.clear();
	m->m_bRich = false;
	m->m_nTypingStyle = -1;
	m->m_nHlValid = 0;
	size_t nStart = 0;
	for( ;; )
	{
		size_t nEnd = c.find( '\n', nStart );
		m->m_cParas.push_back( std::unique_ptr<Paragraph>( new Paragraph( c.substr( nStart, nEnd == std::string::npos ? std::string::npos : nEnd - nStart ) ) ) );
		m->m_cParas.back()->nTextGen = m->m_nNextTextGen++;
		if( nEnd == std::string::npos )
			break;
		nStart = nEnd + 1;
	}
	m->_Rebuild();
	m->m_nGeneration++;
	m->m_cCaret = m->m_cAnchor = EndPos();
	m->m_vGoalX = -1.0;
	ClearUndo();
}

std::string TextEngine::GetText() const
{
	return m->_GetText( TextPos( 0, 0 ), EndPos() );
}

std::string TextEngine::GetText( const TextRange& cRange ) const
{
	TextRange r = cRange.Normalized();
	return m->_GetText( m->_Clamp( r.cStart ), m->_Clamp( r.cEnd ) );
}

int TextEngine::GetParagraphCount() const
{
	return m->m_cParas.size();
}

const std::string& TextEngine::GetParagraph( int nIndex ) const
{
	return m->m_cParas[nIndex]->cText;
}

size_t TextEngine::GetLength() const
{
	size_t n = m->m_cParas.size() - 1;
	for( size_t i = 0; i < m->m_cParas.size(); ++i )
		n += m->m_cParas[i]->cText.size();
	return n;
}

bool TextEngine::IsEmpty() const
{
	return m->m_cParas.size() == 1 && m->m_cParas[0]->cText.empty();
}

void TextEngine::SetSingleLine( bool bSingle )
{
	m->m_bSingleLine = bSingle;
}

bool TextEngine::IsSingleLine() const
{
	return m->m_bSingleLine;
}

uint64_t TextEngine::GetGeneration() const
{
	return m->m_nGeneration;
}

// --- Editing -----------------------------------------------------------

TextPos TextEngine::Insert( const TextPos& cPos, const std::string& cText )
{
	PangoLocker cLock;
	std::string c = m->_Normalize( cText );
	TextPos cAt = m->_Clamp( cPos );

	if( c.empty() )
		return cAt;
	TextPos cCaret = m->m_cCaret, cAnchor = m->m_cAnchor;
	TextPos cEnd = m->_InsertRaw( cAt, c );
	EditOp sOp = m->_InsertOp( cAt, cEnd, c );
	// Positions after the insert move with the text
	TextPos* apc[] = { &m->m_cCaret, &m->m_cAnchor };
	for( int i = 0; i < 2; ++i )
	{
		TextPos& r = *apc[i];
		if( r < cAt )
			continue;
		if( r.nParagraph == cAt.nParagraph )
			r = TextPos( cEnd.nParagraph, cEnd.nOffset + ( r.nOffset - cAt.nOffset ) );
		else
			r.nParagraph += cEnd.nParagraph - cAt.nParagraph;
	}
	m->_Record( sOp, EDIT_OTHER, cCaret, cAnchor );
	return cEnd;
}

void TextEngine::Delete( const TextRange& cRange )
{
	PangoLocker cLock;
	TextRange r( m->_Clamp( cRange.Normalized().cStart ), m->_Clamp( cRange.Normalized().cEnd ) );

	if( r.IsEmpty() )
		return;
	TextPos cCaret = m->m_cCaret, cAnchor = m->m_cAnchor;
	EditOp sOp;
	sOp.bInsert = false;
	sOp.cPos = r.cStart;
	sOp.cText = m->_GetText( r.cStart, r.cEnd );
	sOp.cStyles = m->_GetStyles( r.cStart, r.cEnd );
	sOp.cParas = m->_GetParas( r.cStart, r.cEnd );
	m->_DeleteRaw( r.cStart, r.cEnd );
	// Positions inside the range go to its start; after it, move back
	TextPos* apc[] = { &m->m_cCaret, &m->m_cAnchor };
	for( int i = 0; i < 2; ++i )
	{
		TextPos& p = *apc[i];
		if( p <= r.cStart )
			continue;
		if( p <= r.cEnd )
			p = r.cStart;
		else if( p.nParagraph == r.cEnd.nParagraph )
			p = TextPos( r.cStart.nParagraph, r.cStart.nOffset + ( p.nOffset - r.cEnd.nOffset ) );
		else
			p.nParagraph -= r.cEnd.nParagraph - r.cStart.nParagraph;
	}
	m->_Record( sOp, EDIT_OTHER, cCaret, cAnchor );
}

void TextEngine::InsertText( const std::string& cText )
{
	PangoLocker cLock;
	std::string c = m->_Normalize( cText );
	TextPos cCaret = m->m_cCaret, cAnchor = m->m_cAnchor;
	bool bCoalesce = m->m_bCanCoalesce;
	// The style typed text gets: the typing style, or the selection's
	// first character's (it is about to go), or the caret's
	int nStyle = GetInsertStyle();
	if( m->m_nTypingStyle < 0 && HasSelection() && m->m_bRich )
	{
		TextPos cFirst = GetSelection().cStart;
		const Paragraph* p = m->m_cParas[cFirst.nParagraph].get();
		if( cFirst.nOffset < ( int )p->cStyles.size() )
			nStyle = p->cStyles[cFirst.nOffset];
	}

	bool bReplaced = m->_DeleteWithUndo( TextRange( m->m_cAnchor, m->m_cCaret ), EDIT_OTHER, false );
	if( c.empty() )
		return;
	TextPos cAt = m->m_cCaret;
	TextPos cEnd = m->_InsertRaw( cAt, c, NULL, NULL, nStyle );
	m->m_cCaret = m->m_cAnchor = cEnd;
	m->m_vGoalX = -1.0;
	EditOp sOp = m->_InsertOp( cAt, cEnd, c );
	if( bReplaced )
	{
		// Typing over a selection: one step, delete then insert
		m->_Append( sOp );
		m->m_cUndo.back().cCaretBefore = cCaret;
		m->m_cUndo.back().cAnchorBefore = cAnchor;
		m->m_cUndo.back().eKind = EDIT_TYPING;
		m->m_bCanCoalesce = true;
	}
	else
	{
		m->m_bCanCoalesce = bCoalesce;
		m->_Record( sOp, EDIT_TYPING, cCaret, cAnchor );
	}
}

void TextEngine::DeleteBackward( bool bWord )
{
	PangoLocker cLock;

	m->m_vGoalX = -1.0;
	if( HasSelection() )
	{
		m->_DeleteWithUndo( TextRange( m->m_cAnchor, m->m_cCaret ), EDIT_OTHER, false );
		m->m_bCanCoalesce = false;
		return;
	}
	TextPos cFrom = bWord ? m->_PrevWordStart( m->m_cCaret ) : m->_PrevCursor( m->m_cCaret );
	m->_DeleteWithUndo( TextRange( cFrom, m->m_cCaret ), bWord ? EDIT_OTHER : EDIT_BACKSPACE, false );
}

void TextEngine::DeleteForward( bool bWord )
{
	PangoLocker cLock;

	m->m_vGoalX = -1.0;
	if( HasSelection() )
	{
		m->_DeleteWithUndo( TextRange( m->m_cAnchor, m->m_cCaret ), EDIT_OTHER, false );
		m->m_bCanCoalesce = false;
		return;
	}
	TextPos cTo = bWord ? m->_NextWordEnd( m->m_cCaret ) : m->_NextCursor( m->m_cCaret );
	m->_DeleteWithUndo( TextRange( m->m_cCaret, cTo ), bWord ? EDIT_OTHER : EDIT_DELETE, false );
}

// --- Caret and selection -------------------------------------------------

TextPos TextEngine::GetCaret() const
{
	return m->m_cCaret;
}

TextPos TextEngine::GetAnchor() const
{
	return m->m_cAnchor;
}

TextRange TextEngine::GetSelection() const
{
	return TextRange( m->m_cAnchor, m->m_cCaret ).Normalized();
}

bool TextEngine::HasSelection() const
{
	return m->m_cAnchor != m->m_cCaret;
}

std::string TextEngine::GetSelectedText() const
{
	return GetText( GetSelection() );
}

void TextEngine::SetCaret( const TextPos& cPos, bool bExtend )
{
	m->_SetCaret( cPos, bExtend );
	m->m_vGoalX = -1.0;
}

void TextEngine::Select( const TextRange& cRange )
{
	m->m_nTypingStyle = -1;
	m->m_cAnchor = m->_Clamp( cRange.cStart );
	m->m_cCaret = m->_Clamp( cRange.cEnd );
	m->m_bCanCoalesce = false;
	m->m_vGoalX = -1.0;
}

void TextEngine::SelectAll()
{
	Select( TextRange( TextPos( 0, 0 ), EndPos() ) );
}

void TextEngine::MoveCaret( Movement eMove, int nCount, bool bExtend )
{
	PangoLocker cLock;
	TextPos c = m->m_cCaret;
	int nDir = nCount < 0 ? -1 : 1;
	int nSteps = nCount < 0 ? -nCount : nCount;

	if( eMove != MOVE_LINE && eMove != MOVE_PAGE )
		m->m_vGoalX = -1.0;

	// Left/right with a selection and no Shift: collapse to that side
	if( eMove == MOVE_GRAPHEME && !bExtend && HasSelection() )
	{
		TextRange r = GetSelection();
		m->_SetCaret( nDir < 0 ? r.cStart : r.cEnd, false );
		return;
	}
	switch( eMove )
	{
		case MOVE_GRAPHEME:
			for( int i = 0; i < nSteps; ++i )
				c = m->_Visual( c, nDir );
			break;
		case MOVE_WORD:
			for( int i = 0; i < nSteps; ++i )
				c = nDir < 0 ? m->_PrevWordStart( c ) : m->_NextWordEnd( c );
			break;
		case MOVE_LINE:
		case MOVE_PAGE:
		{
			TextRect r = m->_CaretRect( c );
			if( m->m_vGoalX < 0.0 )
				m->m_vGoalX = r.x;
			double vStep = eMove == MOVE_PAGE ? std::max( m->m_vViewHeight, r.h ) : 0.0;
			for( int i = 0; i < nSteps; ++i )
			{
				double vY;
				if( eMove == MOVE_PAGE )
					vY = nDir < 0 ? r.y - vStep + r.h / 2 : r.y + vStep + r.h / 2;
				else
					vY = nDir < 0 ? r.y - 1.0 : r.y + r.h + 1.0;
				if( vY < 0.0 )
				{
					c = TextPos( 0, 0 );
					break;
				}
				if( vY >= m->m_cOffsets.Total() )
				{
					c = EndPos();
					break;
				}
				c = m->_HitTest( m->m_vGoalX, vY );
				r = m->_CaretRect( c );
			}
			break;
		}
		case MOVE_LINE_END:
			c = m->_LineEnd( c, nDir );
			break;
		case MOVE_PARAGRAPH_END:
			c = TextPos( c.nParagraph, nDir < 0 ? 0 : m->m_cParas[c.nParagraph]->cText.size() );
			break;
		case MOVE_DOCUMENT_END:
			c = nDir < 0 ? TextPos( 0, 0 ) : EndPos();
			break;
	}
	m->_SetCaret( c, bExtend );
}

TextPos TextEngine::ClampPos( const TextPos& cPos ) const
{
	return m->_Clamp( cPos );
}

TextPos TextEngine::NextCursorPos( const TextPos& cPos ) const
{
	PangoLocker cLock;
	return m->_NextCursor( m->_Clamp( cPos ) );
}

TextPos TextEngine::PrevCursorPos( const TextPos& cPos ) const
{
	PangoLocker cLock;
	return m->_PrevCursor( m->_Clamp( cPos ) );
}

TextPos TextEngine::NextWordEnd( const TextPos& cPos ) const
{
	PangoLocker cLock;
	return m->_NextWordEnd( m->_Clamp( cPos ) );
}

TextPos TextEngine::PrevWordStart( const TextPos& cPos ) const
{
	PangoLocker cLock;
	return m->_PrevWordStart( m->_Clamp( cPos ) );
}

TextRange TextEngine::WordAt( const TextPos& cPos ) const
{
	PangoLocker cLock;
	TextPos c = m->_Clamp( cPos );
	Paragraph* p = m->m_cParas[c.nParagraph].get();
	const std::vector<PangoLogAttr>& a = m->_Attrs( p );
	long i = m->_CharIndex( p, c.nOffset );
	long n = a.size() - 1;

	long s = i, e = i;
	// Walk back to a word start, forward to a word end, staying in the word
	if( i < n && !a[i].is_white )
	{
		while( s > 0 && !a[s].is_word_start )
			s--;
		while( e < n && !a[e].is_word_end )
			e++;
		if( e == s )
			e = s + 1;
	}
	else if( i > 0 && !a[i - 1].is_white )
	{
		// Just after a word: that word
		e = i;
		s = i - 1;
		while( s > 0 && !a[s].is_word_start )
			s--;
	}
	else
	{
		// Whitespace: the run of it
		while( s > 0 && a[s - 1].is_white )
			s--;
		while( e < n && a[e].is_white )
			e++;
	}
	return TextRange( TextPos( c.nParagraph, m->_ByteOffset( p, s ) ), TextPos( c.nParagraph, m->_ByteOffset( p, e ) ) );
}

TextRange TextEngine::ParagraphAt( const TextPos& cPos ) const
{
	TextPos c = m->_Clamp( cPos );
	return TextRange( TextPos( c.nParagraph, 0 ), TextPos( c.nParagraph, m->m_cParas[c.nParagraph]->cText.size() ) );
}

TextPos TextEngine::EndPos() const
{
	return TextPos( m->m_cParas.size() - 1, m->m_cParas.back()->cText.size() );
}

// --- Undo --------------------------------------------------------------

bool TextEngine::CanUndo() const
{
	return !m->m_cUndo.empty();
}

bool TextEngine::CanRedo() const
{
	return !m->m_cRedo.empty();
}

bool TextEngine::Undo()
{
	PangoLocker cLock;

	if( m->m_cUndo.empty() )
		return false;
	UndoStep sStep = m->m_cUndo.back();
	m->m_cUndo.pop_back();
	for( size_t i = sStep.cOps.size(); i > 0; --i )
		m->_Apply( sStep.cOps[i - 1], false );
	m->m_cCaret = m->_Clamp( sStep.cCaretBefore );
	m->m_cAnchor = m->_Clamp( sStep.cAnchorBefore );
	m->m_cRedo.push_back( sStep );
	m->m_bCanCoalesce = false;
	m->m_vGoalX = -1.0;
	return true;
}

bool TextEngine::Redo()
{
	PangoLocker cLock;

	if( m->m_cRedo.empty() )
		return false;
	UndoStep sStep = m->m_cRedo.back();
	m->m_cRedo.pop_back();
	for( size_t i = 0; i < sStep.cOps.size(); ++i )
		m->_Apply( sStep.cOps[i], true );
	m->m_cCaret = m->_Clamp( sStep.cCaretAfter );
	m->m_cAnchor = m->_Clamp( sStep.cAnchorAfter );
	m->m_cUndo.push_back( sStep );
	m->m_bCanCoalesce = false;
	m->m_vGoalX = -1.0;
	return true;
}

void TextEngine::ClearUndo()
{
	m->m_cUndo.clear();
	m->m_cRedo.clear();
	m->m_bCanCoalesce = false;
}

void TextEngine::BreakUndoCoalescing()
{
	m->m_bCanCoalesce = false;
}

void TextEngine::SetUndoLimit( int nSteps )
{
	m->m_nUndoLimit = nSteps;
	if( nSteps > 0 && ( int )m->m_cUndo.size() > nSteps )
		m->m_cUndo.erase( m->m_cUndo.begin(), m->m_cUndo.end() - nSteps );
}

// --- Layout ------------------------------------------------------------

void TextEngine::SetFont( const PangoFontDescription* psFont )
{
	PangoLocker cLock;

	pango_font_description_free( m->m_psFont );
	m->m_psFont = psFont != NULL ? pango_font_description_copy( psFont ) : default_font();
	m->_UpdateFontMetrics();
	m->_LayoutChanged();
}

void TextEngine::SetWidth( double vWidth )
{
	PangoLocker cLock;

	if( vWidth <= 0.0 )
		vWidth = -1.0;
	if( vWidth == m->m_vWidth )
		return;
	m->m_vWidth = vWidth;
	m->_LayoutChanged();
}

double TextEngine::GetWidth() const
{
	return m->m_vWidth;
}

void TextEngine::SetAlignment( int nPangoAlignment )
{
	PangoLocker cLock;

	if( nPangoAlignment == m->m_nAlignment )
		return;
	m->m_nAlignment = nPangoAlignment;
	m->_LayoutChanged();
}

void TextEngine::SetTabWidth( int nSpaces )
{
	PangoLocker cLock;

	nSpaces = std::max( 0, nSpaces );
	if( nSpaces == m->m_nTabSpaces )
		return;
	m->m_nTabSpaces = nSpaces;
	m->_LayoutChanged();
}

int TextEngine::GetTabWidth() const
{
	return m->m_nTabSpaces;
}

void TextEngine::SetLigatures( bool bLigatures )
{
	PangoLocker cLock;

	if( bLigatures == m->m_bLigatures )
		return;
	m->m_bLigatures = bLigatures;
	m->_LayoutChanged();
}

bool TextEngine::GetLigatures() const
{
	return m->m_bLigatures;
}

void TextEngine::SetMaskChar( uint32_t nUnicode )
{
	PangoLocker cLock;

	if( nUnicode == m->m_nMaskChar )
		return;
	m->m_nMaskChar = nUnicode;
	m->_LayoutChanged();
}

double TextEngine::GetHeight()
{
	return m->m_cOffsets.Total();
}

double TextEngine::GetMaxLineWidth()
{
	double v = 0.0;
	for( size_t i = 0; i < m->m_cParas.size(); ++i )
		if( m->m_cParas[i]->bHeightExact )
			v = std::max( v, m->m_cParas[i]->vWidth );
	return v;
}

double TextEngine::GetParagraphY( int nIndex )
{
	return m->m_cOffsets.Prefix( nIndex );
}

double TextEngine::GetParagraphHeight( int nIndex )
{
	return m->m_cOffsets.Height( nIndex );
}

int TextEngine::ParagraphAtY( double vY )
{
	return m->m_cOffsets.Find( vY );
}

TextPos TextEngine::HitTest( double vX, double vY )
{
	PangoLocker cLock;
	return m->_HitTest( vX, vY );
}

TextRect TextEngine::GetCaretRect( const TextPos& cPos )
{
	PangoLocker cLock;
	return m->_CaretRect( cPos );
}

void TextEngine::GetSelectionRects( double vTop, double vBottom, std::vector<TextRect>* pcRects )
{
	PangoLocker cLock;
	TextRange cSel = GetSelection();

	if( cSel.IsEmpty() )
		return;
	int nFirst = std::max( cSel.cStart.nParagraph, ParagraphAtY( vTop ) );
	for( int i = nFirst; i <= cSel.cEnd.nParagraph; ++i )
	{
		m->_Layout( m->m_cParas[i].get() );
		if( m->m_cOffsets.Prefix( i ) >= vBottom )
			break;
		m->_SelectionRects( i, cSel, pcRects );
	}
}

// --- Drawing and caches ----------------------------------------------------

void TextEngine::SetViewport( double vTop, double vHeight )
{
	m->m_vViewTop = vTop;
	m->m_vViewHeight = vHeight;
}

void TextEngine::Draw( cairo_t* psCairo, double vOriginX, double vOriginY, double vTop, double vBottom, const TextDrawStyle& sStyle )
{
	PangoLocker cLock;
	m->_Draw( psCairo, vOriginX, vOriginY, vTop, vBottom, sStyle );
}

void TextEngine::SetCacheLimits( size_t nMaxLayouts, size_t nMaxStripBytes )
{
	PangoLocker cLock;

	m->m_nMaxLayouts = std::max( nMaxLayouts, ( size_t )1 );
	m->m_nMaxStripBytes = nMaxStripBytes;
	m->_Trim();
}

void TextEngine::FlushCaches()
{
	PangoLocker cLock;

	for( size_t i = 0; i < m->m_cParas.size(); ++i )
		m->_DropCaches( m->m_cParas[i].get() );
}

TextEngineStats TextEngine::GetStats() const
{
	TextEngineStats s = m->m_sStats;
	s.nLayoutsCached = m->m_cLru.size();
	s.nStripsCached = 0;
	for( std::list<Paragraph*>::const_iterator i = m->m_cLru.begin(); i != m->m_cLru.end(); ++i )
		if( ( *i )->psStrip != NULL )
			s.nStripsCached++;
	s.nStripBytes = m->m_nStripBytes;
	return s;
}

void TextEngine::ResetStats()
{
	m->m_sStats.Reset();
}

PangoLayout* TextEngine::GetLayout( int nIndex )
{
	PangoLocker cLock;
	return m->_Layout( m->m_cParas[nIndex].get() );
}

// --- Rich text ---------------------------------------------------------------

bool TextStyle::operator==( const TextStyle& c ) const
{
	if( nFlags != c.nFlags || vScale != c.vScale || bForeground != c.bForeground || bBackground != c.bBackground ||
	    cFamily != c.cFamily || cLink != c.cLink )
		return false;
	if( bForeground && ( sForeground.r != c.sForeground.r || sForeground.g != c.sForeground.g ||
			     sForeground.b != c.sForeground.b || sForeground.a != c.sForeground.a ) )
		return false;
	if( bBackground && ( sBackground.r != c.sBackground.r || sBackground.g != c.sBackground.g ||
			     sBackground.b != c.sBackground.b || sBackground.a != c.sBackground.a ) )
		return false;
	return true;
}

int TextEngine::InternStyle( const TextStyle& cStyle )
{
	for( size_t i = 0; i < m->m_cStyleTable.size(); ++i )
		if( m->m_cStyleTable[i] == cStyle )
			return i;
	if( m->m_cStyleTable.size() >= 0xffff )
		return 0;	// full: plain text
	m->m_cStyleTable.push_back( cStyle );
	return m->m_cStyleTable.size() - 1;
}

const TextStyle& TextEngine::GetStyle( int nId ) const
{
	if( nId < 0 || nId >= ( int )m->m_cStyleTable.size() )
		return m->m_cStyleTable[0];
	return m->m_cStyleTable[nId];
}

int TextEngine::GetStyleAt( const TextPos& cPos ) const
{
	return m->_StyleAt( cPos );
}

void TextEngine::GetStyleRuns( int nParagraph, std::vector<TextStyleRun>* pcRuns ) const
{
	pcRuns->clear();
	if( nParagraph < 0 || nParagraph >= ( int )m->m_cParas.size() )
		return;
	const Paragraph* p = m->m_cParas[nParagraph].get();
	int nLen = p->cText.size();
	if( p->cStyles.empty() || nLen == 0 )
	{
		pcRuns->push_back( TextStyleRun( 0, nLen, 0 ) );
		return;
	}
	for( int i = 0; i < nLen; )
	{
		int j = i + 1;
		while( j < nLen && p->cStyles[j] == p->cStyles[i] )
			j++;
		pcRuns->push_back( TextStyleRun( i, j, p->cStyles[i] ) );
		i = j;
	}
}

bool TextEngine::ChangeStyle( const TextRange& cRange, StyleChange fnChange, const void* pData )
{
	PangoLocker cLock;
	TextRange r( m->_Clamp( cRange.Normalized().cStart ), m->_Clamp( cRange.Normalized().cEnd ) );
	if( r.IsEmpty() )
		return false;
	m->m_bRich = true;
	EditOp sOp;
	sOp.eType = OP_STYLE;
	sOp.cPos = r.cStart;
	sOp.cText = m->_GetText( r.cStart, r.cEnd );
	sOp.cStyles = m->_GetStyles( r.cStart, r.cEnd );
	sOp.cNewStyles = sOp.cStyles;
	// Each distinct style changes once
	std::vector<std::pair<uint16_t, uint16_t>> cMap;
	for( size_t i = 0; i < sOp.cText.size(); ++i )
	{
		if( sOp.cText[i] == '\n' )
			continue;
		uint16_t nOld = sOp.cStyles[i], nNew = 0;
		size_t k = 0;
		for( ; k < cMap.size() && cMap[k].first != nOld; ++k )
			;
		if( k < cMap.size() )
			nNew = cMap[k].second;
		else
		{
			nNew = InternStyle( fnChange( GetStyle( nOld ), pData ) );
			cMap.push_back( std::make_pair( nOld, nNew ) );
		}
		sOp.cNewStyles[i] = nNew;
	}
	if( sOp.cNewStyles == sOp.cStyles )
		return false;
	m->_SetStylesRaw( sOp.cPos, sOp.cText, sOp.cNewStyles );
	TextPos cCaret = m->m_cCaret, cAnchor = m->m_cAnchor;
	m->_Record( sOp, EDIT_OTHER, cCaret, cAnchor );
	return true;
}

static TextStyle set_style( const TextStyle&, const void* pData )
{
	return *( const TextStyle* )pData;
}

bool TextEngine::SetStyle( const TextRange& cRange, int nStyle )
{
	TextStyle cStyle = GetStyle( nStyle );
	return ChangeStyle( cRange, set_style, &cStyle );
}

void TextEngine::SetTypingStyle( int nStyle )
{
	if( nStyle >= 0 )
		m->m_bRich = true;
	m->m_nTypingStyle = nStyle;
}

int TextEngine::GetTypingStyle() const
{
	return m->m_nTypingStyle;
}

int TextEngine::GetInsertStyle() const
{
	return m->m_nTypingStyle >= 0 ? m->m_nTypingStyle : m->_StyleAt( m->m_cCaret );
}

const ParagraphStyle& TextEngine::GetParagraphStyle( int nParagraph ) const
{
	if( nParagraph < 0 )
		nParagraph = 0;
	if( nParagraph >= ( int )m->m_cParas.size() )
		nParagraph = m->m_cParas.size() - 1;
	return m->m_cParas[nParagraph]->sStyle;
}

static ParagraphStyle set_paragraph_style( const ParagraphStyle&, const void* pData )
{
	return *( const ParagraphStyle* )pData;
}

void TextEngine::SetParagraphStyle( int nFirst, int nLast, const ParagraphStyle& cStyle )
{
	ChangeParagraphStyle( nFirst, nLast, set_paragraph_style, &cStyle );
}

void TextEngine::ChangeParagraphStyle( int nFirst, int nLast, ParagraphStyleChange fnChange, const void* pData )
{
	PangoLocker cLock;
	if( nFirst > nLast )
		std::swap( nFirst, nLast );
	nFirst = std::max( nFirst, 0 );
	nLast = std::min( nLast, ( int )m->m_cParas.size() - 1 );
	if( nFirst > nLast )
		return;
	EditOp sOp;
	sOp.eType = OP_PARA;
	sOp.cPos = TextPos( nFirst, 0 );
	for( int i = nFirst; i <= nLast; ++i )
	{
		sOp.cParas.push_back( m->m_cParas[i]->sStyle );
		sOp.cNewParas.push_back( fnChange( m->m_cParas[i]->sStyle, pData ) );
	}
	bool bSame = true;
	for( size_t i = 0; i < sOp.cParas.size(); ++i )
		if( sOp.cParas[i] != sOp.cNewParas[i] )
			bSame = false;
	if( bSame )
		return;
	m->m_bRich = true;
	m->_SetParasRaw( nFirst, sOp.cNewParas );
	TextPos cCaret = m->m_cCaret, cAnchor = m->m_cAnchor;
	m->_Record( sOp, EDIT_OTHER, cCaret, cAnchor );
}

double TextEngine::GetParagraphIndent( int nParagraph ) const
{
	return m->_IndentOf( GetParagraphStyle( nParagraph ) );
}

std::string TextEngine::GetListMarker( int nParagraph ) const
{
	if( nParagraph < 0 || nParagraph >= ( int )m->m_cParas.size() )
		return std::string();
	return m->_ListMarker( nParagraph );
}

bool TextEngine::IsRich() const
{
	return m->m_bRich;
}

void TextEngine::InsertRich( const std::string& cText, const std::vector<int>& cStyles, const std::vector<ParagraphStyle>& cParaStyles )
{
	PangoLocker cLock;
	m->m_bRich = true;
	TextPos cCaret = m->m_cCaret, cAnchor = m->m_cAnchor;
	bool bReplaced = m->_DeleteWithUndo( TextRange( m->m_cAnchor, m->m_cCaret ), EDIT_OTHER, false );
	if( cText.empty() )
		return;
	// Kept as given (no '\r' or single-line rewriting: styles are per byte)
	std::vector<uint16_t> cIns( cText.size(), 0 );
	for( size_t i = 0; i < cText.size() && i < cStyles.size(); ++i )
		cIns[i] = ( uint16_t )std::max( 0, std::min( cStyles[i], ( int )m->m_cStyleTable.size() - 1 ) );
	TextPos cAt = m->m_cCaret;
	TextPos cEnd = m->_InsertRaw( cAt, cText, &cIns, &cParaStyles );
	m->m_cCaret = m->m_cAnchor = cEnd;
	m->m_vGoalX = -1.0;
	EditOp sOp = m->_InsertOp( cAt, cEnd, cText );
	if( bReplaced )
	{
		m->_Append( sOp );
		m->m_cUndo.back().cCaretBefore = cCaret;
		m->m_cUndo.back().cAnchorBefore = cAnchor;
	}
	else
		m->_Record( sOp, EDIT_OTHER, cCaret, cAnchor );
	m->m_bCanCoalesce = false;
}

void TextEngine::GetRich( const TextRange& cRange, std::string* pcText, std::vector<int>* pcStyles, std::vector<ParagraphStyle>* pcParaStyles ) const
{
	TextRange r( m->_Clamp( cRange.Normalized().cStart ), m->_Clamp( cRange.Normalized().cEnd ) );
	*pcText = m->_GetText( r.cStart, r.cEnd );
	std::vector<uint16_t> c = m->_GetStyles( r.cStart, r.cEnd );
	pcStyles->assign( c.begin(), c.end() );
	pcStyles->resize( pcText->size(), 0 );
	pcParaStyles->clear();
	for( int n = r.cStart.nParagraph + 1; n <= r.cEnd.nParagraph; ++n )
		pcParaStyles->push_back( m->m_cParas[n]->sStyle );
}

// --- Syntax highlighting -------------------------------------------------------

bool TextEngine::SetHighlightLanguage( const std::string& cLanguage )
{
	PangoLocker cLock;
	const TextHighlighter* h = cLanguage.empty() ? NULL : TextHighlighter::Find( cLanguage );
	if( h != m->m_psHighlighter )
	{
		m->m_psHighlighter = h;
		m->m_nHlValid = 0;
		// Colours only: the laid-out paragraphs get their attributes again
		if( h != NULL || m->m_bRich )
			m->_EnsureTokens( m->m_cParas.size() - 1 );
		else
		{
			for( size_t i = 0; i < m->m_cParas.size(); ++i )
			{
				Paragraph* p = m->m_cParas[i].get();
				if( p->psHighlighter == NULL )
					continue;
				p->cTokens.clear();
				p->psHighlighter = NULL;
				if( p->psLayout != NULL )
				{
					m->_SetAttributes( p );
					m->_DropStrip( p );
				}
			}
		}
	}
	return h != NULL || cLanguage.empty();
}

std::string TextEngine::GetHighlightLanguage() const
{
	return m->m_psHighlighter != NULL ? m->m_psHighlighter->GetName() : std::string();
}

void TextEngine::SetHighlightTheme( const TextHighlightTheme* psTheme )
{
	PangoLocker cLock;
	if( psTheme == m->m_psTheme )
		return;
	m->m_psTheme = psTheme;
	for( size_t i = 0; i < m->m_cParas.size(); ++i )
	{
		Paragraph* p = m->m_cParas[i].get();
		if( p->psLayout != NULL && !p->cTokens.empty() )
		{
			m->_SetAttributes( p );
			m->_DropStrip( p );
		}
	}
}

void TextEngine::GetTokens( int nParagraph, std::vector<uint8_t>* pcKinds )
{
	PangoLocker cLock;
	pcKinds->clear();
	if( nParagraph < 0 || nParagraph >= ( int )m->m_cParas.size() )
		return;
	m->_EnsureTokens( nParagraph );
	*pcKinds = m->m_cParas[nParagraph]->cTokens;
}
