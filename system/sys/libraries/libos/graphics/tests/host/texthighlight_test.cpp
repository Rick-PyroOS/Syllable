// graphics::TextHighlighter, and TextEngine's highlighting, on the host

#include <graphics/textengine.h>
#include <graphics/texthighlight.h>
#include <gtest/gtest.h>
#include <pango/pangocairo.h>
#include <algorithm>

using namespace graphics;

namespace
{
	// One letter per byte: . text, c comment, s string, n number,
	// k keyword, t type, C constant, p preprocessor, f function,
	// v variable, T tag, a attribute, + inserted, - deleted
	std::string letters( const std::vector<uint8_t>& k )
	{
		static const char az[] = ".csnktCpfvTa+-";
		std::string r;
		for( size_t i = 0; i < k.size(); ++i )
			r += k[i] < TOKEN_COUNT ? az[k[i]] : '?';
		return r;
	}

	std::string kinds( const char* pzLang, const std::string& cLine, uint32_t nState = 0, uint32_t* pnOut = NULL )
	{
		const TextHighlighter* h = TextHighlighter::Find( pzLang );
		EXPECT_TRUE( h != NULL ) << pzLang;
		if( h == NULL )
			return std::string();
		std::vector<uint8_t> k( cLine.size() );
		uint32_t n = h->Parse( cLine.data(), cLine.size(), k.data(), nState );
		if( pnOut != NULL )
			*pnOut = n;
		return letters( k );
	}

	bool has_foreground( TextEngine& e, int nPara )
	{
		PangoAttrList* psList = pango_layout_get_attributes( e.GetLayout( nPara ) );
		if( psList == NULL )
			return false;
		PangoAttrIterator* i = pango_attr_list_get_iterator( psList );
		bool b = false;
		do
		{
			if( pango_attr_iterator_get( i, PANGO_ATTR_FOREGROUND ) != NULL )
				b = true;
		}
		while( pango_attr_iterator_next( i ) );
		pango_attr_iterator_destroy( i );
		return b;
	}
}

TEST( TextHighlight, FindsLanguagesByNameAndExtension )
{
	EXPECT_STREQ( "cpp", TextHighlighter::Find( "C++" )->GetName() );
	EXPECT_STREQ( "cpp", TextHighlighter::Find( ".hpp" )->GetName() );
	EXPECT_STREQ( "python", TextHighlighter::Find( "py" )->GetName() );
	EXPECT_STREQ( "html", TextHighlighter::Find( "xml" )->GetName() );
	EXPECT_STREQ( "make", TextHighlighter::Find( "Makefile" )->GetName() );
	EXPECT_STREQ( "javascript", TextHighlighter::Find( "ts {title=x}" )->GetName() );
	EXPECT_TRUE( TextHighlighter::Find( "cobol" ) == NULL );
	EXPECT_TRUE( TextHighlighter::Find( "" ) == NULL );
	std::vector<std::string> c;
	TextHighlighter::GetLanguages( &c );
	EXPECT_EQ( 16u, c.size() );
	EXPECT_TRUE( std::is_sorted( c.begin(), c.end() ) );
}

// Each line with its kinds, letter by letter
TEST( TextHighlight, Languages )
{
	EXPECT_EQ( "pppppppp.ssssssssssss", kinds( "cpp", "#include <gui/view.h>" ) );
	EXPECT_EQ( "kkkkkk.ttt.fff..nn.......ccccccc", kinds( "cpp", "return int foo( 42, x ); // done" ) );
	EXPECT_EQ( "tttttt......kkk.....ffffff..ssssss..nnnn..nnnnnnn...",
		   kinds( "cpp", "Window* w = new os::Button( \"a\\\"b\", 0x2A, 1.5e-3f );" ) );
	// MACROS aren't types; Syllable's own types are
	EXPECT_EQ( "...........tttttt...CCCCCCC", kinds( "cpp", "MAX_SIZE + uint32 + nullptr" ) );
	EXPECT_EQ( "pppppppppp", kinds( "python", "@dataclass" ) );
	EXPECT_EQ( "kkk.ffff........kkkkkk.CCCC.ccc", kinds( "python", "def main(self): return None # c" ) );
	// '#' starts a shell comment only at a word's start
	EXPECT_EQ( "kk......vvvvv....kkkk..........sss.ccc", kinds( "sh", "if [ -n $HOME ]; then echo a#b 'x' # c" ) );
	EXPECT_EQ( "fffff.....", kinds( "make", "all.o: x.c" ) );
	EXPECT_EQ( "..vvvvv.vvvvvvv....vv", kinds( "make", "\t@$(CC) $(OBJS) -o $@" ) );
	EXPECT_EQ( ".aaaaa..nn..aaa..sss..aaa..CCCC.", kinds( "json", "{\"key\": 42, \"v\": \"s\", \"t\": true}" ) );
	EXPECT_EQ( "kkkkkk......kkkk...kkkkk......sssssss..cccc", kinds( "sql", "SELECT name FROM t WHERE id = 'it''s'; -- c" ) );
	EXPECT_EQ( "vvvvvv....CCCC.kk......", kinds( "ruby", "@items << :foo if done?" ) );
	EXPECT_EQ( "pppppppppppppppp.kk...tt......tt.ttt....ffffffff.ssss..sss....",
		   kinds( "rust", "#[derive(Debug)] fn f<'a>(x: &'a str) { println!(\"{}\", 'c'); }" ) );
	EXPECT_EQ( "kk.vv...vvvvvvv..vv...vv.", kinds( "perl", "my $x = $#items; @a = %h;" ) );
	EXPECT_EQ( "kkkk.ffff.....kkk...tttttt...sssss..", kinds( "go", "func main() { var s string = `raw` }" ) );
	EXPECT_EQ( "TTTTT.TTTTTTTTTT...aaaaa..nnnn.kkkkkkkkkk..aaaaaa..nnnnn...",
		   kinds( "css", "a.top .nav:hover { color: #fff !important; margin: 0.5em; }" ) );
	EXPECT_EQ( "TT.aaaa.sssT...CCCCC....TTTT", kinds( "html", "<a href=\"x\">hi &amp; bye</a>" ) );
	EXPECT_EQ( "kkkkk.......kkkkk.fffff.sss...cccc", kinds( "js", "const $el = await fetch(`u`); // c" ) );
	EXPECT_EQ( "ppppppppppp", kinds( "diff", "@@ -1 +1 @@" ) );
	EXPECT_EQ( "+++", kinds( "diff", "+ab" ) );
	EXPECT_EQ( "---", kinds( "diff", "-ab" ) );
	EXPECT_EQ( "kkkkk", kinds( "diff", "--- a" ) );
}

// What runs over lines: the state one line returns goes into the next
TEST( TextHighlight, StateCarriesOverLines )
{
	uint32_t n = 0, n2 = 0;
	EXPECT_EQ( "...cccc", kinds( "c", "x; /* a", 0, &n ) );
	EXPECT_NE( 0u, n );
	EXPECT_EQ( "ccccc", kinds( "c", "still", n, &n2 ) );
	EXPECT_EQ( n, n2 );
	EXPECT_EQ( "cccc.kk", kinds( "c", "a */ if", n2, &n ) );
	EXPECT_EQ( 0u, n );

	EXPECT_EQ( "....ssssss", kinds( "python", "x = \"\"\"doc", 0, &n ) );
	EXPECT_NE( 0u, n );
	EXPECT_EQ( "sssssss.ccc", kinds( "python", "more\"\"\" # c", n, &n2 ) );
	EXPECT_EQ( 0u, n2 );

	// A JavaScript template string goes on; a C string only after a '\'
	EXPECT_EQ( "....sss", kinds( "js", "x = `ab", 0, &n ) );
	EXPECT_EQ( "ss.nn", kinds( "js", "c` 42", n ) );
	EXPECT_EQ( "....sss", kinds( "c", "x = \"ab", 0, &n ) );
	EXPECT_EQ( 0u, n );

	kinds( "html", "x <!-- a", 0, &n );
	EXPECT_EQ( "ccccc.TT", kinds( "html", "b --> <i", n ) );
	kinds( "html", "<img", 0, &n );
	EXPECT_EQ( "aaa.sss.TT", kinds( "html", "src=\"a\" />", n ) );
}

TEST( TextHighlight, EngineHighlightsWholeText )
{
	TextEngine e;
	e.SetText( "int a; /* one\ntwo */ int b;" );
	std::vector<uint8_t> k;
	e.GetTokens( 1, &k );
	EXPECT_TRUE( k.empty() );
	EXPECT_TRUE( e.SetHighlightLanguage( "c" ) );
	EXPECT_EQ( "c", e.GetHighlightLanguage() );
	e.GetTokens( 1, &k );
	EXPECT_EQ( "cccccc.ttt...", letters( k ) );
	EXPECT_TRUE( has_foreground( e, 1 ) );

	// Closing the comment early recolours the next line
	e.Insert( TextPos( 0, 13 ), " */" );
	e.GetTokens( 1, &k );
	EXPECT_EQ( ".......ttt...", letters( k ) );

	// And undoing that puts it back
	EXPECT_TRUE( e.Undo() );
	e.GetTokens( 1, &k );
	EXPECT_EQ( 'c', letters( k )[0] );

	EXPECT_FALSE( e.SetHighlightLanguage( "cobol" ) );
	e.GetTokens( 1, &k );
	EXPECT_TRUE( k.empty() );
	EXPECT_FALSE( has_foreground( e, 1 ) );
}

TEST( TextHighlight, EngineReparsesOnlyWhatChanged )
{
	TextEngine e;
	std::string c;
	for( int i = 0; i < 2000; ++i )
		c += "int x = 1; // line\n";
	e.SetText( c );
	e.SetHighlightLanguage( "cpp" );
	std::vector<uint8_t> k;
	e.GetTokens( 1999, &k );
	EXPECT_EQ( 't', letters( k )[0] );
	// An edit at the end doesn't change the tokens of lines before it
	e.Insert( TextPos( 1999, 0 ), "x" );
	e.GetTokens( 1999, &k );
	EXPECT_EQ( '.', letters( k )[0] );
	e.GetTokens( 0, &k );
	EXPECT_EQ( 't', letters( k )[0] );
}

TEST( TextHighlight, CodeParagraphsInRichText )
{
	TextEngine e;
	e.SetText( "Intro\nint x;\nreturn 0;\nAfter" );
	ParagraphStyle ps;
	ps.bCode = true;
	ps.cLanguage = "cpp";
	e.SetParagraphStyle( 1, 2, ps );
	std::vector<uint8_t> k;
	e.GetTokens( 0, &k );
	EXPECT_TRUE( k.empty() );
	e.GetTokens( 1, &k );
	EXPECT_EQ( "ttt...", letters( k ) );
	e.GetTokens( 2, &k );
	EXPECT_EQ( "kkkkkk.n.", letters( k ) );
	// The block is indented and padded
	EXPECT_GT( e.GetParagraphIndent( 1 ), 0.0 );
	for( int i = 0; i < e.GetParagraphCount(); ++i )
		e.GetLayout( i );
	double vPlain = e.GetParagraphHeight( 3 );
	EXPECT_GT( e.GetParagraphHeight( 1 ), vPlain );	// first line: padding above
	EXPECT_GT( e.GetParagraphHeight( 2 ), vPlain );	// last line: padding below

	// Enter in a code block makes another code line, and the edges move
	e.SetCaret( TextPos( 1, 6 ) );
	e.InsertText( "\n" );
	EXPECT_TRUE( e.GetParagraphStyle( 2 ).bCode );
	EXPECT_EQ( "cpp", e.GetParagraphStyle( 2 ).cLanguage );
	for( int i = 0; i < e.GetParagraphCount(); ++i )
		e.GetLayout( i );
	// A middle line has no padding (a monospace line may be a little
	// taller than the body font's)
	EXPECT_NEAR( vPlain, e.GetParagraphHeight( 2 ), 1.0 );
	EXPECT_LT( e.GetParagraphHeight( 2 ), e.GetParagraphHeight( 1 ) );
	EXPECT_GT( e.GetParagraphHeight( 1 ), vPlain );
	EXPECT_GT( e.GetParagraphHeight( 3 ), vPlain );	// a middle line
	// Draw it (the shading and the selection redraw)
	cairo_surface_t* s = cairo_image_surface_create( CAIRO_FORMAT_ARGB32, 300, 200 );
	cairo_t* cr = cairo_create( s );
	e.SetWidth( 300 );
	e.SelectAll();
	e.Draw( cr, 0, 0, 0, 200, TextDrawStyle() );
	cairo_destroy( cr );
	cairo_surface_destroy( s );
}

TEST( TextHighlight, ThemeFollowsTextColour )
{
	TextEngine e;
	e.SetText( "if x" );
	e.SetHighlightLanguage( "c" );
	cairo_surface_t* s = cairo_image_surface_create( CAIRO_FORMAT_ARGB32, 100, 40 );
	cairo_t* cr = cairo_create( s );
	TextDrawStyle sDark;	// black text: the light theme
	e.Draw( cr, 0, 0, 0, 40, sDark );
	PangoAttrIterator* i = pango_attr_list_get_iterator( pango_layout_get_attributes( e.GetLayout( 0 ) ) );
	PangoAttrColor* a = ( PangoAttrColor* )pango_attr_iterator_get( i, PANGO_ATTR_FOREGROUND );
	ASSERT_TRUE( a != NULL );
	guint16 nLight = a->color.red;
	pango_attr_iterator_destroy( i );
	TextDrawStyle sLightText;
	sLightText.sText = TextColour( 0.9, 0.9, 0.9 );
	e.Draw( cr, 0, 0, 0, 40, sLightText );
	i = pango_attr_list_get_iterator( pango_layout_get_attributes( e.GetLayout( 0 ) ) );
	a = ( PangoAttrColor* )pango_attr_iterator_get( i, PANGO_ATTR_FOREGROUND );
	ASSERT_TRUE( a != NULL );
	EXPECT_NE( nLight, a->color.red );
	pango_attr_iterator_destroy( i );
	cairo_destroy( cr );
	cairo_surface_destroy( s );
}

TEST( TextHighlight, TabWidth )
{
	TextEngine e;
	e.SetText( "\tx" );
	double v8 = e.GetCaretRect( TextPos( 0, 1 ) ).x;
	e.SetTabWidth( 2 );
	EXPECT_EQ( 2, e.GetTabWidth() );
	double v2 = e.GetCaretRect( TextPos( 0, 1 ) ).x;
	EXPECT_GT( v2, 0.0 );
	EXPECT_LT( v2, v8 );
}

TEST( TextHighlight, LigaturesOff )
{
	TextEngine e;
	e.SetText( "a -> b" );
	EXPECT_TRUE( e.GetLigatures() );
	EXPECT_TRUE( pango_layout_get_attributes( e.GetLayout( 0 ) ) == NULL );
	e.SetLigatures( false );
	PangoAttrList* psList = pango_layout_get_attributes( e.GetLayout( 0 ) );
	ASSERT_TRUE( psList != NULL );
	PangoAttrIterator* i = pango_attr_list_get_iterator( psList );
	EXPECT_TRUE( pango_attr_iterator_get( i, PANGO_ATTR_FONT_FEATURES ) != NULL );
	pango_attr_iterator_destroy( i );
	e.SetLigatures( true );
	EXPECT_TRUE( pango_layout_get_attributes( e.GetLayout( 0 ) ) == NULL );
}
