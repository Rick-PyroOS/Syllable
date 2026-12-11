// graphics::TextEngine's rich text: style ids per byte, paragraph styles,
// and their undo, on the host.

#include <graphics/textengine.h>
#include <gtest/gtest.h>

using namespace graphics;

namespace
{
	TextStyle bold()
	{
		TextStyle s;
		s.nFlags = TextStyle::BOLD;
		return s;
	}

	TextStyle toggle_italic( const TextStyle& c, const void* )
	{
		TextStyle s = c;
		s.nFlags ^= TextStyle::ITALIC;
		return s;
	}

	// The style of each byte of paragraph n, as a string of style ids
	std::string ids( TextEngine& e, int n )
	{
		std::vector<TextStyleRun> r;
		e.GetStyleRuns( n, &r );
		std::string s;
		for( size_t i = 0; i < r.size(); ++i )
			s.append( r[i].nEnd - r[i].nStart, '0' + r[i].nStyle );
		return s;
	}
}

TEST( TextEngineRich, PlainUntilStyled )
{
	TextEngine e;
	e.SetText( "hello" );
	EXPECT_FALSE( e.IsRich() );
	EXPECT_EQ( 0, e.GetStyleAt( TextPos( 0, 3 ) ) );
	EXPECT_EQ( "00000", ids( e, 0 ) );
}

TEST( TextEngineRich, InternSharesEqualStyles )
{
	TextEngine e;
	int a = e.InternStyle( bold() );
	int b = e.InternStyle( bold() );
	EXPECT_EQ( a, b );
	EXPECT_NE( 0, a );
	EXPECT_EQ( 0, e.InternStyle( TextStyle() ) );
	EXPECT_TRUE( e.GetStyle( a ).Has( TextStyle::BOLD ) );
}

TEST( TextEngineRich, SetStyleAndUndo )
{
	TextEngine e;
	e.SetText( "hello world" );
	int b = e.InternStyle( bold() );
	EXPECT_TRUE( e.SetStyle( TextRange( TextPos( 0, 0 ), TextPos( 0, 5 ) ), b ) );
	EXPECT_TRUE( e.IsRich() );
	EXPECT_EQ( "11111000000", ids( e, 0 ) );
	EXPECT_FALSE( e.SetStyle( TextRange( TextPos( 0, 0 ), TextPos( 0, 5 ) ), b ) );	// no change
	EXPECT_TRUE( e.Undo() );
	EXPECT_EQ( "00000000000", ids( e, 0 ) );
	EXPECT_TRUE( e.Redo() );
	EXPECT_EQ( "11111000000", ids( e, 0 ) );
	EXPECT_EQ( "hello world", e.GetText() );
}

TEST( TextEngineRich, TypingTakesTheStyleBefore )
{
	TextEngine e;
	e.SetText( "ab" );
	int b = e.InternStyle( bold() );
	e.SetStyle( TextRange( TextPos( 0, 0 ), TextPos( 0, 1 ) ), b );	// a bold
	e.SetCaret( TextPos( 0, 1 ) );
	e.InsertText( "x" );	// after a: bold
	EXPECT_EQ( "axb", e.GetText() );
	EXPECT_EQ( "110", ids( e, 0 ) );
	e.SetCaret( TextPos( 0, 3 ) );
	e.InsertText( "y" );	// after b: plain
	EXPECT_EQ( "1100", ids( e, 0 ) );
}

TEST( TextEngineRich, TypingStyleIsUsedOnceThenResets )
{
	TextEngine e;
	e.SetText( "ab" );
	int b = e.InternStyle( bold() );
	e.SetCaret( TextPos( 0, 1 ) );
	e.SetTypingStyle( b );
	EXPECT_EQ( b, e.GetInsertStyle() );
	e.InsertText( "X" );
	e.InsertText( "Y" );	// the style before (X, bold)
	EXPECT_EQ( "0110", ids( e, 0 ) );
	EXPECT_EQ( -1, e.GetTypingStyle() );
	e.SetTypingStyle( b );
	e.MoveCaret( TextEngine::MOVE_GRAPHEME, 1 );	// a caret move resets it
	EXPECT_EQ( -1, e.GetTypingStyle() );
}

TEST( TextEngineRich, ChangeStyleKeepsOtherAttributes )
{
	TextEngine e;
	e.SetText( "abcd" );
	int b = e.InternStyle( bold() );
	e.SetStyle( TextRange( TextPos( 0, 0 ), TextPos( 0, 2 ) ), b );
	e.ChangeStyle( TextRange( TextPos( 0, 1 ), TextPos( 0, 3 ) ), toggle_italic, NULL );
	std::vector<TextStyleRun> r;
	e.GetStyleRuns( 0, &r );
	ASSERT_EQ( 4u, r.size() );
	EXPECT_EQ( TextStyle::BOLD, e.GetStyle( r[0].nStyle ).nFlags );
	EXPECT_EQ( TextStyle::BOLD | TextStyle::ITALIC, e.GetStyle( r[1].nStyle ).nFlags );
	EXPECT_EQ( ( uint32_t )TextStyle::ITALIC, e.GetStyle( r[2].nStyle ).nFlags );
	EXPECT_EQ( 0u, e.GetStyle( r[3].nStyle ).nFlags );
}

TEST( TextEngineRich, StylesFollowSplitsAndJoins )
{
	TextEngine e;
	e.SetText( "abcdef" );
	int b = e.InternStyle( bold() );
	e.SetStyle( TextRange( TextPos( 0, 2 ), TextPos( 0, 4 ) ), b );	// cd bold
	e.SetCaret( TextPos( 0, 3 ) );
	e.InsertText( "\n" );	// ab c | d ef
	ASSERT_EQ( 2, e.GetParagraphCount() );
	EXPECT_EQ( "001", ids( e, 0 ) );
	EXPECT_EQ( "100", ids( e, 1 ) );
	e.DeleteBackward();	// join again
	EXPECT_EQ( "abcdef", e.GetText() );
	EXPECT_EQ( "001100", ids( e, 0 ) );
	e.Undo();
	EXPECT_EQ( 2, e.GetParagraphCount() );
	e.Undo();
	EXPECT_EQ( "001100", ids( e, 0 ) );
}

TEST( TextEngineRich, UndoDeleteRestoresStyles )
{
	TextEngine e;
	e.SetText( "one\ntwo\nthree" );
	int b = e.InternStyle( bold() );
	e.SetStyle( TextRange( TextPos( 0, 1 ), TextPos( 2, 2 ) ), b );
	ParagraphStyle h;
	h.nHeading = 2;
	e.SetParagraphStyle( 1, 1, h );
	e.Select( TextRange( TextPos( 0, 2 ), TextPos( 2, 1 ) ) );
	e.DeleteBackward();
	EXPECT_EQ( "onhree", e.GetText() );
	EXPECT_EQ( "011000", ids( e, 0 ) );
	EXPECT_TRUE( e.Undo() );
	EXPECT_EQ( "one\ntwo\nthree", e.GetText() );
	EXPECT_EQ( "011", ids( e, 0 ) );
	EXPECT_EQ( "111", ids( e, 1 ) );
	EXPECT_EQ( "11000", ids( e, 2 ) );
	EXPECT_EQ( 2, e.GetParagraphStyle( 1 ).nHeading );
	EXPECT_EQ( 0, e.GetParagraphStyle( 2 ).nHeading );
}

TEST( TextEngineRich, ParagraphStyleUndoAndHeadingEnter )
{
	TextEngine e;
	e.SetText( "Title" );
	ParagraphStyle h;
	h.nHeading = 1;
	e.SetParagraphStyle( 0, 0, h );
	EXPECT_EQ( 1, e.GetParagraphStyle( 0 ).nHeading );
	e.SetCaret( e.EndPos() );
	e.InsertText( "\n" );	// Enter at the end of a heading: body text
	EXPECT_EQ( 0, e.GetParagraphStyle( 1 ).nHeading );
	e.Undo();
	e.Undo();
	EXPECT_EQ( 0, e.GetParagraphStyle( 0 ).nHeading );
	EXPECT_EQ( 1, e.GetParagraphCount() );
}

TEST( TextEngineRich, HeadingIsTallerAndOffsetsGeometry )
{
	TextEngine e;
	e.SetText( "Body\nBody" );
	double vPlain = e.GetParagraphHeight( 0 );
	e.GetLayout( 0 );
	vPlain = e.GetParagraphHeight( 0 );
	ParagraphStyle h;
	h.nHeading = 1;
	e.SetParagraphStyle( 0, 0, h );
	e.GetLayout( 0 );
	EXPECT_GT( e.GetParagraphHeight( 0 ), vPlain * 1.5 );
	// The caret is inside the heading's text, below its top padding
	TextRect r = e.GetCaretRect( TextPos( 0, 0 ) );
	EXPECT_GT( r.y, 0.0 );
	EXPECT_EQ( TextPos( 0, 0 ), e.HitTest( 0, r.y + r.h / 2 ) );
}

TEST( TextEngineRich, ListsIndentAndNumber )
{
	TextEngine e;
	e.SetText( "a\nb\nc\nd" );
	ParagraphStyle l;
	l.nList = ParagraphStyle::LIST_NUMBER;
	e.SetParagraphStyle( 0, 2, l );
	EXPECT_EQ( "1.", e.GetListMarker( 0 ) );
	EXPECT_EQ( "3.", e.GetListMarker( 2 ) );
	EXPECT_EQ( "", e.GetListMarker( 3 ) );
	EXPECT_EQ( ( double )TextEngine::INDENT_STEP, e.GetParagraphIndent( 0 ) );
	TextRect r = e.GetCaretRect( TextPos( 1, 0 ) );
	EXPECT_GE( r.x, ( double )TextEngine::INDENT_STEP );
	EXPECT_EQ( TextPos( 1, 0 ), e.HitTest( r.x, r.y + r.h / 2 ) );
	l.nIndent = 1;
	e.SetParagraphStyle( 1, 1, l );	// a nested item doesn't count
	EXPECT_EQ( "1.", e.GetListMarker( 1 ) );
	EXPECT_EQ( "2.", e.GetListMarker( 2 ) );
	l.nList = ParagraphStyle::LIST_BULLET;
	l.nIndent = 0;
	e.SetParagraphStyle( 3, 3, l );
	EXPECT_EQ( "\xe2\x80\xa2", e.GetListMarker( 3 ) );
}

TEST( TextEngineRich, InsertRichAndGetRichRoundTrip )
{
	TextEngine a;
	a.SetText( "xx\nyy" );
	int b = a.InternStyle( bold() );
	a.SetStyle( TextRange( TextPos( 0, 1 ), TextPos( 1, 1 ) ), b );
	ParagraphStyle q;
	q.bQuote = true;
	a.SetParagraphStyle( 1, 1, q );
	std::string cText;
	std::vector<int> cStyles;
	std::vector<ParagraphStyle> cParas;
	a.GetRich( TextRange( TextPos( 0, 0 ), a.EndPos() ), &cText, &cStyles, &cParas );
	EXPECT_EQ( "xx\nyy", cText );
	ASSERT_EQ( 1u, cParas.size() );
	EXPECT_TRUE( cParas[0].bQuote );

	TextEngine c;
	c.SetText( "[]" );
	c.SetCaret( TextPos( 0, 1 ) );
	int b2 = c.InternStyle( a.GetStyle( b ) );
	for( size_t i = 0; i < cStyles.size(); ++i )
		if( cStyles[i] == b )
			cStyles[i] = b2;
	c.InsertRich( cText, cStyles, cParas );
	EXPECT_EQ( "[xx\nyy]", c.GetText() );
	EXPECT_EQ( "001", ids( c, 0 ) );
	EXPECT_EQ( "100", ids( c, 1 ) );
	EXPECT_TRUE( c.GetParagraphStyle( 1 ).bQuote );
	c.Undo();
	EXPECT_EQ( "[]", c.GetText() );
}

TEST( TextEngineRich, TypingCoalescesWithStyles )
{
	TextEngine e;
	e.SetText( "" );
	e.SetTypingStyle( e.InternStyle( bold() ) );
	e.InsertText( "a" );
	e.InsertText( "b" );
	e.InsertText( "c" );
	EXPECT_EQ( "111", ids( e, 0 ) );
	e.DeleteBackward();
	e.Undo();
	EXPECT_EQ( "111", ids( e, 0 ) );
	e.Undo();	// the typing, as one step
	EXPECT_EQ( "", e.GetText() );
	e.Redo();
	EXPECT_EQ( "111", ids( e, 0 ) );
}
