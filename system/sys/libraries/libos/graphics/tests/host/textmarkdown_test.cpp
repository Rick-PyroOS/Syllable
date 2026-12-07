// graphics::TextToMarkdown() and MarkdownToRich() on the host

#include <graphics/textengine.h>
#include <graphics/textmarkdown.h>
#include <gtest/gtest.h>

using namespace graphics;

namespace
{
	// Markdown into a fresh engine, as RichTextControl::SetMarkdown() does
	void load( TextEngine& e, const std::string& c )
	{
		std::string cText;
		std::vector<int> cStyles;
		std::vector<ParagraphStyle> cParas;
		ParagraphStyle sFirst;
		MarkdownToRich( c, e, &cText, &cStyles, &cParas, &sFirst );
		e.SetText( "" );
		e.SetParagraphStyle( 0, 0, sFirst );
		e.InsertRich( cText, cStyles, cParas );
		e.ClearUndo();
	}

	std::string save( TextEngine& e )
	{
		return TextToMarkdown( e, TextRange( TextPos( 0, 0 ), e.EndPos() ) );
	}

	uint32_t flags_at( TextEngine& e, int nPara, int nOffset )
	{
		std::vector<TextStyleRun> r;
		e.GetStyleRuns( nPara, &r );
		for( size_t i = 0; i < r.size(); ++i )
			if( nOffset >= r[i].nStart && nOffset < r[i].nEnd )
				return e.GetStyle( r[i].nStyle ).nFlags;
		return 0;
	}
}

TEST( TextMarkdown, InlineStyles )
{
	TextEngine e;
	load( e, "plain **bold** *it* ~~gone~~ `code` <u>under</u>" );
	EXPECT_EQ( "plain bold it gone code under", e.GetText() );
	EXPECT_EQ( 0u, flags_at( e, 0, 0 ) );
	EXPECT_EQ( ( uint32_t )TextStyle::BOLD, flags_at( e, 0, 6 ) );
	EXPECT_EQ( ( uint32_t )TextStyle::ITALIC, flags_at( e, 0, 11 ) );
	EXPECT_EQ( ( uint32_t )TextStyle::STRIKETHROUGH, flags_at( e, 0, 14 ) );
	EXPECT_EQ( ( uint32_t )TextStyle::MONOSPACE, flags_at( e, 0, 19 ) );
	EXPECT_EQ( ( uint32_t )TextStyle::UNDERLINE, flags_at( e, 0, 24 ) );
}

// Spaces at a styled run's ends are written outside its markers: Markdown
// readers don't take "** b **" as bold
TEST( TextMarkdown, SpacesOutsideMarkers )
{
	TextEngine e;
	load( e, "a** b **c" );
	EXPECT_EQ( "a b c", e.GetText() );
	EXPECT_EQ( ( uint32_t )TextStyle::BOLD, flags_at( e, 0, 1 ) );
	EXPECT_EQ( "a **b** c", save( e ) );

	load( e, "*it*** bold text: ** **x**" );
	EXPECT_EQ( "*it* **bold text:**  **x**", save( e ) );
	// What was written reads back the same, but for the spaces' bold
	TextEngine f;
	load( f, save( e ) );
	EXPECT_EQ( e.GetText(), f.GetText() );
	EXPECT_EQ( ( uint32_t )TextStyle::BOLD, flags_at( f, 0, 3 ) );

	load( e, "`a b ` **end **" );
	EXPECT_EQ( "`a b ` **end** ", save( e ) );
}

TEST( TextMarkdown, Blocks )
{
	TextEngine e;
	load( e, "# Title\n\nFirst line\njoined line\n\n- one\n- two\n  - nested\n1. first\n2. second\n\n> quoted" );
	ASSERT_EQ( 8, e.GetParagraphCount() );
	EXPECT_EQ( 1, e.GetParagraphStyle( 0 ).nHeading );
	EXPECT_EQ( "Title", e.GetParagraph( 0 ) );
	EXPECT_EQ( "First line joined line", e.GetParagraph( 1 ) );
	EXPECT_EQ( ParagraphStyle::LIST_BULLET, e.GetParagraphStyle( 2 ).nList );
	EXPECT_EQ( 1, e.GetParagraphStyle( 4 ).nIndent );
	EXPECT_EQ( "nested", e.GetParagraph( 4 ) );
	EXPECT_EQ( ParagraphStyle::LIST_NUMBER, e.GetParagraphStyle( 5 ).nList );
	EXPECT_EQ( "2.", e.GetListMarker( 6 ) );
	EXPECT_TRUE( e.GetParagraphStyle( 7 ).bQuote );
	EXPECT_EQ( "quoted", e.GetParagraph( 7 ) );
}

TEST( TextMarkdown, LinksAndEscapes )
{
	TextEngine e;
	load( e, "see [the **docs**](http://pyro/docs) and 2\\*3 \\# not a heading" );
	EXPECT_EQ( "see the docs and 2*3 # not a heading", e.GetText() );
	std::vector<TextStyleRun> r;
	e.GetStyleRuns( 0, &r );
	ASSERT_GE( r.size(), 3u );
	EXPECT_EQ( "http://pyro/docs", e.GetStyle( r[1].nStyle ).cLink );
	EXPECT_TRUE( e.GetStyle( r[2].nStyle ).Has( TextStyle::BOLD ) );
	EXPECT_EQ( "http://pyro/docs", e.GetStyle( r[2].nStyle ).cLink );
}

TEST( TextMarkdown, RoundTrips )
{
	const char* apz[] = {
		"# Title\n\nSome **bold** and *italic* and **both *nested***.",
		"- one\n- two\n  - nested\n- three",
		"1. a\n2. b\n3. c",
		"> a quote\n> more quote",
		"> two quote\n>\n> paragraphs",
		"Code: `x * y` and [a link](http://a/b) and ~~strike~~ and <u>under</u>",
		"Escapes: 2\\*3, \\[x\\], a\\_b",
		"\\# not a heading\n\n\\- not a list\n\n3\\. not a number",
	};
	for( size_t i = 0; i < sizeof( apz ) / sizeof( apz[0] ); ++i )
	{
		TextEngine e;
		load( e, apz[i] );
		std::string c = save( e );
		TextEngine f;
		load( f, c );
		EXPECT_EQ( e.GetText(), f.GetText() ) << apz[i] << "\n-> " << c;
		EXPECT_EQ( c, save( f ) ) << apz[i];
		for( int n = 0; n < e.GetParagraphCount(); ++n )
			EXPECT_TRUE( e.GetParagraphStyle( n ) == f.GetParagraphStyle( n ) ) << apz[i] << " paragraph " << n;
	}
}

TEST( TextMarkdown, ExportOfEditedText )
{
	TextEngine e;
	e.SetText( "Hello world" );
	TextStyle b;
	b.nFlags = TextStyle::BOLD;
	TextStyle bi;
	bi.nFlags = TextStyle::BOLD | TextStyle::ITALIC;
	e.SetStyle( TextRange( TextPos( 0, 0 ), TextPos( 0, 5 ) ), e.InternStyle( b ) );
	e.SetStyle( TextRange( TextPos( 0, 3 ), TextPos( 0, 5 ) ), e.InternStyle( bi ) );
	EXPECT_EQ( "**Hel*lo*** world", save( e ) );
	ParagraphStyle h;
	h.nHeading = 2;
	e.SetParagraphStyle( 0, 0, h );
	EXPECT_EQ( "## **Hel*lo*** world", save( e ) );
}
