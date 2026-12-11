/*  graphics::TextEngine on the host: text and positions, editing, undo,
 *  movement, layout and hit testing, and the caches.
 */

#include <gtest/gtest.h>

#include <graphics/textengine.h>
#include <pango/pangocairo.h>

#include <string>

using namespace graphics;

namespace
{
	TextPos P( int p, int o ) { return TextPos( p, o ); }

	// A fixed font, so sizes don't depend on the host's default
	struct Engine : public TextEngine
	{
		Engine()
		{
			PangoFontDescription* psFont = pango_font_description_from_string( "DejaVu Sans 10" );
			SetFont( psFont );
			pango_font_description_free( psFont );
		}
	};

	cairo_surface_t* surface( int w = 400, int h = 300 )
	{
		return cairo_image_surface_create( CAIRO_FORMAT_ARGB32, w, h );
	}
}

// --- Text --------------------------------------------------------------

TEST( TextEngine, SetTextSplitsParagraphs )
{
	Engine e;
	e.SetText( "one\ntwo\r\nthree\rfour" );
	ASSERT_EQ( 4, e.GetParagraphCount() );
	EXPECT_EQ( "three", e.GetParagraph( 2 ) );
	EXPECT_EQ( "one\ntwo\nthree\nfour", e.GetText() );
	EXPECT_EQ( e.GetText().size(), e.GetLength() );
	EXPECT_EQ( P( 3, 4 ), e.GetCaret() );
	EXPECT_FALSE( e.CanUndo() );
}

TEST( TextEngine, EmptyHasOneParagraph )
{
	Engine e;
	EXPECT_TRUE( e.IsEmpty() );
	EXPECT_EQ( 1, e.GetParagraphCount() );
	EXPECT_GT( e.GetHeight(), 0.0 );
	e.SetText( "" );
	EXPECT_TRUE( e.IsEmpty() );
}

TEST( TextEngine, SingleLineTurnsNewlinesToSpaces )
{
	Engine e;
	e.SetSingleLine( true );
	e.SetText( "a\nb" );
	EXPECT_EQ( 1, e.GetParagraphCount() );
	e.InsertText( "\nc" );
	EXPECT_EQ( "a b c", e.GetText() );
}

TEST( TextEngine, InvalidUtf8IsRepaired )
{
	Engine e;
	e.SetText( std::string( "a\xff" "b" ) );
	EXPECT_TRUE( g_utf8_validate( e.GetText().c_str(), -1, NULL ) );
}

TEST( TextEngine, GenerationChangesOnEdit )
{
	Engine e;
	uint64_t n = e.GetGeneration();
	e.InsertText( "x" );
	EXPECT_NE( n, e.GetGeneration() );
}

// --- Editing ---------------------------------------------------------------

TEST( TextEngine, InsertAcrossParagraphs )
{
	Engine e;
	e.SetText( "hello world" );
	TextPos cEnd = e.Insert( P( 0, 5 ), ",\nbig\nnew" );
	EXPECT_EQ( "hello,\nbig\nnew world", e.GetText() );
	EXPECT_EQ( P( 2, 3 ), cEnd );
	// The caret was at the end and moved with the text
	EXPECT_EQ( P( 2, 9 ), e.GetCaret() );
}

TEST( TextEngine, DeleteAcrossParagraphs )
{
	Engine e;
	e.SetText( "abc\ndef\nghi" );
	e.Delete( TextRange( P( 2, 1 ), P( 0, 1 ) ) );	// either order
	EXPECT_EQ( "ahi", e.GetText() );
	EXPECT_EQ( 1, e.GetParagraphCount() );
	EXPECT_EQ( P( 0, 3 ), e.GetCaret() );
}

TEST( TextEngine, TypingReplacesSelection )
{
	Engine e;
	e.SetText( "hello world" );
	e.Select( TextRange( P( 0, 6 ), P( 0, 11 ) ) );
	EXPECT_EQ( "world", e.GetSelectedText() );
	e.InsertText( "there" );
	EXPECT_EQ( "hello there", e.GetText() );
	EXPECT_FALSE( e.HasSelection() );
	e.Undo();
	EXPECT_EQ( "hello world", e.GetText() );
	EXPECT_EQ( "world", e.GetSelectedText() );
}

TEST( TextEngine, BackspaceDeletesAGrapheme )
{
	Engine e;
	// e + combining acute: one grapheme, two characters, three bytes
	e.SetText( "ae\xcc\x81" );
	e.DeleteBackward();
	EXPECT_EQ( "a", e.GetText() );
	// A flag: two regional indicators, one grapheme
	e.SetText( "x\xf0\x9f\x87\xa8\xf0\x9f\x87\xa6" );
	e.DeleteBackward();
	EXPECT_EQ( "x", e.GetText() );
}

TEST( TextEngine, BackspaceJoinsParagraphs )
{
	Engine e;
	e.SetText( "ab\ncd" );
	e.SetCaret( P( 1, 0 ) );
	e.DeleteBackward();
	EXPECT_EQ( "abcd", e.GetText() );
	EXPECT_EQ( P( 0, 2 ), e.GetCaret() );
}

TEST( TextEngine, DeleteByWord )
{
	Engine e;
	e.SetText( "one two three" );
	e.DeleteBackward( true );
	EXPECT_EQ( "one two ", e.GetText() );
	e.SetCaret( P( 0, 0 ) );
	e.DeleteForward( true );
	EXPECT_EQ( " two ", e.GetText() );
}

// --- Undo ------------------------------------------------------------------

TEST( TextEngine, TypingCoalescesByWord )
{
	Engine e;
	const char* apz[] = { "h", "e", "l", "l", "o", " ", "w", "o", "r", "l", "d" };
	for( size_t i = 0; i < sizeof( apz ) / sizeof( apz[0] ); ++i )
		e.InsertText( apz[i] );
	EXPECT_EQ( "hello world", e.GetText() );
	EXPECT_TRUE( e.Undo() );
	EXPECT_EQ( "hello ", e.GetText() );
	EXPECT_TRUE( e.Undo() );
	EXPECT_EQ( "", e.GetText() );
	EXPECT_FALSE( e.Undo() );
	EXPECT_TRUE( e.Redo() );
	EXPECT_TRUE( e.Redo() );
	EXPECT_EQ( "hello world", e.GetText() );
	EXPECT_EQ( P( 0, 11 ), e.GetCaret() );
}

TEST( TextEngine, CaretMoveBreaksCoalescing )
{
	Engine e;
	e.InsertText( "a" );
	e.InsertText( "b" );
	e.MoveCaret( TextEngine::MOVE_GRAPHEME, -1 );
	e.MoveCaret( TextEngine::MOVE_GRAPHEME, 1 );
	e.InsertText( "c" );
	e.Undo();
	EXPECT_EQ( "ab", e.GetText() );
}

TEST( TextEngine, BackspacesCoalesce )
{
	Engine e;
	e.SetText( "abcdef" );
	for( int i = 0; i < 3; ++i )
		e.DeleteBackward();
	EXPECT_EQ( "abc", e.GetText() );
	e.Undo();
	EXPECT_EQ( "abcdef", e.GetText() );
	EXPECT_EQ( P( 0, 6 ), e.GetCaret() );
}

TEST( TextEngine, ForwardDeletesCoalesce )
{
	Engine e;
	e.SetText( "abcdef" );
	e.SetCaret( P( 0, 1 ) );
	for( int i = 0; i < 3; ++i )
		e.DeleteForward();
	EXPECT_EQ( "aef", e.GetText() );
	e.Undo();
	EXPECT_EQ( "abcdef", e.GetText() );
}

TEST( TextEngine, NewEditClearsRedo )
{
	Engine e;
	e.InsertText( "a" );
	e.Undo();
	EXPECT_TRUE( e.CanRedo() );
	e.InsertText( "b" );
	EXPECT_FALSE( e.CanRedo() );
}

TEST( TextEngine, UndoLimit )
{
	Engine e;
	e.SetUndoLimit( 2 );
	for( int i = 0; i < 5; ++i )
	{
		e.Insert( e.EndPos(), "x" );
	}
	int n = 0;
	while( e.Undo() )
		n++;
	EXPECT_EQ( 2, n );
	EXPECT_EQ( "xxx", e.GetText() );
}

TEST( TextEngine, MultiParagraphUndoRedo )
{
	Engine e;
	e.SetText( "abc\ndef" );
	e.Insert( P( 0, 1 ), "1\n2\n3" );
	e.Delete( TextRange( P( 1, 0 ), P( 3, 1 ) ) );
	std::string cAfter = e.GetText();
	e.Undo();
	e.Undo();
	EXPECT_EQ( "abc\ndef", e.GetText() );
	e.Redo();
	e.Redo();
	EXPECT_EQ( cAfter, e.GetText() );
}

// --- Movement --------------------------------------------------------------

TEST( TextEngine, WordMovement )
{
	Engine e;
	e.SetText( "one two\nthree" );
	e.SetCaret( P( 0, 0 ) );
	e.MoveCaret( TextEngine::MOVE_WORD, 1 );
	EXPECT_EQ( P( 0, 3 ), e.GetCaret() );
	e.MoveCaret( TextEngine::MOVE_WORD, 1 );
	EXPECT_EQ( P( 0, 7 ), e.GetCaret() );
	e.MoveCaret( TextEngine::MOVE_WORD, 1 );
	EXPECT_EQ( P( 1, 5 ), e.GetCaret() );
	e.MoveCaret( TextEngine::MOVE_WORD, -1 );
	EXPECT_EQ( P( 1, 0 ), e.GetCaret() );
	e.MoveCaret( TextEngine::MOVE_WORD, -1 );
	EXPECT_EQ( P( 0, 4 ), e.GetCaret() );
}

TEST( TextEngine, GraphemeMovementAndShift )
{
	Engine e;
	e.SetText( "ae\xcc\x81z" );
	e.SetCaret( P( 0, 0 ) );
	e.MoveCaret( TextEngine::MOVE_GRAPHEME, 1 );
	e.MoveCaret( TextEngine::MOVE_GRAPHEME, 1, true );
	EXPECT_EQ( P( 0, 1 ), e.GetAnchor() );
	EXPECT_EQ( P( 0, 4 ), e.GetCaret() );
	EXPECT_EQ( "e\xcc\x81", e.GetSelectedText() );
	// Left without Shift collapses to the selection's start
	e.MoveCaret( TextEngine::MOVE_GRAPHEME, -1 );
	EXPECT_EQ( P( 0, 1 ), e.GetCaret() );
	EXPECT_FALSE( e.HasSelection() );
}

TEST( TextEngine, GraphemeMovementCrossesParagraphs )
{
	Engine e;
	e.SetText( "a\nb" );
	e.SetCaret( P( 0, 1 ) );
	e.MoveCaret( TextEngine::MOVE_GRAPHEME, 1 );
	EXPECT_EQ( P( 1, 0 ), e.GetCaret() );
	e.MoveCaret( TextEngine::MOVE_GRAPHEME, -1 );
	EXPECT_EQ( P( 0, 1 ), e.GetCaret() );
}

TEST( TextEngine, RightToLeftMovesVisually )
{
	Engine e;
	// Hebrew "shalom": visually, Right moves back through the logical text
	e.SetText( "\xd7\xa9\xd7\x9c\xd7\x95\xd7\x9d" );
	e.SetCaret( P( 0, 4 ) );
	e.MoveCaret( TextEngine::MOVE_GRAPHEME, 1 );
	EXPECT_EQ( P( 0, 2 ), e.GetCaret() );
}

TEST( TextEngine, LineMovementKeepsX )
{
	Engine e;
	e.SetText( "abcdefgh\nab\nabcdefgh" );
	e.SetCaret( P( 0, 6 ) );
	e.MoveCaret( TextEngine::MOVE_LINE, 1 );
	EXPECT_EQ( P( 1, 2 ), e.GetCaret() );	// short line: its end
	e.MoveCaret( TextEngine::MOVE_LINE, 1 );
	EXPECT_EQ( P( 2, 6 ), e.GetCaret() );	// back to the goal x
	e.MoveCaret( TextEngine::MOVE_LINE, 1 );
	EXPECT_EQ( e.EndPos(), e.GetCaret() );	// past the last line: the end
	e.MoveCaret( TextEngine::MOVE_DOCUMENT_END, -1 );
	EXPECT_EQ( P( 0, 0 ), e.GetCaret() );
}

TEST( TextEngine, WrappedLineEnds )
{
	Engine e;
	e.SetText( "alpha beta gamma delta epsilon zeta eta theta" );
	e.SetWidth( 100 );
	ASSERT_GT( pango_layout_get_line_count( e.GetLayout( 0 ) ), 1 );
	e.SetCaret( P( 0, 2 ) );
	e.MoveCaret( TextEngine::MOVE_LINE_END, 1 );
	TextPos cEnd = e.GetCaret();
	EXPECT_GT( cEnd.nOffset, 2 );
	EXPECT_LT( cEnd.nOffset, ( int )e.GetParagraph( 0 ).size() );
	// The end of a wrapped line is drawn on that line, not the next
	EXPECT_LT( e.GetCaretRect( cEnd ).y, e.GetCaretRect( P( 0, cEnd.nOffset + 1 ) ).y );
	e.MoveCaret( TextEngine::MOVE_LINE_END, -1 );
	EXPECT_EQ( P( 0, 0 ), e.GetCaret() );
}

TEST( TextEngine, WordAtAndParagraphAt )
{
	Engine e;
	e.SetText( "hello brave  world" );
	TextRange r = e.WordAt( P( 0, 8 ) );
	EXPECT_EQ( "brave", e.GetText( r ) );
	r = e.WordAt( P( 0, 11 ) );	// the end of "brave"
	EXPECT_EQ( "brave", e.GetText( r ) );
	r = e.WordAt( P( 0, 12 ) );	// between the two spaces
	EXPECT_EQ( "  ", e.GetText( r ) );
	EXPECT_EQ( "hello brave  world", e.GetText( e.ParagraphAt( P( 0, 3 ) ) ) );
}

TEST( TextEngine, ClampPos )
{
	Engine e;
	e.SetText( "a\xc3\xa9" );
	EXPECT_EQ( P( 0, 1 ), e.ClampPos( P( 0, 2 ) ) );	// inside é
	EXPECT_EQ( P( 0, 3 ), e.ClampPos( P( 5, 0 ) ) );
	EXPECT_EQ( P( 0, 0 ), e.ClampPos( P( -1, 4 ) ) );
}

// --- Layout and geometry --------------------------------------------------

TEST( TextEngine, HitTestRoundTrips )
{
	Engine e;
	e.SetText( "first line\nsecond line\nthird" );
	for( int p = 0; p < 3; ++p )
	{
		for( int o = 0; o <= ( int )e.GetParagraph( p ).size(); ++o )
		{
			TextRect r = e.GetCaretRect( P( p, o ) );
			EXPECT_EQ( P( p, o ), e.HitTest( r.x, r.y + r.h / 2 ) ) << p << "," << o;
		}
	}
	EXPECT_EQ( P( 0, 0 ), e.HitTest( -10, -10 ) );
	EXPECT_EQ( e.EndPos(), e.HitTest( 1000, 1000 ) );
}

TEST( TextEngine, OffsetsFollowEdits )
{
	Engine e;
	e.SetText( "a\nb\nc\nd" );
	for( int i = 0; i < 4; ++i )
		e.GetLayout( i );
	double h = e.GetParagraphHeight( 0 );
	EXPECT_DOUBLE_EQ( 4 * h, e.GetHeight() );
	EXPECT_DOUBLE_EQ( 2 * h, e.GetParagraphY( 2 ) );
	EXPECT_EQ( 2, e.ParagraphAtY( 2.5 * h ) );
	EXPECT_EQ( 3, e.ParagraphAtY( 99 * h ) );
	e.Insert( P( 1, 1 ), "\nx\ny" );
	for( int i = 0; i < e.GetParagraphCount(); ++i )
		e.GetLayout( i );
	EXPECT_DOUBLE_EQ( 6 * h, e.GetHeight() );
	EXPECT_EQ( 4, e.ParagraphAtY( 4.5 * h ) );
}

TEST( TextEngine, WrappingGrowsHeight )
{
	Engine e;
	e.SetText( std::string( 400, 'w' ) + " " + std::string( 400, 'w' ) );
	e.GetLayout( 0 );
	double h1 = e.GetHeight();
	e.SetWidth( 150 );
	e.GetLayout( 0 );
	EXPECT_GT( e.GetHeight(), h1 * 3 );
}

TEST( TextEngine, EstimatesBeforeLayout )
{
	Engine e;
	std::string c;
	for( int i = 0; i < 1000; ++i )
		c += "line\n";
	e.SetText( c );
	double vEstimate = e.GetHeight();
	EXPECT_GT( vEstimate, 0.0 );
	EXPECT_EQ( 0u, e.GetStats().nLayoutMisses );
	for( int i = 0; i < e.GetParagraphCount(); ++i )
		e.GetLayout( i );
	// Close: the estimate uses the font's line height
	EXPECT_NEAR( vEstimate, e.GetHeight(), vEstimate * 0.25 );
}

TEST( TextEngine, SelectionRects )
{
	Engine e;
	e.SetText( "abc\ndef" );
	e.Select( TextRange( P( 0, 1 ), P( 1, 2 ) ) );
	std::vector<TextRect> c;
	e.GetSelectionRects( 0, 1000, &c );
	// "bc" + the newline block on line 1, "de" on line 2
	ASSERT_EQ( 3u, c.size() );
	EXPECT_LT( c[0].y, c[2].y );
	EXPECT_NEAR( e.GetCaretRect( P( 0, 1 ) ).x, c[0].x, 0.01 );
	EXPECT_NEAR( e.GetCaretRect( P( 1, 2 ) ).x, c[2].x + c[2].w, 0.01 );
}

TEST( TextEngine, SelectionRectsCentred )
{
	Engine e;
	e.SetWidth( 300 );
	e.SetAlignment( PANGO_ALIGN_CENTER );
	e.SetText( "centred" );
	e.Select( TextRange( P( 0, 0 ), P( 0, 7 ) ) );
	std::vector<TextRect> c;
	e.GetSelectionRects( 0, 100, &c );
	ASSERT_EQ( 1u, c.size() );
	EXPECT_NEAR( e.GetCaretRect( P( 0, 0 ) ).x, c[0].x, 0.01 );
	EXPECT_GT( c[0].x, 50.0 );
}

TEST( TextEngine, MaskChar )
{
	Engine e;
	e.SetMaskChar( 0x2022 );	// bullet
	e.SetText( "p\xc3\xa4ss" );	// 4 characters, 5 bytes
	PangoLayout* psLayout = e.GetLayout( 0 );
	EXPECT_EQ( std::string( "\xe2\x80\xa2\xe2\x80\xa2\xe2\x80\xa2\xe2\x80\xa2" ), pango_layout_get_text( psLayout ) );
	// Positions are still in the real text
	TextRect r = e.GetCaretRect( P( 0, 3 ) );
	EXPECT_EQ( P( 0, 3 ), e.HitTest( r.x, r.y + 1 ) );
	EXPECT_EQ( "p\xc3\xa4ss", e.GetText() );
}

// --- Drawing and caches ----------------------------------------------------

TEST( TextEngine, StripsAreReused )
{
	Engine e;
	e.SetText( "one\ntwo\nthree" );
	cairo_surface_t* s = surface();
	cairo_t* cr = cairo_create( s );
	TextDrawStyle sStyle;

	e.Draw( cr, 0, 0, 0, 300, sStyle );
	TextEngineStats a = e.GetStats();
	EXPECT_EQ( 3u, a.nStripMisses );
	EXPECT_EQ( 0u, a.nStripHits );
	EXPECT_EQ( 3u, a.nStripsCached );
	EXPECT_GT( a.nStripBytes, 0u );

	// A caret blink or selection change: no new layout or text drawing
	e.ResetStats();
	e.Select( TextRange( P( 0, 0 ), P( 1, 1 ) ) );
	e.Draw( cr, 0, 0, 0, 300, sStyle );
	TextEngineStats b = e.GetStats();
	EXPECT_EQ( 0u, b.nStripMisses );
	EXPECT_EQ( 3u, b.nStripHits );
	EXPECT_EQ( 0u, b.nLayoutMisses );

	// An edit redraws only its paragraph
	e.ResetStats();
	e.Insert( P( 1, 0 ), "x" );
	e.Draw( cr, 0, 0, 0, 300, sStyle );
	TextEngineStats c = e.GetStats();
	EXPECT_EQ( 1u, c.nStripMisses );
	EXPECT_EQ( 1u, c.nLayoutMisses );

	// A colour change redraws every strip
	e.ResetStats();
	sStyle.sText = TextColour( 1, 0, 0 );
	e.Draw( cr, 0, 0, 0, 300, sStyle );
	EXPECT_EQ( 3u, e.GetStats().nStripMisses );

	cairo_destroy( cr );
	cairo_surface_destroy( s );
}

TEST( TextEngine, DrawsPixels )
{
	Engine e;
	e.SetText( "Pyro" );
	cairo_surface_t* s = surface( 100, 40 );
	cairo_t* cr = cairo_create( s );
	TextDrawStyle sStyle;
	e.Draw( cr, 2, 2, 0, 40, sStyle );
	e.Draw( cr, 2, 2, 0, 40, sStyle );	// from the strip
	cairo_surface_flush( s );
	unsigned char* p = cairo_image_surface_get_data( s );
	int nStride = cairo_image_surface_get_stride( s );
	int nInked = 0;
	for( int y = 0; y < 40; ++y )
		for( int x = 0; x < 100; ++x )
			if( p[y * nStride + x * 4 + 3] > 128 )
				nInked++;
	EXPECT_GT( nInked, 20 );
	cairo_destroy( cr );
	cairo_surface_destroy( s );
}

TEST( TextEngine, LruKeepsTheViewport )
{
	Engine e;
	std::string c;
	for( int i = 0; i < 2000; ++i )
		c += "paragraph " + std::to_string( i ) + "\n";
	e.SetText( c );
	e.SetCacheLimits( 100, 64 * 1024 * 1024 );
	double h = e.GetParagraphHeight( 0 );
	cairo_surface_t* s = surface( 400, 300 );
	cairo_t* cr = cairo_create( s );
	TextDrawStyle sStyle;

	// Scroll through everything, a screen at a time
	for( double y = 0; y < e.GetHeight(); y += 300 )
	{
		e.SetViewport( y, 300 );
		e.Draw( cr, 0, -y, y, y + 300, sStyle );
	}
	TextEngineStats a = e.GetStats();
	EXPECT_LE( a.nLayoutsCached, 100u + 64u );
	EXPECT_GT( a.nEvictions, 1000u );

	// Back to the last screen: from the caches
	double vTop = e.GetHeight() - 300;
	e.ResetStats();
	e.SetViewport( vTop, 300 );
	e.Draw( cr, 0, -vTop, vTop, vTop + 300, sStyle );
	EXPECT_EQ( 0u, e.GetStats().nLayoutMisses );
	EXPECT_EQ( 0u, e.GetStats().nStripMisses );
	(void)h;

	// The first screen was evicted, but its heights stay exact
	EXPECT_DOUBLE_EQ( h * 10, e.GetParagraphY( 10 ) );
	cairo_destroy( cr );
	cairo_surface_destroy( s );
}

TEST( TextEngine, StripMemoryLimit )
{
	Engine e;
	std::string c;
	for( int i = 0; i < 200; ++i )
		c += "some text for a strip\n";
	e.SetText( c );
	e.SetCacheLimits( 10000, 64 * 1024 );
	cairo_surface_t* s = surface( 400, 300 );
	cairo_t* cr = cairo_create( s );
	TextDrawStyle sStyle;
	for( double y = 0; y < e.GetHeight(); y += 300 )
	{
		e.SetViewport( y, 300 );
		e.Draw( cr, 0, -y, y, y + 300, sStyle );
	}
	// Over the byte limit, only the viewport, a screen either side and the
	// MIN_KEPT margin keep their strips: about 90 of the 200 here
	EXPECT_LT( e.GetStats().nStripsCached, 100u );
	EXPECT_EQ( 201u, e.GetStats().nLayoutsCached );	// all of them: under the layout limit
	cairo_destroy( cr );
	cairo_surface_destroy( s );
}

TEST( TextEngine, HugeParagraphDrawsDirectly )
{
	Engine e;
	e.SetText( std::string( 5000, 'm' ) );	// one very wide line
	cairo_surface_t* s = surface();
	cairo_t* cr = cairo_create( s );
	TextDrawStyle sStyle;
	e.Draw( cr, 0, 0, 0, 300, sStyle );
	EXPECT_EQ( 1u, e.GetStats().nDirectDraws );
	EXPECT_EQ( 0u, e.GetStats().nStripsCached );
	cairo_destroy( cr );
	cairo_surface_destroy( s );
}

TEST( TextEngine, FontChangeRelaysOut )
{
	Engine e;
	e.SetText( "abc" );
	double h1 = ( e.GetLayout( 0 ), e.GetParagraphHeight( 0 ) );
	PangoFontDescription* psBig = pango_font_description_from_string( "DejaVu Sans 30" );
	e.SetFont( psBig );
	pango_font_description_free( psBig );
	e.GetLayout( 0 );
	EXPECT_GT( e.GetParagraphHeight( 0 ), h1 * 2 );
}
