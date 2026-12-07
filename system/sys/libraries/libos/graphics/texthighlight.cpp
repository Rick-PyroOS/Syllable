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

#include <graphics/texthighlight.h>

#include <algorithm>
#include <ctype.h>
#include <memory>
#include <string.h>
#include <unordered_map>

namespace graphics
{

namespace
{

const size_t NPOS = std::string::npos;

// Line end states: the kind in the low byte, a quote character above it
enum
{
	ST_NONE = 0,
	ST_BLOCK_COMMENT = 1,
	ST_STRING = 2,		// a string that runs on to the next line
	ST_TRIPLE = 3		// a Python """string"""
};

inline bool ident_start( unsigned char c )
{
	return isalpha( c ) || c == '_' || c >= 0x80;
}

inline bool ident_char( unsigned char c )
{
	return isalnum( c ) || c == '_' || c >= 0x80;
}

inline void fill( uint8_t* k, size_t a, size_t b, int nKind )
{
	memset( k + a, nKind, b - a );
}

inline bool starts( const char* z, size_t n, size_t i, const char* pz )
{
	size_t l = strlen( pz );
	return l > 0 && i + l <= n && memcmp( z + i, pz, l ) == 0;
}

size_t find( const char* z, size_t n, size_t i, const char* pz )
{
	size_t l = strlen( pz );
	for( ; i + l <= n; ++i )
		if( memcmp( z + i, pz, l ) == 0 )
			return i;
	return NPOS;
}

size_t skip_spaces( const char* z, size_t n, size_t i )
{
	while( i < n && ( z[i] == ' ' || z[i] == '\t' ) )
		i++;
	return i;
}

// --- Languages described by a table --------------------------------------------

enum
{
	F_PREPROCESSOR = 0x0001,	// '#' first on a line: C's preprocessor
	F_TRIPLE_QUOTES = 0x0002,	// Python's """ and '''
	F_SHELL_VARIABLES = 0x0004,	// $name, ${name}, $1
	F_ANNOTATIONS = 0x0008,		// @Name
	F_NO_CASE = 0x0010,		// keywords in any case (SQL)
	F_CAPS_TYPES = 0x0020,		// a Capitalised name is a type
	F_HASH_AT_WORD = 0x0040,	// '#' starts a comment only at a word's start (shell)
	F_RUBY = 0x0080,		// @ivar, :symbol, name? and name!
	F_JSON_KEYS = 0x0100,		// a string before ':' is a key
	F_PERL_VARIABLES = 0x0200,	// $scalar, @array, %hash
	F_RUST = 0x0400,		// #[attributes], 'lifetimes, macros!
	F_NO_ESCAPES = 0x0800,		// '\' isn't an escape in strings (SQL)
	F_DOLLAR_NAMES = 0x1000,	// '$' is a name character (JavaScript)
	F_MAKE = 0x2000			// $(VARIABLE), "target:" lines
};

struct Spec
{
	const char* pzName;
	const char* pzAliases;		// space separated
	const char* pzKeywords;
	const char* pzTypes;
	const char* pzConstants;
	const char* pzLineComment;
	const char* pzLineComment2;
	const char* pzBlockStart;
	const char* pzBlockEnd;
	const char* pzQuotes;
	const char* pzSpanQuotes;	// strings in these quotes may run over lines
	uint32_t nFlags;
};

#define C_KEYWORDS \
	"auto break case const continue default do else enum extern for goto if inline register restrict return sizeof " \
	"static struct switch typedef union volatile while _Alignas _Alignof _Atomic _Bool _Generic _Noreturn " \
	"_Static_assert _Thread_local "
// Syllable's and Pyro's own types too
#define C_TYPES \
	"char double float int long short signed unsigned void bool size_t ssize_t off_t ptrdiff_t wchar_t intptr_t " \
	"uintptr_t int8_t int16_t int32_t int64_t uint8_t uint16_t uint32_t uint64_t FILE int8 int16 int32 int64 " \
	"uint8 uint16 uint32 uint64 uint status_t bigtime_t thread_id sem_id area_id port_id proc_id "

const Spec g_asSpecs[] = {
	{ "c", "h", C_KEYWORDS, C_TYPES, "NULL true false EOF stdin stdout stderr", "//", NULL, "/*", "*/", "\"'", "",
	  F_PREPROCESSOR },
	{ "cpp", "c++ cc cxx hpp hh hxx",
	  C_KEYWORDS "alignas alignof and asm catch class concept consteval constexpr constinit const_cast co_await "
		     "co_return co_yield decltype delete dynamic_cast explicit export final friend mutable namespace new "
		     "noexcept not operator or override private protected public reinterpret_cast requires "
		     "static_assert static_cast template this thread_local throw try typeid typename using virtual xor",
	  C_TYPES "char8_t char16_t char32_t", "nullptr NULL true false", "//", NULL, "/*", "*/", "\"'", "",
	  F_PREPROCESSOR | F_CAPS_TYPES },
	{ "java", "kotlin kt",
	  "abstract assert break case catch class const continue default do else enum extends final finally for goto if "
	  "implements import instanceof interface native new package permits private protected public record return "
	  "sealed static strictfp super switch synchronized this throw throws transient try var volatile while yield "
	  "fun val when object companion data",
	  "boolean byte char double float int long short void String Object", "true false null", "//", NULL, "/*", "*/",
	  "\"'", "", F_ANNOTATIONS | F_CAPS_TYPES },
	{ "javascript", "js jsx mjs cjs ts tsx typescript",
	  "abstract as async await break case catch class const continue debugger declare default delete do else enum "
	  "export extends finally for from function get if implements import in instanceof interface keyof let namespace "
	  "new of private protected public readonly return set static super switch this throw try type typeof var void "
	  "while with yield",
	  "number string boolean any unknown never object symbol bigint", "true false null undefined NaN Infinity", "//",
	  NULL, "/*", "*/", "\"'`", "`", F_ANNOTATIONS | F_CAPS_TYPES | F_DOLLAR_NAMES },
	{ "python", "py python3 py3",
	  "and as assert async await break case class continue def del elif else except finally for from global if "
	  "import in is lambda match nonlocal not or pass raise return try while with yield",
	  "int float str bool bytes list dict set tuple object type", "True False None", "#", NULL, "", "", "\"'", "",
	  F_TRIPLE_QUOTES | F_ANNOTATIONS | F_CAPS_TYPES },
	{ "sh", "bash shell zsh ksh console",
	  "if then else elif fi case esac for while until do done in function select time return exit break continue "
	  "local export readonly declare unset shift source alias set trap eval exec",
	  "", "true false", "#", NULL, "", "", "\"'`", "\"'`", F_SHELL_VARIABLES | F_HASH_AT_WORD },
	{ "make", "makefile mk gmake",
	  "ifeq ifneq ifdef ifndef else endif include define endef export unexport override vpath", "", "", "#", NULL,
	  "", "", "\"'", "", F_SHELL_VARIABLES | F_MAKE },
	{ "ruby", "rb",
	  "BEGIN END __FILE__ __LINE__ alias and begin break case class def defined? do else elsif end ensure for if in "
	  "module next not or redo rescue retry return super then undef unless until when while yield require "
	  "require_relative include extend attr_accessor attr_reader attr_writer private protected public raise",
	  "", "true false nil self", "#", NULL, "=begin", "=end", "\"'`", "\"'", F_RUBY | F_CAPS_TYPES },
	{ "perl", "pl pm",
	  "accept alarm atan2 bind binmode bless break caller case chdir chmod chomp chop chown chr chroot close closedir "
	  "connect continue cos crypt dbmclose dbmopen default defined delete die do dump each else elsif eq eval exists "
	  "exit for foreach ge goto grep gt if join keys last lc le local lt map my ne new next no open or our package "
	  "print printf push redo ref require return scalar shift sort splice split sprintf strict sub switch undef "
	  "unless unshift until use values wantarray warn while",
	  "", "", "#", NULL, "", "", "\"'`", "", F_PERL_VARIABLES },
	{ "rust", "rs",
	  "as async await break const continue crate dyn else enum extern fn for if impl in let loop match mod move mut "
	  "pub ref return self Self static struct super trait type unsafe use where while",
	  "i8 i16 i32 i64 i128 isize u8 u16 u32 u64 u128 usize f32 f64 bool char str", "true false None Some Ok Err",
	  "//", NULL, "/*", "*/", "\"'", "\"", F_RUST | F_CAPS_TYPES },
	{ "go", "golang",
	  "break case chan const continue default defer else fallthrough for func go goto if import interface map package "
	  "range return select struct switch type var",
	  "any bool byte complex64 complex128 error float32 float64 int int8 int16 int32 int64 rune string uint uint8 "
	  "uint16 uint32 uint64 uintptr",
	  "true false nil iota", "//", NULL, "/*", "*/", "\"'`", "`", 0 },
	{ "sql", "mysql sqlite postgres psql",
	  "add all alter and as asc begin between by case check commit constraint create default delete desc distinct "
	  "drop else end exists foreign from full group having if in index inner insert into is join key left like limit "
	  "not offset on or order outer primary references replace returning right rollback select set table then "
	  "transaction union unique update values view when where with",
	  "int integer bigint smallint real double float decimal numeric varchar char text blob boolean date time "
	  "timestamp serial",
	  "true false null", "--", NULL, "/*", "*/", "'\"", "", F_NO_CASE | F_NO_ESCAPES },
	{ "json", "jsonc json5", "", "", "true false null", "//", NULL, "/*", "*/", "\"", "", F_JSON_KEYS },
};

class TableHighlighter : public TextHighlighter
{
public:
	explicit TableHighlighter( const Spec& s ) : m_s( s )
	{
		_Add( s.pzKeywords, TOKEN_KEYWORD );
		_Add( s.pzTypes, TOKEN_TYPE );
		_Add( s.pzConstants, TOKEN_CONSTANT );
	}

	const char* GetName() const { return m_s.pzName; }
	const char* GetLineComment() const { return m_s.pzLineComment; }

	uint32_t Parse( const char* z, size_t n, uint8_t* k, uint32_t nState ) const
	{
		fill( k, 0, n, TOKEN_TEXT );
		size_t i = 0;
		uint32_t nFlags = m_s.nFlags;

		// What runs on from the line before
		int nKind = nState & 0xff;
		if( nKind == ST_BLOCK_COMMENT )
		{
			size_t e = find( z, n, 0, m_s.pzBlockEnd );
			if( e == NPOS )
			{
				fill( k, 0, n, TOKEN_COMMENT );
				return nState;
			}
			i = e + strlen( m_s.pzBlockEnd );
			fill( k, 0, i, TOKEN_COMMENT );
		}
		else if( nKind == ST_STRING || nKind == ST_TRIPLE )
		{
			char q = ( char )( ( nState >> 8 ) & 0xff );
			size_t e = _StringEnd( z, n, 0, q, nKind == ST_TRIPLE );
			if( e == NPOS )
			{
				fill( k, 0, n, TOKEN_STRING );
				return _RunsOn( z, n, q, nKind == ST_TRIPLE ) ? nState : ST_NONE;
			}
			fill( k, 0, e, TOKEN_STRING );
			i = e;
		}

		size_t nFirst = skip_spaces( z, n, 0 );
		bool bInclude = false;	// after #include: <file> is a string

		if( ( nFlags & F_MAKE ) && nFirst == 0 && n > 0 && z[0] != '\t' && i == 0 )
		{
			// "target: prerequisites" (not "VAR := value")
			size_t c = 0;
			while( c < n && z[c] != ':' && z[c] != '=' && z[c] != '#' )
				c++;
			if( c > 0 && c < n && z[c] == ':' && ( c + 1 >= n || z[c + 1] != '=' ) )
			{
				fill( k, 0, c, TOKEN_FUNCTION );
				i = c;
			}
		}

		while( i < n )
		{
			unsigned char c = z[i];

			// Comments
			if( _LineComment( z, n, i ) )
			{
				fill( k, i, n, TOKEN_COMMENT );
				return ST_NONE;
			}
			if( starts( z, n, i, m_s.pzBlockStart ) )
			{
				size_t e = find( z, n, i + strlen( m_s.pzBlockStart ), m_s.pzBlockEnd );
				if( e == NPOS )
				{
					fill( k, i, n, TOKEN_COMMENT );
					return ST_BLOCK_COMMENT;
				}
				e += strlen( m_s.pzBlockEnd );
				fill( k, i, e, TOKEN_COMMENT );
				i = e;
				continue;
			}

			// Directives and attributes
			if( ( nFlags & F_PREPROCESSOR ) && c == '#' && i == nFirst )
			{
				size_t j = skip_spaces( z, n, i + 1 ), w = j;
				while( j < n && ident_char( z[j] ) )
					j++;
				std::string cWord( z + w, j - w );
				bInclude = cWord == "include" || cWord == "import" || cWord == "include_next";
				fill( k, i, j, TOKEN_PREPROCESSOR );
				i = j;
				continue;
			}
			if( bInclude && c == '<' )
			{
				size_t e = find( z, n, i + 1, ">" );
				if( e != NPOS )
				{
					fill( k, i, e + 1, TOKEN_STRING );
					i = e + 1;
					continue;
				}
			}
			if( ( nFlags & F_RUST ) && c == '#' && ( starts( z, n, i + 1, "[" ) || starts( z, n, i + 1, "![" ) ) )
			{
				size_t e = find( z, n, i, "]" );
				e = e == NPOS ? n : e + 1;
				fill( k, i, e, TOKEN_PREPROCESSOR );
				i = e;
				continue;
			}

			// Strings
			if( ( nFlags & F_TRIPLE_QUOTES ) && ( c == '"' || c == '\'' ) && i + 2 < n && z[i + 1] == ( char )c && z[i + 2] == ( char )c )
			{
				size_t e = _StringEnd( z, n, i + 3, c, true );
				if( e == NPOS )
				{
					fill( k, i, n, TOKEN_STRING );
					return ST_TRIPLE | ( ( uint32_t )c << 8 );
				}
				fill( k, i, e, TOKEN_STRING );
				i = e;
				continue;
			}
			if( ( nFlags & F_RUST ) && c == '\'' && i + 1 < n && ident_start( z[i + 1] ) )
			{
				// 'a is a lifetime, 'a' a character
				size_t j = i + 1;
				while( j < n && ident_char( z[j] ) )
					j++;
				if( j >= n || z[j] != '\'' )
				{
					fill( k, i, j, TOKEN_TYPE );
					i = j;
					continue;
				}
			}
			if( c != 0 && strchr( m_s.pzQuotes, c ) != NULL )
			{
				size_t e = _StringEnd( z, n, i + 1, c, false );
				if( e == NPOS )
				{
					fill( k, i, n, TOKEN_STRING );
					return _RunsOn( z, n, c, false ) ? ( ST_STRING | ( ( uint32_t )c << 8 ) ) : ST_NONE;
				}
				int nToken = TOKEN_STRING;
				if( nFlags & F_JSON_KEYS )
				{
					size_t m = skip_spaces( z, n, e );
					if( m < n && z[m] == ':' )
						nToken = TOKEN_ATTRIBUTE;
				}
				fill( k, i, e, nToken );
				i = e;
				continue;
			}

			// Numbers: 42, 0x2a, 4.2e-1, 42ul, .5
			if( ( isdigit( c ) || ( c == '.' && i + 1 < n && isdigit( ( unsigned char )z[i + 1] ) ) ) &&
			    ( i == 0 || !ident_char( z[i - 1] ) ) )
			{
				size_t j = i + 1;
				bool bHex = c == '0' && j < n && ( z[j] == 'x' || z[j] == 'X' );
				while( j < n )
				{
					unsigned char d = z[j];
					if( d == '.' && j + 1 < n && z[j + 1] == '.' )
						break;	// a range, 1..5
					if( ident_char( d ) || d == '.' )
						j++;
					else if( ( d == '+' || d == '-' ) && !bHex && ( z[j - 1] == 'e' || z[j - 1] == 'E' ) )
						j++;
					else
						break;
				}
				fill( k, i, j, TOKEN_NUMBER );
				i = j;
				continue;
			}

			// Variables
			if( ( nFlags & F_SHELL_VARIABLES ) && c == '$' && i + 1 < n )
			{
				size_t j = i + 1;
				char d = z[j];
				if( d == '{' || ( d == '(' && ( nFlags & F_MAKE ) ) )
				{
					size_t e = find( z, n, j, d == '{' ? "}" : ")" );
					j = e == NPOS ? n : e + 1;
				}
				else if( ident_start( d ) )
				{
					while( j < n && ident_char( z[j] ) )
						j++;
				}
				else if( isdigit( ( unsigned char )d ) || strchr( "@#?*!$-<^", d ) != NULL )
					j++;
				if( j > i + 1 )
				{
					fill( k, i, j, TOKEN_VARIABLE );
					i = j;
					continue;
				}
			}
			if( ( nFlags & F_PERL_VARIABLES ) && ( c == '$' || c == '@' || c == '%' ) && i + 1 < n &&
			    ( ident_start( z[i + 1] ) || ( c == '$' && strchr( "_#!@0&{", z[i + 1] ) != NULL ) ) )
			{
				size_t j = i + 1;
				if( z[j] == '#' || z[j] == '{' )
					j++;
				else if( !ident_start( z[j] ) )
					j++;
				while( j < n && ( ident_char( z[j] ) || ( z[j] == ':' && j + 1 < n && z[j + 1] == ':' ) ) )
					j += z[j] == ':' ? 2 : 1;
				fill( k, i, j, TOKEN_VARIABLE );
				i = j;
				continue;
			}
			if( ( nFlags & F_RUBY ) && c == '@' && i + 1 < n && ( ident_start( z[i + 1] ) || z[i + 1] == '@' ) )
			{
				size_t j = i + 1;
				if( z[j] == '@' )
					j++;
				while( j < n && ident_char( z[j] ) )
					j++;
				fill( k, i, j, TOKEN_VARIABLE );
				i = j;
				continue;
			}
			if( ( nFlags & F_RUBY ) && c == ':' && i + 1 < n && ident_start( z[i + 1] ) && ( i == 0 || z[i - 1] != ':' ) )
			{
				size_t j = i + 1;
				while( j < n && ident_char( z[j] ) )
					j++;
				if( j < n && ( z[j] == '?' || z[j] == '!' ) )
					j++;
				fill( k, i, j, TOKEN_CONSTANT );
				i = j;
				continue;
			}
			if( ( nFlags & F_ANNOTATIONS ) && c == '@' && i + 1 < n && ident_start( z[i + 1] ) )
			{
				size_t j = i + 1;
				while( j < n && ( ident_char( z[j] ) || z[j] == '.' ) )
					j++;
				fill( k, i, j, TOKEN_PREPROCESSOR );
				i = j;
				continue;
			}

			// Names
			if( ident_start( c ) || ( c == '$' && ( nFlags & F_DOLLAR_NAMES ) ) )
			{
				size_t j = i + 1;
				while( j < n && ( ident_char( z[j] ) || ( z[j] == '$' && ( nFlags & F_DOLLAR_NAMES ) ) ) )
					j++;
				if( ( nFlags & F_RUBY ) && j < n && ( z[j] == '?' || z[j] == '!' ) && !( j + 1 < n && z[j + 1] == '=' ) )
					j++;
				_Name( z, n, i, j, k );
				i = j;
				continue;
			}
			i++;
		}
		return ST_NONE;
	}

private:
	const Spec& m_s;
	std::unordered_map<std::string, uint8_t> m_cWords;

	void _Add( const char* pz, int nKind )
	{
		while( pz != NULL && *pz != '\0' )
		{
			while( *pz == ' ' )
				pz++;
			const char* e = pz;
			while( *e != '\0' && *e != ' ' )
				e++;
			if( e > pz )
			{
				std::string w( pz, e - pz );
				if( m_s.nFlags & F_NO_CASE )
					std::transform( w.begin(), w.end(), w.begin(), ::tolower );
				m_cWords[w] = nKind;
			}
			pz = e;
		}
	}

	void _Name( const char* z, size_t n, size_t i, size_t j, uint8_t* k ) const
	{
		std::string w( z + i, j - i );
		if( m_s.nFlags & F_NO_CASE )
			std::transform( w.begin(), w.end(), w.begin(), ::tolower );
		std::unordered_map<std::string, uint8_t>::const_iterator f = m_cWords.find( w );
		int nKind = TOKEN_TEXT;
		size_t m = skip_spaces( z, n, j );
		if( f != m_cWords.end() )
			nKind = f->second;
		else if( ( m_s.nFlags & F_RUST ) && j < n && z[j] == '!' )
		{
			j++;	// println!
			nKind = TOKEN_FUNCTION;
		}
		else if( m < n && z[m] == '(' )
			nKind = TOKEN_FUNCTION;
		else if( ( m_s.nFlags & F_CAPS_TYPES ) && isupper( ( unsigned char )z[i] ) )
		{
			// Name, not NAME (a constant or a macro)
			for( size_t c = i + 1; c < j; ++c )
				if( islower( ( unsigned char )z[c] ) )
				{
					nKind = TOKEN_TYPE;
					break;
				}
		}
		fill( k, i, j, nKind );
	}

	bool _LineComment( const char* z, size_t n, size_t i ) const
	{
		const char* apz[2] = { m_s.pzLineComment, m_s.pzLineComment2 };
		for( int c = 0; c < 2; ++c )
		{
			if( apz[c] == NULL || !starts( z, n, i, apz[c] ) )
				continue;
			if( ( m_s.nFlags & F_HASH_AT_WORD ) && apz[c][0] == '#' && i > 0 &&
			    !( z[i - 1] == ' ' || z[i - 1] == '\t' || strchr( ";|&(", z[i - 1] ) != NULL ) )
				continue;
			return true;
		}
		return false;
	}

	// The index after a string's closing quote, from i (inside the string)
	size_t _StringEnd( const char* z, size_t n, size_t i, char q, bool bTriple ) const
	{
		bool bEscapes = ( m_s.nFlags & F_NO_ESCAPES ) == 0;
		while( i < n )
		{
			if( z[i] == '\\' && bEscapes )
				i += 2;
			else if( z[i] == q && ( !bTriple || ( i + 2 < n && z[i + 1] == q && z[i + 2] == q ) ) )
				return i + ( bTriple ? 3 : 1 );
			else
				i++;
		}
		return NPOS;
	}

	// An unclosed string goes on to the next line: always in some quotes,
	// else only after a '\' at the line's end
	bool _RunsOn( const char* z, size_t n, char q, bool bTriple ) const
	{
		if( bTriple || strchr( m_s.pzSpanQuotes, q ) != NULL )
			return true;
		return ( m_s.nFlags & F_NO_ESCAPES ) == 0 && n > 0 && z[n - 1] == '\\';
	}
};

// --- HTML and XML --------------------------------------------------------------------

class MarkupHighlighter : public TextHighlighter
{
public:
	enum
	{
		S_TEXT = 0,
		S_COMMENT = 1,
		S_TAG = 2,
		S_TAG_STRING = 3	// an attribute value running over lines
	};

	const char* GetName() const { return "html"; }

	uint32_t Parse( const char* z, size_t n, uint8_t* k, uint32_t nState ) const
	{
		fill( k, 0, n, TOKEN_TEXT );
		size_t i = 0;
		int nKind = nState & 0xff;
		if( nKind == S_COMMENT )
		{
			size_t e = find( z, n, 0, "-->" );
			if( e == NPOS )
			{
				fill( k, 0, n, TOKEN_COMMENT );
				return S_COMMENT;
			}
			i = e + 3;
			fill( k, 0, i, TOKEN_COMMENT );
			nKind = S_TEXT;
		}
		else if( nKind == S_TAG_STRING )
		{
			char q = ( char )( ( nState >> 8 ) & 0xff );
			size_t e = find( z, n, 0, q == '"' ? "\"" : "'" );
			if( e == NPOS )
			{
				fill( k, 0, n, TOKEN_STRING );
				return nState;
			}
			i = e + 1;
			fill( k, 0, i, TOKEN_STRING );
			nKind = S_TAG;
		}
		while( i < n )
		{
			unsigned char c = z[i];
			if( nKind == S_TEXT )
			{
				if( starts( z, n, i, "<!--" ) )
				{
					size_t e = find( z, n, i + 4, "-->" );
					if( e == NPOS )
					{
						fill( k, i, n, TOKEN_COMMENT );
						return S_COMMENT;
					}
					fill( k, i, e + 3, TOKEN_COMMENT );
					i = e + 3;
					continue;
				}
				if( c == '<' && i + 1 < n && ( isalpha( ( unsigned char )z[i + 1] ) || strchr( "/!?", z[i + 1] ) != NULL ) )
				{
					size_t j = i + 1;
					if( strchr( "/!?", z[j] ) != NULL )
						j++;
					while( j < n && ( isalnum( ( unsigned char )z[j] ) || strchr( "-_:.", z[j] ) != NULL ) )
						j++;
					fill( k, i, j, TOKEN_TAG );
					i = j;
					nKind = S_TAG;
					continue;
				}
				if( c == '&' )
				{
					size_t j = i + 1;
					while( j < n && ( isalnum( ( unsigned char )z[j] ) || z[j] == '#' ) )
						j++;
					if( j < n && z[j] == ';' && j > i + 1 )
					{
						fill( k, i, j + 1, TOKEN_CONSTANT );
						i = j + 1;
						continue;
					}
				}
				i++;
				continue;
			}
			// In a tag
			if( c == '>' )
			{
				fill( k, i, i + 1, TOKEN_TAG );
				i++;
				nKind = S_TEXT;
				continue;
			}
			if( ( c == '/' || c == '?' ) && i + 1 < n && z[i + 1] == '>' )
			{
				fill( k, i, i + 2, TOKEN_TAG );
				i += 2;
				nKind = S_TEXT;
				continue;
			}
			if( c == '"' || c == '\'' )
			{
				size_t e = find( z, n, i + 1, c == '"' ? "\"" : "'" );
				if( e == NPOS )
				{
					fill( k, i, n, TOKEN_STRING );
					return S_TAG_STRING | ( ( uint32_t )c << 8 );
				}
				fill( k, i, e + 1, TOKEN_STRING );
				i = e + 1;
				continue;
			}
			if( isalpha( c ) || c == '_' || c == ':' || c == '@' )
			{
				size_t j = i + 1;
				while( j < n && ( isalnum( ( unsigned char )z[j] ) || strchr( "-_:.@", z[j] ) != NULL ) )
					j++;
				fill( k, i, j, TOKEN_ATTRIBUTE );
				i = j;
				continue;
			}
			i++;
		}
		return nKind;
	}
};

// --- CSS ------------------------------------------------------------------------------

class CssHighlighter : public TextHighlighter
{
public:
	const char* GetName() const { return "css"; }

	// State: 1 in a comment; the brace depth above the low byte
	uint32_t Parse( const char* z, size_t n, uint8_t* k, uint32_t nState ) const
	{
		fill( k, 0, n, TOKEN_TEXT );
		uint32_t nDepth = ( nState >> 8 ) & 0xff;
		size_t i = 0;
		if( ( nState & 0xff ) == ST_BLOCK_COMMENT )
		{
			size_t e = find( z, n, 0, "*/" );
			if( e == NPOS )
			{
				fill( k, 0, n, TOKEN_COMMENT );
				return nState;
			}
			i = e + 2;
			fill( k, 0, i, TOKEN_COMMENT );
		}
		while( i < n )
		{
			unsigned char c = z[i];
			if( starts( z, n, i, "/*" ) )
			{
				size_t e = find( z, n, i + 2, "*/" );
				if( e == NPOS )
				{
					fill( k, i, n, TOKEN_COMMENT );
					return ST_BLOCK_COMMENT | ( nDepth << 8 );
				}
				fill( k, i, e + 2, TOKEN_COMMENT );
				i = e + 2;
				continue;
			}
			if( c == '"' || c == '\'' )
			{
				size_t j = i + 1;
				while( j < n && z[j] != ( char )c )
					j += z[j] == '\\' ? 2 : 1;
				j = std::min( n, j + 1 );
				fill( k, i, j, TOKEN_STRING );
				i = j;
				continue;
			}
			if( c == '{' )
				nDepth = std::min( 255u, nDepth + 1 );
			else if( c == '}' && nDepth > 0 )
				nDepth--;
			if( c == '@' || c == '!' )
			{
				size_t j = i + 1;
				while( j < n && ( isalnum( ( unsigned char )z[j] ) || z[j] == '-' ) )
					j++;
				fill( k, i, j, TOKEN_KEYWORD );
				i = j;
				continue;
			}
			if( c == '#' && nDepth > 0 )
			{
				size_t j = i + 1;
				while( j < n && isxdigit( ( unsigned char )z[j] ) )
					j++;
				fill( k, i, j, TOKEN_NUMBER );
				i = j;
				continue;
			}
			if( ( isdigit( c ) || ( c == '.' && i + 1 < n && isdigit( ( unsigned char )z[i + 1] ) && nDepth > 0 ) ) &&
			    ( i == 0 || !( isalnum( ( unsigned char )z[i - 1] ) || z[i - 1] == '-' ) ) )
			{
				size_t j = i + 1;
				while( j < n && ( isalnum( ( unsigned char )z[j] ) || z[j] == '.' || z[j] == '%' ) )
					j++;
				fill( k, i, j, TOKEN_NUMBER );
				i = j;
				continue;
			}
			bool bSelector = nDepth == 0 && ( c == '.' || c == '#' || c == ':' ) && i + 1 < n &&
					 ( isalpha( ( unsigned char )z[i + 1] ) || z[i + 1] == '-' || z[i + 1] == ':' );
			if( isalpha( c ) || c == '_' || ( c == '-' && i + 1 < n && ( isalpha( ( unsigned char )z[i + 1] ) || z[i + 1] == '-' ) ) || bSelector )
			{
				size_t j = i + 1;
				while( j < n && ( isalnum( ( unsigned char )z[j] ) || z[j] == '-' || z[j] == '_' || ( bSelector && z[j] == ':' ) ) )
					j++;
				size_t m = skip_spaces( z, n, j );
				int nKind = TOKEN_TEXT;
				if( nDepth == 0 )
					nKind = TOKEN_TAG;
				else if( m < n && z[m] == '(' )
					nKind = TOKEN_FUNCTION;
				else if( m < n && z[m] == ':' )
					nKind = TOKEN_ATTRIBUTE;
				fill( k, i, j, nKind );
				i = j;
				continue;
			}
			i++;
		}
		return nDepth << 8;
	}
};

// --- diff -----------------------------------------------------------------------------

class DiffHighlighter : public TextHighlighter
{
public:
	const char* GetName() const { return "diff"; }

	uint32_t Parse( const char* z, size_t n, uint8_t* k, uint32_t ) const
	{
		int nKind = TOKEN_TEXT;
		if( starts( z, n, 0, "+++" ) || starts( z, n, 0, "---" ) || starts( z, n, 0, "diff " ) || starts( z, n, 0, "index " ) )
			nKind = TOKEN_KEYWORD;
		else if( starts( z, n, 0, "@@" ) )
			nKind = TOKEN_PREPROCESSOR;
		else if( n > 0 && z[0] == '+' )
			nKind = TOKEN_INSERTED;
		else if( n > 0 && z[0] == '-' )
			nKind = TOKEN_DELETED;
		fill( k, 0, n, nKind );
		return ST_NONE;
	}
};

// --- The registry ---------------------------------------------------------------------

struct Registry
{
	std::vector<std::unique_ptr<TextHighlighter>> cAll;
	std::unordered_map<std::string, const TextHighlighter*> cByName;

	Registry()
	{
		for( size_t i = 0; i < sizeof( g_asSpecs ) / sizeof( g_asSpecs[0] ); ++i )
			_Add( new TableHighlighter( g_asSpecs[i] ), g_asSpecs[i].pzAliases );
		_Add( new MarkupHighlighter(), "htm xml xhtml svg plist rss" );
		_Add( new CssHighlighter(), "scss less" );
		_Add( new DiffHighlighter(), "patch udiff" );
	}

	void _Add( TextHighlighter* p, const char* pzAliases )
	{
		cAll.push_back( std::unique_ptr<TextHighlighter>( p ) );
		cByName[p->GetName()] = p;
		std::string c( pzAliases );
		size_t s = 0;
		while( s < c.size() )
		{
			size_t e = c.find( ' ', s );
			if( e == NPOS )
				e = c.size();
			if( e > s )
				cByName[c.substr( s, e - s )] = p;
			s = e + 1;
		}
	}
};

const Registry& registry()
{
	static Registry s_cRegistry;
	return s_cRegistry;
}

} // namespace

const TextHighlighter* TextHighlighter::Find( const std::string& cLanguage )
{
	std::string c = cLanguage;
	size_t s = c.find_first_not_of( " \t." );
	if( s == NPOS )
		return NULL;
	c.erase( 0, s );
	size_t e = c.find_first_of( " \t{" );
	if( e != NPOS )
		c.erase( e );
	std::transform( c.begin(), c.end(), c.begin(), ::tolower );
	const Registry& r = registry();
	std::unordered_map<std::string, const TextHighlighter*>::const_iterator i = r.cByName.find( c );
	return i == r.cByName.end() ? NULL : i->second;
}

void TextHighlighter::GetLanguages( std::vector<std::string>* pcNames )
{
	pcNames->clear();
	const Registry& r = registry();
	for( size_t i = 0; i < r.cAll.size(); ++i )
		pcNames->push_back( r.cAll[i]->GetName() );
	std::sort( pcNames->begin(), pcNames->end() );
}

// --- Themes ---------------------------------------------------------------------------

static TextColour rgb( int n )
{
	return TextColour( ( ( n >> 16 ) & 0xff ) / 255.0, ( ( n >> 8 ) & 0xff ) / 255.0, ( n & 0xff ) / 255.0 );
}

// Pyro's ember: keywords and tags in its red-orange, warm numbers, cool
// names and strings
static TextHighlightTheme make_light()
{
	TextHighlightTheme s_sTheme;
	{
		TextTokenStyle* t = s_sTheme.asTokens;
		t[TOKEN_COMMENT] = TextTokenStyle( rgb( 0x6e7781 ), true );
		t[TOKEN_STRING] = TextTokenStyle( rgb( 0x1a7f37 ) );
		t[TOKEN_NUMBER] = TextTokenStyle( rgb( 0xb35900 ) );
		t[TOKEN_KEYWORD] = TextTokenStyle( rgb( 0xc2410c ) );
		t[TOKEN_TYPE] = TextTokenStyle( rgb( 0x0e7490 ) );
		t[TOKEN_CONSTANT] = TextTokenStyle( rgb( 0xb35900 ) );
		t[TOKEN_PREPROCESSOR] = TextTokenStyle( rgb( 0x8250df ) );
		t[TOKEN_FUNCTION] = TextTokenStyle( rgb( 0x1f5fbf ) );
		t[TOKEN_VARIABLE] = TextTokenStyle( rgb( 0x953800 ) );
		t[TOKEN_TAG] = TextTokenStyle( rgb( 0xc2410c ) );
		t[TOKEN_ATTRIBUTE] = TextTokenStyle( rgb( 0x0e7490 ) );
		t[TOKEN_INSERTED] = TextTokenStyle( rgb( 0x1a7f37 ) );
		t[TOKEN_DELETED] = TextTokenStyle( rgb( 0xcf222e ) );
	}
	return s_sTheme;
}

static TextHighlightTheme make_dark()
{
	TextHighlightTheme s_sTheme;
	{
		TextTokenStyle* t = s_sTheme.asTokens;
		t[TOKEN_COMMENT] = TextTokenStyle( rgb( 0x8b949e ), true );
		t[TOKEN_STRING] = TextTokenStyle( rgb( 0x7ee787 ) );
		t[TOKEN_NUMBER] = TextTokenStyle( rgb( 0xffa657 ) );
		t[TOKEN_KEYWORD] = TextTokenStyle( rgb( 0xff7b54 ) );
		t[TOKEN_TYPE] = TextTokenStyle( rgb( 0x56d4dd ) );
		t[TOKEN_CONSTANT] = TextTokenStyle( rgb( 0xffa657 ) );
		t[TOKEN_PREPROCESSOR] = TextTokenStyle( rgb( 0xd2a8ff ) );
		t[TOKEN_FUNCTION] = TextTokenStyle( rgb( 0x79c0ff ) );
		t[TOKEN_VARIABLE] = TextTokenStyle( rgb( 0xffc680 ) );
		t[TOKEN_TAG] = TextTokenStyle( rgb( 0xff7b54 ) );
		t[TOKEN_ATTRIBUTE] = TextTokenStyle( rgb( 0x56d4dd ) );
		t[TOKEN_INSERTED] = TextTokenStyle( rgb( 0x7ee787 ) );
		t[TOKEN_DELETED] = TextTokenStyle( rgb( 0xff7b72 ) );
	}
	return s_sTheme;
}

const TextHighlightTheme& TextHighlightTheme::Light()
{
	static const TextHighlightTheme s_sTheme = make_light();
	return s_sTheme;
}

const TextHighlightTheme& TextHighlightTheme::Dark()
{
	static const TextHighlightTheme s_sTheme = make_dark();
	return s_sTheme;
}

} // End of namespace
