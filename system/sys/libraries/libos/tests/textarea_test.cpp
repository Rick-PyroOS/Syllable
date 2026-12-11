/*  os::TextField's multi-line mode and os::TextArea, without a window:
 *  paragraphs, byte offsets across paragraph breaks, Enter and
 *  Ctrl+Enter, line movement, pasted line endings and the scroll offset.
 *  TextField is a View, which needs an os::Application, so these run
 *  under LibosGuiTests.
 */

#include <gtest/gtest.h>

#include <gui/textfield.h>
#include <gui/window.h>

#include <string>

using namespace os;

namespace
{
	void key( TextField& cField, char nKey, uint32 nQualifiers = 0 )
	{
		char az[2] = { nKey, '\0' };
		cField.KeyDown( az, az, nQualifiers );
	}
}

TEST( TextAreaTest, KeepsParagraphs )
{
	TextArea cArea( Rect( 0, 0, 299, 199 ), "area", "one\ntwo\nthree" );
	EXPECT_TRUE( cArea.IsMultiLine() );
	EXPECT_TRUE( cArea.IsWordWrap() );
	EXPECT_EQ( 3, cArea.GetLineCount() );
	EXPECT_STREQ( "one\ntwo\nthree", cArea.GetText().c_str() );
}

TEST( TextAreaTest, SingleLineFlattensNewlines )
{
	TextField cField( Rect( 0, 0, 199, 23 ), "field" );
	cField.Insert( "a\nb\r\nc" );
	EXPECT_EQ( 1, cField.GetLineCount() );
	EXPECT_EQ( std::string::npos, std::string( cField.GetText().c_str() ).find( '\n' ) );
}

TEST( TextAreaTest, OffsetsCountParagraphBreaks )
{
	TextArea cArea( Rect( 0, 0, 299, 199 ), "area", "abc\ndef" );
	cArea.Select( 2, 5 );	// "c\nd"
	EXPECT_STREQ( "c\nd", cArea.GetSelectedText().c_str() );
	int nStart = -1, nEnd = -1;
	cArea.GetSelection( &nStart, &nEnd );
	EXPECT_EQ( 2, nStart );
	EXPECT_EQ( 5, nEnd );
	cArea.SetCaretPos( 4 );	// start of "def"
	EXPECT_EQ( 4, cArea.GetCaretPos() );
	cArea.SetCaretPos( 100 );	// clamped to the end
	EXPECT_EQ( 7, cArea.GetCaretPos() );
}

TEST( TextAreaTest, EnterInsertsAndCtrlEnterCommits )
{
	TextArea cArea( Rect( 0, 0, 299, 199 ), "area", "ab" );
	int nCommits = 0;
	String cCommitted;
	cArea.on_commit( [&]( const String& c ) { ++nCommits; cCommitted = c; } );
	cArea.SetCaretPos( 1 );
	key( cArea, VK_ENTER );
	EXPECT_STREQ( "a\nb", cArea.GetText().c_str() );
	EXPECT_EQ( 2, cArea.GetLineCount() );
	EXPECT_EQ( 0, nCommits );
	key( cArea, VK_ENTER, QUAL_CTRL );
	EXPECT_EQ( 1, nCommits );
	EXPECT_STREQ( "a\nb", cCommitted.c_str() );
	EXPECT_TRUE( cArea.Undo() );
	EXPECT_STREQ( "ab", cArea.GetText().c_str() );
}

TEST( TextAreaTest, UpDownHomeEnd )
{
	TextArea cArea( Rect( 0, 0, 299, 199 ), "area", "first\nsecond\nthird" );
	cArea.SetCaretPos( 2 );	// fi|rst
	key( cArea, VK_DOWN_ARROW );
	EXPECT_EQ( 1, cArea.GetCaretPos() / 7 );	// on "second" (offsets 6..12)
	EXPECT_GE( cArea.GetCaretPos(), 6 );
	EXPECT_LE( cArea.GetCaretPos(), 12 );
	key( cArea, VK_HOME );
	EXPECT_EQ( 6, cArea.GetCaretPos() );
	key( cArea, VK_END );
	EXPECT_EQ( 12, cArea.GetCaretPos() );
	key( cArea, VK_UP_ARROW );
	EXPECT_LE( cArea.GetCaretPos(), 5 );
	key( cArea, VK_END, QUAL_CTRL );
	EXPECT_EQ( 18, cArea.GetCaretPos() );
	key( cArea, VK_HOME, QUAL_CTRL );
	EXPECT_EQ( 0, cArea.GetCaretPos() );
	key( cArea, VK_DOWN_ARROW, QUAL_SHIFT );
	int nStart, nEnd;
	cArea.GetSelection( &nStart, &nEnd );
	EXPECT_EQ( 0, nStart );
	EXPECT_GE( nEnd, 6 );
}

TEST( TextAreaTest, PastedLineEndingsBecomeParagraphs )
{
	TextArea cArea( Rect( 0, 0, 299, 199 ), "area" );
	cArea.Insert( "a\r\nb\rc\nd" );
	EXPECT_STREQ( "a\nb\nc\nd", cArea.GetText().c_str() );
	EXPECT_EQ( 4, cArea.GetLineCount() );
}

TEST( TextAreaTest, TabInsertsOnlyWhenAsked )
{
	TextArea cArea( Rect( 0, 0, 299, 199 ), "area" );
	key( cArea, VK_TAB );
	EXPECT_TRUE( cArea.IsEmpty() );
	cArea.SetTabInserts( true );
	key( cArea, VK_TAB );
	EXPECT_STREQ( "\t", cArea.GetText().c_str() );
}

TEST( TextAreaTest, ScrollsToTheCaret )
{
	std::string c;
	for( int i = 0; i < 200; ++i )
		c += "line " + std::to_string( i ) + "\n";
	TextArea cArea( Rect( 0, 0, 299, 99 ), "area", c.c_str() );
	EXPECT_EQ( 201, cArea.GetLineCount() );
	EXPECT_EQ( 0.0f, cArea.GetScrollOffset() );
	key( cArea, VK_END, QUAL_CTRL );
	float vEnd = cArea.GetScrollOffset();
	EXPECT_GT( vEnd, 1000.0f );
	cArea.SetScrollOffset( -50 );	// clamped
	EXPECT_EQ( 0.0f, cArea.GetScrollOffset() );
	cArea.SetScrollOffset( 1e9 );
	EXPECT_NEAR( vEnd, cArea.GetScrollOffset(), 2.0f );
	key( cArea, VK_HOME, QUAL_CTRL );
	EXPECT_EQ( 0.0f, cArea.GetScrollOffset() );
}

TEST( TextAreaTest, WrapKeepsParagraphsButAddsLines )
{
	TextArea cArea( Rect( 0, 0, 119, 199 ), "area" );
	cArea.SetText( "a long paragraph that will need to wrap across several displayed lines in a narrow area" );
	EXPECT_EQ( 1, cArea.GetLineCount() );
	cArea.SetCaretPos( 0 );
	key( cArea, VK_DOWN_ARROW );	// a displayed line, same paragraph
	EXPECT_GT( cArea.GetCaretPos(), 0 );
	cArea.SetWordWrap( false );
	cArea.SetCaretPos( 0 );
	key( cArea, VK_DOWN_ARROW );	// one line: nowhere to go
	EXPECT_EQ( 1, cArea.GetLineCount() );
}
