/*
 *  libserver's ServerConfig: the "key = value" files
 */
#include <vector>
#include <string>
#include <servers/libserver/config.h>
#include "test.h"

using namespace os;

static std::string list( const std::vector<std::string> &cList )
{
	std::string cText;
	for( size_t i = 0; i < cList.size(); i++ )
		cText += "[" + cList[i] + "]";
	return cText;
}

TEST( config_parses_key_value )
{
	ServerConfig c;
	CHECK_EQ( c.Parse( "exec = /system/mediaserver\nrequires = appserver registrar\n" ), 0 );
	CHECK_EQ( c.GetString( "exec" ), "/system/mediaserver" );
	CHECK_EQ( c.GetString( "requires" ), "appserver registrar" );
	CHECK_EQ( (int)c.GetAll().size(), 2 );
	CHECK_EQ( c.GetErrorLine(), 0 );
	CHECK( c.Has( "exec" ) );
	CHECK( !c.Has( "Exec" ) );		/* keys are case sensitive */
}

TEST( config_comments_blank_lines_whitespace )
{
	ServerConfig c;
	CHECK_EQ( c.Parse( "# a comment\n\n   \n\t# indented comment\n  key\t=\t  value with  spaces  \t\nk2=v2\r\nlast=no newline" ), 0 );
	CHECK_EQ( c.GetString( "key" ), "value with  spaces" );
	CHECK_EQ( c.GetString( "k2" ), "v2" );			/* CRLF: the \r goes */
	CHECK_EQ( c.GetString( "last" ), "no newline" );
	CHECK_EQ( (int)c.GetAll().size(), 3 );
}

TEST( config_value_keeps_hash_equals_and_quotes )
{
	/* Only a line that starts with # is a comment; the value is the rest of
	   the line after the first '=', quotes and all (exec's own splitting
	   deals with the quotes) */
	ServerConfig c;
	CHECK_EQ( c.Parse( "exec = /bin/sh -c \"sleep 1; exit 3\"\nurl = a=b # not a comment\nempty =\n" ), 0 );
	CHECK_EQ( c.GetString( "exec" ), "/bin/sh -c \"sleep 1; exit 3\"" );
	CHECK_EQ( c.GetString( "url" ), "a=b # not a comment" );
	CHECK( c.Has( "empty" ) );
	CHECK_EQ( c.GetString( "empty", "default" ), "" );
}

TEST( config_later_line_replaces_earlier )
{
	ServerConfig c;
	CHECK_EQ( c.Parse( "restart = always\nrestart = never\n" ), 0 );
	CHECK_EQ( c.GetString( "restart" ), "never" );
}

TEST( config_bad_lines_report_first_error_line )
{
	ServerConfig c;
	CHECK_EQ( c.Parse( "# header\na = 1\nthis line has no equals\nb = 2\n= no key\nc = 3\n" ), -1 );
	CHECK_EQ( c.GetErrorLine(), 3 );
	CHECK_EQ( c.GetError(), "no '=' in \"this line has no equals\"" );
	/* the good lines still count */
	CHECK_EQ( c.GetString( "a" ), "1" );
	CHECK_EQ( c.GetString( "b" ), "2" );
	CHECK_EQ( c.GetString( "c" ), "3" );
	CHECK_EQ( (int)c.GetAll().size(), 3 );

	ServerConfig d;
	CHECK_EQ( d.Parse( "\n\n  = value\n" ), -1 );
	CHECK_EQ( d.GetErrorLine(), 3 );
	CHECK_EQ( d.GetError(), "empty key" );

	/* the next Parse() starts with no error */
	CHECK_EQ( d.Parse( "x = 1\n" ), 0 );
	CHECK_EQ( d.GetErrorLine(), 0 );
	CHECK_EQ( d.GetError(), "" );
}

TEST( config_get_bool )
{
	ServerConfig c;
	c.Parse( "t1 = true\nt2 = YES\nt3 = On\nt4 = 1\nf1 = false\nf2 = No\nf3 = OFF\nf4 = 0\nodd = maybe\nempty =\n" );
	CHECK( c.GetBool( "t1" ) && c.GetBool( "t2" ) && c.GetBool( "t3" ) && c.GetBool( "t4" ) );
	CHECK( !c.GetBool( "f1", true ) && !c.GetBool( "f2", true ) && !c.GetBool( "f3", true ) && !c.GetBool( "f4", true ) );
	CHECK( c.GetBool( "odd", true ) );
	CHECK( !c.GetBool( "odd", false ) );
	CHECK( c.GetBool( "empty", true ) );
	CHECK( c.GetBool( "missing", true ) );
	CHECK( !c.GetBool( "missing" ) );
}

TEST( config_get_int )
{
	ServerConfig c;
	c.Parse( "n = 60\nneg = -3\nhex = 0x10\nbad = 12s\nempty =\nword = ten\n" );
	CHECK_EQ( c.GetInt( "n" ), 60 );
	CHECK_EQ( c.GetInt( "neg" ), -3 );
	CHECK_EQ( c.GetInt( "hex" ), 16 );
	CHECK_EQ( c.GetInt( "bad", 7 ), 7 );		/* trailing junk: the default */
	CHECK_EQ( c.GetInt( "empty", 7 ), 7 );
	CHECK_EQ( c.GetInt( "word", 7 ), 7 );
	CHECK_EQ( c.GetInt( "missing", 15 ), 15 );
}

TEST( config_get_list_and_split_list )
{
	ServerConfig c;
	c.Parse( "requires = appserver registrar\nwants = a, b,,c\t d\none = x\nnone =\n" );
	CHECK_EQ( list( c.GetList( "requires" ) ), "[appserver][registrar]" );
	CHECK_EQ( list( c.GetList( "wants" ) ), "[a][b][c][d]" );
	CHECK_EQ( list( c.GetList( "one" ) ), "[x]" );
	CHECK_EQ( list( c.GetList( "none" ) ), "" );
	CHECK_EQ( list( c.GetList( "missing" ) ), "" );
	CHECK_EQ( list( ServerConfig::SplitList( "  ,, a ,b  " ) ), "[a][b]" );
	CHECK_EQ( list( ServerConfig::SplitList( "" ) ), "" );
}

TEST( config_set_remove )
{
	ServerConfig c;
	c.Set( "a", "1" );
	c.Set( "a", "2" );
	CHECK_EQ( c.GetString( "a" ), "2" );
	c.Remove( "a" );
	CHECK( !c.Has( "a" ) );
	c.Remove( "never-there" );
	CHECK_EQ( (int)c.GetAll().size(), 0 );
}

TEST( config_save_load_round_trip )
{
	std::string cDir = test::scratch_dir( "config_round_trip" );
	ServerConfig c;
	c.Parse( "exec = /bin/sh -c \"x = 1\"\nrestart = on-failure\nrequires = a b, c\nenabled = false\n" );
	CHECK_EQ( c.Save( cDir + "/svc" ), 0 );
	CHECK_EQ( test::read_file( cDir + "/svc" ),
			  "enabled = false\nexec = /bin/sh -c \"x = 1\"\nrequires = a b, c\nrestart = on-failure\n" );

	ServerConfig d;
	CHECK_EQ( d.Load( cDir + "/svc" ), 0 );
	CHECK( d.GetAll() == c.GetAll() );
}

TEST( config_load_adds_to_what_is_loaded )
{
	/* how init reads a local override on top of the shipped file */
	std::string cDir = test::scratch_dir( "config_layers" );
	test::write_file( cDir + "/shipped", "exec = /x\nrestart = always\n" );
	test::write_file( cDir + "/local", "restart = never\nenabled = false\n" );
	ServerConfig c;
	CHECK_EQ( c.Load( cDir + "/shipped" ), 0 );
	CHECK_EQ( c.Load( cDir + "/local" ), 0 );
	CHECK_EQ( c.GetString( "exec" ), "/x" );
	CHECK_EQ( c.GetString( "restart" ), "never" );
	CHECK( !c.GetBool( "enabled", true ) );
}

TEST( config_load_missing_file )
{
	ServerConfig c;
	CHECK_EQ( c.Load( "/nonexistent/dir/file" ), -1 );
	CHECK_EQ( c.GetError(), "can't open /nonexistent/dir/file" );
	CHECK_EQ( c.GetErrorLine(), 0 );
	CHECK_EQ( c.Save( "/nonexistent/dir/file" ), -1 );
}
