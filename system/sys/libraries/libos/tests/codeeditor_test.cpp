/*  os::CodeEditor without a window: languages, auto-indent, block indent
 *  and outdent, comment toggling, smart Home and line numbers.  A View
 *  needs an os::Application, so these run under LibosGuiTests.
 */

#include <gtest/gtest.h>

#include <gui/codeeditor.h>
#include <gui/window.h>

#include <string>

using namespace os;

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
			key( cField, *pz == '\n' ? VK_ENTER : *pz );
	}
}

TEST( CodeEditorTest, Defaults )
{
	CodeEditor c( Rect( 0, 0, 499, 299 ), "code" );
	EXPECT_TRUE( c.IsMultiLine() );
	EXPECT_FALSE( c.IsWordWrap() );
	EXPECT_TRUE( c.GetTabInserts() );
	EXPECT_TRUE( c.GetLineNumbers() );
	EXPECT_EQ( 4, c.GetTabWidth() );
	EXPECT_TRUE( c.GetAutoIndent() );
	EXPECT_STREQ( "", c.GetLanguage().c_str() );
}

TEST( CodeEditorTest, Languages )
{
	CodeEditor c( Rect( 0, 0, 499, 299 ), "code" );
	EXPECT_TRUE( c.SetLanguage( "C++" ) );
	EXPECT_STREQ( "cpp", c.GetLanguage().c_str() );
	EXPECT_TRUE( c.SetLanguageFromFileName( "/system/sys/libraries/libos/gui/view.cpp" ) );
	EXPECT_STREQ( "cpp", c.GetLanguage().c_str() );
	EXPECT_TRUE( c.SetLanguageFromFileName( "Makefile" ) );
	EXPECT_STREQ( "make", c.GetLanguage().c_str() );
	EXPECT_TRUE( c.SetLanguageFromFileName( "build.py" ) );
	EXPECT_STREQ( "python", c.GetLanguage().c_str() );
	EXPECT_FALSE( c.SetLanguageFromFileName( "README" ) );
	EXPECT_STREQ( "", c.GetLanguage().c_str() );
	EXPECT_FALSE( c.SetLanguage( "cobol" ) );
	EXPECT_STREQ( "", c.GetLanguage().c_str() );
}

TEST( CodeEditorTest, EnterKeepsAndOpensIndent )
{
	CodeEditor c( Rect( 0, 0, 499, 299 ), "code" );
	c.SetLanguage( "cpp" );
	type( c, "int f()\n{\nreturn 0;\n" );
	EXPECT_STREQ( "int f()\n{\n\treturn 0;\n\t", c.GetText().c_str() );
	// '}' first on a blank line goes back a level
	type( c, "}" );
	EXPECT_STREQ( "int f()\n{\n\treturn 0;\n}", c.GetText().c_str() );
	EXPECT_EQ( 4, c.GetCurrentLine() );
	EXPECT_EQ( 2, c.GetCurrentColumn() );
}

TEST( CodeEditorTest, EnterBetweenBracesOpensTheBlock )
{
	CodeEditor c( Rect( 0, 0, 499, 299 ), "code" );
	c.SetLanguage( "js" );
	c.SetText( "if (x) {}" );
	c.SetCaretPos( 8 );
	key( c, VK_ENTER );
	EXPECT_STREQ( "if (x) {\n\t\n}", c.GetText().c_str() );
	EXPECT_EQ( 2, c.GetCurrentLine() );
	EXPECT_EQ( 5, c.GetCurrentColumn() );	// after one tab of 4
	// One undo step takes it all back
	EXPECT_TRUE( c.Undo() );
	EXPECT_STREQ( "if (x) {}", c.GetText().c_str() );
}

TEST( CodeEditorTest, PythonColonIndentsWithSpaces )
{
	CodeEditor c( Rect( 0, 0, 499, 299 ), "code" );
	c.SetLanguage( "python" );
	c.SetInsertSpaces( true );
	type( c, "def f():\nx = 1" );
	EXPECT_STREQ( "def f():\n    x = 1", c.GetText().c_str() );
	// Tab with spaces goes to the next stop
	c.SetText( "ab" );
	c.SetCaretPos( 2 );
	key( c, VK_TAB );
	EXPECT_STREQ( "ab  ", c.GetText().c_str() );
}

TEST( CodeEditorTest, TabAndShiftTabIndentLines )
{
	CodeEditor c( Rect( 0, 0, 499, 299 ), "code" );
	c.SetText( "a\nb\n\nc" );
	c.Select( 0, 6 );	// "a" to "c": four lines, one blank
	key( c, VK_TAB );
	EXPECT_STREQ( "\ta\n\tb\n\n\tc", c.GetText().c_str() );
	int nStart, nEnd;
	c.GetSelection( &nStart, &nEnd );
	EXPECT_EQ( 0, nStart );
	EXPECT_EQ( 9, nEnd );	// still to the end of "c"
	key( c, VK_TAB, QUAL_SHIFT );
	EXPECT_STREQ( "a\nb\n\nc", c.GetText().c_str() );
	EXPECT_TRUE( c.Undo() );
	EXPECT_STREQ( "\ta\n\tb\n\n\tc", c.GetText().c_str() );
	// A selection ending at a line's start leaves that line alone
	c.SetText( "x\ny" );
	c.Select( 0, 2 );
	c.IndentLines();
	EXPECT_STREQ( "\tx\ny", c.GetText().c_str() );
	// Tab with no selection is just a tab
	c.SetText( "z" );
	c.SetCaretPos( 1 );
	key( c, VK_TAB );
	EXPECT_STREQ( "z\t", c.GetText().c_str() );
}

TEST( CodeEditorTest, ToggleComment )
{
	CodeEditor c( Rect( 0, 0, 499, 299 ), "code" );
	EXPECT_FALSE( c.ToggleComment() );	// no language
	c.SetLanguage( "cpp" );
	c.SetText( "\tint a;\n\t\tint b;" );
	c.SelectAll();
	key( c, 0x1f, QUAL_CTRL, "/" );
	EXPECT_STREQ( "\t// int a;\n\t// \tint b;", c.GetText().c_str() );
	key( c, 0x1f, QUAL_CTRL, "/" );
	EXPECT_STREQ( "\tint a;\n\t\tint b;", c.GetText().c_str() );
	c.SetLanguage( "sh" );
	c.SetText( "echo hi" );
	EXPECT_TRUE( c.ToggleComment() );
	EXPECT_STREQ( "# echo hi", c.GetText().c_str() );
}

TEST( CodeEditorTest, SmartHomeAndGoToLine )
{
	CodeEditor c( Rect( 0, 0, 499, 299 ), "code" );
	c.SetText( "one\n\t\ttwo\nthree" );
	c.GoToLine( 2 );
	EXPECT_EQ( 2, c.GetCurrentLine() );
	EXPECT_EQ( 1, c.GetCurrentColumn() );
	key( c, VK_END );
	key( c, VK_HOME );
	EXPECT_EQ( 9, c.GetCurrentColumn() );	// at "two", after two tabs of 4
	key( c, VK_HOME );
	EXPECT_EQ( 1, c.GetCurrentColumn() );	// then the line's start
	key( c, VK_HOME, QUAL_SHIFT );
	int nStart, nEnd;
	c.GetSelection( &nStart, &nEnd );
	EXPECT_EQ( 4, nStart );
	EXPECT_EQ( 6, nEnd );
	c.GoToLine( 99 );
	EXPECT_EQ( 3, c.GetCurrentLine() );
}

TEST( CodeEditorTest, LineNumbersOnAnyTextArea )
{
	TextArea c( Rect( 0, 0, 299, 199 ), "area" );
	EXPECT_FALSE( c.GetLineNumbers() );
	c.SetLineNumbers( true );
	EXPECT_TRUE( c.GetLineNumbers() );
	c.SetText( "a\nb" );
	EXPECT_EQ( 2, c.GetLineCount() );
}

TEST( CodeEditorTest, ColumnsCountTabStops )
{
	CodeEditor c( Rect( 0, 0, 499, 299 ), "code" );
	c.SetText( "\t\t\tx++;" );
	c.SetCaretPos( 7 );
	EXPECT_EQ( 17, c.GetCurrentColumn() );	// 3 tabs of 4, then "x++;"
	c.SetText( "ab\tc" );
	c.SetCaretPos( 3 );
	EXPECT_EQ( 5, c.GetCurrentColumn() );	// the tab reaches column 4
}
