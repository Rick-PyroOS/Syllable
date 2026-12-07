/*  os::RichTextControl without a window: formatting the selection and the
 *  typing style, paragraph styles, the keyboard shortcuts, Markdown in
 *  and out.  A View needs an os::Application, so these run under
 *  LibosGuiTests.
 */

#include <gtest/gtest.h>

#include <gui/richtextcontrol.h>
#include <gui/window.h>

#include <string>

using namespace os;
using graphics::TextStyle;
using graphics::ParagraphStyle;

namespace
{
	void key( TextField& cField, char nKey, uint32 nQualifiers = 0, const char* pzRaw = NULL )
	{
		char az[2] = { nKey, '\0' };
		cField.KeyDown( az, pzRaw != NULL ? pzRaw : az, nQualifiers );
	}

	void type( TextField& cField, const char* pz )
	{
		for( ; *pz != '\0'; ++pz )
			key( cField, *pz );
	}
}

TEST( RichTextControlTest, MarkdownInAndOut )
{
	RichTextControl c( Rect( 0, 0, 399, 299 ), "rich" );
	c.SetMarkdown( "# Title\n\nSome **bold** text.\n\n- one\n- two" );
	EXPECT_STREQ( "Title\nSome bold text.\none\ntwo", c.GetText().c_str() );
	EXPECT_EQ( 4, c.GetLineCount() );
	EXPECT_STREQ( "# Title\n\nSome **bold** text.\n\n- one\n- two", c.GetMarkdown().c_str() );
	EXPECT_FALSE( c.CanUndo() );
}

TEST( RichTextControlTest, ToggleBoldOnSelection )
{
	RichTextControl c( Rect( 0, 0, 399, 299 ), "rich" );
	c.SetText( "hello world" );
	c.Select( 0, 5 );
	c.ToggleBold();
	EXPECT_STREQ( "**hello** world", c.GetMarkdown().c_str() );
	EXPECT_TRUE( c.GetCurrentStyle().Has( TextStyle::BOLD ) );
	c.ToggleBold();	// all bold: off again
	EXPECT_STREQ( "hello world", c.GetMarkdown().c_str() );
	c.Select( 3, 8 );	// part bold: all on
	c.Undo();
	EXPECT_STREQ( "**hello** world", c.GetMarkdown().c_str() );
}

TEST( RichTextControlTest, ShortcutsAndTypingStyle )
{
	RichTextControl c( Rect( 0, 0, 399, 299 ), "rich" );
	type( c, "a" );
	key( c, 0x02, QUAL_CTRL, "b" );	// Ctrl+B with no selection: what comes next
	type( c, "bc" );
	key( c, 0x02, QUAL_CTRL, "b" );
	type( c, "d" );
	EXPECT_STREQ( "a**bc**d", c.GetMarkdown().c_str() );
	c.SelectAll();
	key( c, 0x09, QUAL_CTRL, "i" );
	EXPECT_STREQ( "*a**bc**d*", c.GetMarkdown().c_str() );
}

TEST( RichTextControlTest, HeadingsAndEnter )
{
	RichTextControl c( Rect( 0, 0, 399, 299 ), "rich" );
	type( c, "Title" );
	key( c, 0x01, QUAL_CTRL, "1" );
	EXPECT_EQ( 1, c.GetCurrentParagraphStyle().nHeading );
	key( c, VK_ENTER );
	type( c, "body" );
	EXPECT_EQ( 0, c.GetCurrentParagraphStyle().nHeading );
	EXPECT_STREQ( "# Title\n\nbody", c.GetMarkdown().c_str() );
}

TEST( RichTextControlTest, MarkdownBlockShortcuts )
{
	RichTextControl c( Rect( 0, 0, 399, 299 ), "rich" );
	type( c, "## Section" );
	EXPECT_EQ( 2, c.GetCurrentParagraphStyle().nHeading );
	EXPECT_STREQ( "Section", c.GetText().c_str() );
	key( c, VK_ENTER );
	type( c, "- first" );
	EXPECT_EQ( ParagraphStyle::LIST_BULLET, c.GetCurrentParagraphStyle().nList );
	key( c, VK_ENTER );
	type( c, "second" );
	EXPECT_EQ( ParagraphStyle::LIST_BULLET, c.GetCurrentParagraphStyle().nList );
	key( c, VK_TAB );	// nest
	EXPECT_EQ( 1, c.GetCurrentParagraphStyle().nIndent );
	key( c, VK_TAB, QUAL_SHIFT );
	EXPECT_EQ( 0, c.GetCurrentParagraphStyle().nIndent );
	key( c, VK_ENTER );
	key( c, VK_ENTER );	// an empty item ends the list
	EXPECT_EQ( ParagraphStyle::LIST_NONE, c.GetCurrentParagraphStyle().nList );
	type( c, "after" );
	EXPECT_STREQ( "## Section\n\n- first\n- second\n\nafter", c.GetMarkdown().c_str() );
	c.SetMarkdownShortcuts( false );
	key( c, VK_ENTER );
	type( c, "# no" );
	EXPECT_EQ( 0, c.GetCurrentParagraphStyle().nHeading );
}

TEST( RichTextControlTest, BackspaceAtListStartEndsTheItem )
{
	RichTextControl c( Rect( 0, 0, 399, 299 ), "rich" );
	c.SetMarkdown( "- item" );
	c.SetCaretPos( 0 );
	key( c, VK_BACKSPACE );
	EXPECT_EQ( ParagraphStyle::LIST_NONE, c.GetCurrentParagraphStyle().nList );
	EXPECT_STREQ( "item", c.GetText().c_str() );
}

TEST( RichTextControlTest, ColoursAndLinksKeepTheText )
{
	RichTextControl c( Rect( 0, 0, 399, 299 ), "rich" );
	c.SetText( "click here" );
	c.Select( 6, 10 );
	c.SetLink( "https://pyro.example" );
	graphics::Colour cRed( graphics::Colour::COL_TEXT );
	cRed.m_nRed = 1.0;
	cRed.m_nGreen = cRed.m_nBlue = 0.0;
	c.Select( 0, 5 );
	c.SetTextColour( cRed );
	EXPECT_TRUE( c.GetCurrentStyle().bForeground );
	EXPECT_STREQ( "click [here](https://pyro.example)", c.GetMarkdown().c_str() );
	c.SelectAll();
	c.ClearFormatting();
	EXPECT_STREQ( "click here", c.GetMarkdown().c_str() );
	EXPECT_STREQ( "click here", c.GetText().c_str() );
}

TEST( RichTextControlTest, StyleChangedEvent )
{
	RichTextControl c( Rect( 0, 0, 399, 299 ), "rich" );
	c.SetMarkdown( "plain **bold**" );
	int nEvents = 0;
	HandlerId nId = c.on_style_changed( [&]() { ++nEvents; } );
	c.SetCaretPos( 2 );
	int nBefore = nEvents;
	c.SetCaretPos( 9 );	// inside "bold"
	EXPECT_GT( nEvents, nBefore );
	EXPECT_TRUE( c.GetCurrentStyle().Has( TextStyle::BOLD ) );
	EXPECT_TRUE( c.remove_handler( nId ) );
	nBefore = nEvents;
	c.SetCaretPos( 2 );
	EXPECT_EQ( nBefore, nEvents );
}

// Copy() put the old clipboard contents back under the new text (it asked
// the clipboard for its data twice), so a second copy pasted the first
TEST( RichTextControlTest, CopyTwiceThenPaste )
{
	RichTextControl c( Rect( 0, 0, 399, 299 ), "rich" );
	c.SetMarkdown( "**one** two" );
	c.Select( 0, 3 );
	c.Copy();
	c.SetText( "" );
	c.Paste();
	EXPECT_STREQ( "**one**", c.GetMarkdown().c_str() );

	c.SetMarkdown( "**one** *two*" );
	c.Select( 0, 3 );
	c.Copy();
	c.Select( 4, 7 );
	c.Copy();
	c.SetText( "" );
	c.Paste();
	EXPECT_STREQ( "*two*", c.GetMarkdown().c_str() );
}
