// Graphics (C)opyright 2026 The Pyro developers
//
// This is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2 of the License, or
// (at your option) any later version.

#include <graphics/textmarkdown.h>

#include <algorithm>
#include <ctype.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

namespace graphics
{

// --- Export ----------------------------------------------------------------------

namespace
{
	// What Markdown can say about a character, as a stack of open markers
	enum Mark
	{
		MARK_BOLD,
		MARK_ITALIC,
		MARK_STRIKE,
		MARK_UNDERLINE,
		MARK_LINK,
		MARK_CODE
	};

	struct Open
	{
		Mark eMark;
		std::string cLink;
	};

	bool has_mark( const TextStyle& s, Mark e, std::string* pcLink )
	{
		switch( e )
		{
			case MARK_BOLD: return s.Has( TextStyle::BOLD );
			case MARK_ITALIC: return s.Has( TextStyle::ITALIC );
			case MARK_STRIKE: return s.Has( TextStyle::STRIKETHROUGH );
			case MARK_UNDERLINE: return s.Has( TextStyle::UNDERLINE );
			case MARK_CODE: return s.Has( TextStyle::MONOSPACE );
			case MARK_LINK:
				if( pcLink != NULL )
					*pcLink = s.cLink;
				return !s.cLink.empty();
		}
		return false;
	}

	const char* opener( Mark e )
	{
		switch( e )
		{
			case MARK_BOLD: return "**";
			case MARK_ITALIC: return "*";
			case MARK_STRIKE: return "~~";
			case MARK_UNDERLINE: return "<u>";
			case MARK_LINK: return "[";
			case MARK_CODE: return "`";
		}
		return "";
	}

	std::string closer( const Open& o )
	{
		switch( o.eMark )
		{
			case MARK_UNDERLINE: return "</u>";
			case MARK_LINK: return "](" + o.cLink + ")";
			default: return opener( o.eMark );
		}
	}

	bool still_on( const Open& o, const TextStyle& s )
	{
		std::string cLink;
		bool b = has_mark( s, o.eMark, &cLink );
		return b && ( o.eMark != MARK_LINK || cLink == o.cLink );
	}

	// Escape what the importer would read as markup
	void append_escaped( std::string& r, const std::string& c, bool bLineStart )
	{
		for( size_t i = 0; i < c.size(); ++i )
		{
			char ch = c[i];
			bool bStart = bLineStart && i == 0;
			if( ch == '\\' || ch == '*' || ch == '_' || ch == '`' || ch == '~' || ch == '[' || ch == ']' || ch == '<' ||
			    ( bStart && ( ch == '#' || ch == '>' || ch == '-' || ch == '+' ) ) )
				r += '\\';
			else if( bStart && isdigit( ( unsigned char )ch ) )
			{
				// "1." at a line start would be a list
				size_t j = i;
				while( j < c.size() && isdigit( ( unsigned char )c[j] ) )
					j++;
				if( j < c.size() && ( c[j] == '.' || c[j] == ')' ) )
				{
					r.append( c, i, j - i );
					r += '\\';
					i = j - 1;
					continue;
				}
			}
			r += ch;
		}
	}

	std::string paragraph_prefix( const TextEngine& e, int nPara, const ParagraphStyle& ps )
	{
		std::string r;
		if( ps.bQuote )
			r += "> ";
		if( ps.nHeading >= 1 && ps.nHeading <= 6 )
			return r + std::string( ps.nHeading, '#' ) + " ";
		if( ps.nList != ParagraphStyle::LIST_NONE )
		{
			r += std::string( ps.nIndent * 2, ' ' );
			if( ps.nList == ParagraphStyle::LIST_BULLET )
				r += "- ";
			else
				r += e.GetListMarker( nPara ) + " ";
		}
		return r;
	}
}

std::string TextToMarkdown( const TextEngine& cEngine, const TextRange& cRange )
{
	TextRange r = cRange.Normalized();
	std::string r_md;
	for( int n = r.cStart.nParagraph; n <= r.cEnd.nParagraph && n < cEngine.GetParagraphCount(); ++n )
	{
		const ParagraphStyle& ps = cEngine.GetParagraphStyle( n );
		const std::string& cText = cEngine.GetParagraph( n );
		int nStart = n == r.cStart.nParagraph ? r.cStart.nOffset : 0;
		int nEnd = n == r.cEnd.nParagraph ? r.cEnd.nOffset : cText.size();

		if( n > r.cStart.nParagraph )
		{
			// List items stay together; quote paragraphs are kept apart by
			// an empty quote line (consecutive "> " lines are one
			// paragraph); else a blank line
			const ParagraphStyle& prev = cEngine.GetParagraphStyle( n - 1 );
			bool bList = ps.nList != ParagraphStyle::LIST_NONE && prev.nList != ParagraphStyle::LIST_NONE;
			bool bQuotes = ps.bQuote && prev.bQuote;
			r_md += bList ? "\n" : bQuotes ? "\n>\n" : "\n\n";
		}
		r_md += paragraph_prefix( cEngine, n, ps );

		std::vector<TextStyleRun> cRuns;
		cEngine.GetStyleRuns( n, &cRuns );
		std::vector<Open> cOpen;
		bool bLineStart = true;
		// Spaces at a run's ends go outside its markers ("**bold** next",
		// not "**bold **next": Markdown readers don't take a marker next to
		// a space as one).  A run's trailing spaces wait here until it is
		// known whether markers close after it.
		std::string cSpaces;
		for( size_t k = 0; k < cRuns.size(); ++k )
		{
			int s = std::max( cRuns[k].nStart, nStart ), e = std::min( cRuns[k].nEnd, nEnd );
			if( s >= e )
				continue;
			const TextStyle& t = cEngine.GetStyle( cRuns[k].nStyle );
			std::string cPart = cText.substr( s, e - s );
			bool bPlain = !t.Has( TextStyle::MONOSPACE );
			size_t nLead = 0, nTrail = cPart.size();
			if( bPlain )
			{
				while( nLead < cPart.size() && ( cPart[nLead] == ' ' || cPart[nLead] == '\t' ) )
					nLead++;
				while( nTrail > nLead && ( cPart[nTrail - 1] == ' ' || cPart[nTrail - 1] == '\t' ) )
					nTrail--;
			}
			// Close down to the first marker that ends here, then reopen the rest
			size_t nKeep = 0;
			while( nKeep < cOpen.size() && still_on( cOpen[nKeep], t ) )
				nKeep++;
			std::vector<Open> cReopen;
			while( cOpen.size() > nKeep )
			{
				r_md += closer( cOpen.back() );
				if( still_on( cOpen.back(), t ) )
					cReopen.insert( cReopen.begin(), cOpen.back() );
				cOpen.pop_back();
			}
			if( bPlain && nLead == cPart.size() )
			{
				// Only spaces: no markers opened for them
				cSpaces += cPart;
				continue;
			}
			bool bOpens = !cReopen.empty();
			static const Mark aeOrder[] = { MARK_LINK, MARK_BOLD, MARK_ITALIC, MARK_STRIKE, MARK_UNDERLINE, MARK_CODE };
			for( size_t m = 0; m < sizeof( aeOrder ) / sizeof( aeOrder[0] ) && !bOpens; ++m )
			{
				bool bAlready = false;
				for( size_t i = 0; i < cOpen.size(); ++i )
					if( cOpen[i].eMark == aeOrder[m] )
						bAlready = true;
				if( !bAlready && has_mark( t, aeOrder[m], NULL ) )
					bOpens = true;
			}
			r_md += cSpaces;
			cSpaces.clear();
			if( bOpens )
			{
				r_md += cPart.substr( 0, nLead );
				cPart.erase( 0, nLead );
				nTrail -= nLead;
			}
			for( size_t i = 0; i < cReopen.size(); ++i )
			{
				r_md += opener( cReopen[i].eMark );
				cOpen.push_back( cReopen[i] );
			}
			// New markers; code innermost, since nothing nests inside it
			for( size_t m = 0; m < sizeof( aeOrder ) / sizeof( aeOrder[0] ); ++m )
			{
				std::string cLink;
				if( !has_mark( t, aeOrder[m], &cLink ) )
					continue;
				bool bAlready = false;
				for( size_t i = 0; i < cOpen.size(); ++i )
					if( cOpen[i].eMark == aeOrder[m] )
						bAlready = true;
				if( bAlready )
					continue;
				Open o;
				o.eMark = aeOrder[m];
				o.cLink = cLink;
				r_md += opener( o.eMark );
				cOpen.push_back( o );
			}
			if( bPlain )
			{
				cSpaces = cPart.substr( nTrail );
				cPart.erase( nTrail );
			}
			bool bCode = !cOpen.empty() && cOpen.back().eMark == MARK_CODE;
			if( bCode )
				r_md += cPart;
			else
				append_escaped( r_md, cPart, bLineStart && cPart.find_first_not_of( " \t" ) == 0 );
			if( cPart.find_first_not_of( " \t" ) != std::string::npos )
				bLineStart = false;
		}
		while( !cOpen.empty() )
		{
			r_md += closer( cOpen.back() );
			cOpen.pop_back();
		}
		r_md += cSpaces;
	}
	return r_md;
}

// --- Import ----------------------------------------------------------------------

namespace
{
	struct InlineState
	{
		uint32_t nFlags;
		std::string cLink;
		InlineState() : nFlags( 0 ) {}
	};

	int intern( TextEngine& e, const InlineState& s )
	{
		if( s.nFlags == 0 && s.cLink.empty() )
			return 0;
		TextStyle t;
		t.nFlags = s.nFlags;
		t.cLink = s.cLink;
		return e.InternStyle( t );
	}

	bool starts( const std::string& c, size_t i, const char* pz )
	{
		return c.compare( i, strlen( pz ), pz ) == 0;
	}

	// The text of a link or a span: the matching ']' (skipping escapes)
	size_t find_close_bracket( const std::string& c, size_t i )
	{
		int nDepth = 0;
		for( ; i < c.size(); ++i )
		{
			if( c[i] == '\\' )
			{
				++i;
				continue;
			}
			if( c[i] == '[' )
				nDepth++;
			else if( c[i] == ']' )
			{
				if( nDepth == 0 )
					return i;
				nDepth--;
			}
		}
		return std::string::npos;
	}

	// One paragraph's inline Markdown into text and per-byte styles
	void parse_inline( TextEngine& e, const std::string& c, InlineState s, std::string* pcText, std::vector<int>* pcStyles )
	{
		for( size_t i = 0; i < c.size(); )
		{
			char ch = c[i];
			if( ch == '\\' && i + 1 < c.size() && ispunct( ( unsigned char )c[i + 1] ) )
			{
				*pcText += c[i + 1];
				pcStyles->push_back( intern( e, s ) );
				i += 2;
				continue;
			}
			if( ch == '`' )
			{
				size_t nEnd = c.find( '`', i + 1 );
				if( nEnd != std::string::npos )
				{
					InlineState t = s;
					t.nFlags |= TextStyle::MONOSPACE;
					int nStyle = intern( e, t );
					*pcText += c.substr( i + 1, nEnd - i - 1 );
					pcStyles->insert( pcStyles->end(), nEnd - i - 1, nStyle );
					i = nEnd + 1;
					continue;
				}
			}
			if( ch == '[' )
			{
				size_t nClose = find_close_bracket( c, i + 1 );
				if( nClose != std::string::npos && nClose + 1 < c.size() && c[nClose + 1] == '(' )
				{
					size_t nParen = c.find( ')', nClose + 2 );
					if( nParen != std::string::npos )
					{
						InlineState t = s;
						t.cLink = c.substr( nClose + 2, nParen - nClose - 2 );
						parse_inline( e, c.substr( i + 1, nClose - i - 1 ), t, pcText, pcStyles );
						i = nParen + 1;
						continue;
					}
				}
			}
			uint32_t nToggle = 0;
			size_t nLen = 0;
			if( starts( c, i, "**" ) || starts( c, i, "__" ) )
				nToggle = TextStyle::BOLD, nLen = 2;
			else if( starts( c, i, "~~" ) )
				nToggle = TextStyle::STRIKETHROUGH, nLen = 2;
			else if( starts( c, i, "<u>" ) )
			{
				s.nFlags |= TextStyle::UNDERLINE;
				i += 3;
				continue;
			}
			else if( starts( c, i, "</u>" ) )
			{
				s.nFlags &= ~TextStyle::UNDERLINE;
				i += 4;
				continue;
			}
			else if( ch == '*' || ( ch == '_' && ( i == 0 || !isalnum( ( unsigned char )c[i - 1] ) || ( s.nFlags & TextStyle::ITALIC ) ) ) )
				nToggle = TextStyle::ITALIC, nLen = 1;
			if( nToggle != 0 )
			{
				// Only a marker if it is closed later (or closes an open one)
				bool bOpen = ( s.nFlags & nToggle ) != 0;
				if( bOpen || c.find( c.substr( i, nLen ), i + nLen ) != std::string::npos )
				{
					s.nFlags ^= nToggle;
					i += nLen;
					continue;
				}
			}
			*pcText += ch;
			pcStyles->push_back( intern( e, s ) );
			i++;
		}
	}

	std::string trim_left( const std::string& c, size_t* pnSpaces )
	{
		size_t i = 0;
		while( i < c.size() && ( c[i] == ' ' || c[i] == '\t' ) )
			i += 1;
		if( pnSpaces != NULL )
			*pnSpaces = i;
		return c.substr( i );
	}

	// The block markup at a line's start: sets ps, returns the rest.
	// Returns false for a line that only continues the previous one.
	bool parse_block( const std::string& cLine, ParagraphStyle* ps, std::string* pcRest )
	{
		size_t nSpaces = 0;
		std::string c = trim_left( cLine, &nSpaces );
		*ps = ParagraphStyle();
		while( !c.empty() && c[0] == '>' )
		{
			ps->bQuote = true;
			c = trim_left( c.substr( 1 ), &nSpaces );
		}
		size_t nHashes = 0;
		while( nHashes < c.size() && c[nHashes] == '#' )
			nHashes++;
		if( nHashes >= 1 && nHashes <= 6 && ( nHashes == c.size() || c[nHashes] == ' ' ) )
		{
			ps->nHeading = nHashes;
			*pcRest = nHashes < c.size() ? c.substr( nHashes + 1 ) : std::string();
			return true;
		}
		if( c.size() >= 2 && ( c[0] == '-' || c[0] == '*' || c[0] == '+' ) && c[1] == ' ' )
		{
			ps->nList = ParagraphStyle::LIST_BULLET;
			ps->nIndent = nSpaces / 2;
			*pcRest = c.substr( 2 );
			return true;
		}
		size_t d = 0;
		while( d < c.size() && isdigit( ( unsigned char )c[d] ) )
			d++;
		if( d > 0 && d + 1 < c.size() && ( c[d] == '.' || c[d] == ')' ) && c[d + 1] == ' ' )
		{
			ps->nList = ParagraphStyle::LIST_NUMBER;
			ps->nIndent = nSpaces / 2;
			*pcRest = c.substr( d + 2 );
			return true;
		}
		*pcRest = c;
		return ps->bQuote;
	}
}

void MarkdownToRich( const std::string& cMarkdown, TextEngine& cEngine, std::string* pcText, std::vector<int>* pcStyles,
		     std::vector<ParagraphStyle>* pcParaStyles, ParagraphStyle* psFirstStyle )
{
	pcText->clear();
	pcStyles->clear();
	pcParaStyles->clear();
	*psFirstStyle = ParagraphStyle();

	// Lines into paragraphs: (style, inline Markdown)
	std::vector<std::pair<ParagraphStyle, std::string>> cParas;
	bool bOpen = false;	// the last paragraph can take more lines
	size_t nStart = 0;
	while( nStart <= cMarkdown.size() )
	{
		size_t nEnd = cMarkdown.find( '\n', nStart );
		if( nEnd == std::string::npos )
			nEnd = cMarkdown.size();
		std::string cLine = cMarkdown.substr( nStart, nEnd - nStart );
		if( !cLine.empty() && cLine[cLine.size() - 1] == '\r' )
			cLine.erase( cLine.size() - 1 );
		nStart = nEnd + 1;

		std::string cTrimmed = trim_left( cLine, NULL );
		if( cTrimmed.empty() || cTrimmed == ">" )
		{
			bOpen = false;
			continue;
		}
		ParagraphStyle ps;
		std::string cRest;
		bool bBlock = parse_block( cLine, &ps, &cRest );
		bool bNew = bBlock && ( ps.nHeading != 0 || ps.nList != ParagraphStyle::LIST_NONE );
		if( bOpen && !bNew && !cParas.empty() && cParas.back().first.nHeading == 0 &&
		    cParas.back().first.bQuote == ps.bQuote )
		{
			cParas.back().second += " " + cRest;
			continue;
		}
		cParas.push_back( std::make_pair( ps, cRest ) );
		bOpen = ps.nHeading == 0;
	}
	if( cParas.empty() )
		return;

	for( size_t i = 0; i < cParas.size(); ++i )
	{
		if( i > 0 )
		{
			*pcText += '\n';
			pcStyles->push_back( 0 );
			pcParaStyles->push_back( cParas[i].first );
		}
		else
			*psFirstStyle = cParas[i].first;
		parse_inline( cEngine, cParas[i].second, InlineState(), pcText, pcStyles );
	}
}

}
