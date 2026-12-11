// Graphics (C)opyright 2026 The Pyro developers
//
// This is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2 of the License, or
// (at your option) any later version.

#ifndef __F_GRAPHICS_TEXTMARKDOWN_H__
#define __F_GRAPHICS_TEXTMARKDOWN_H__

// Rich text in a TextEngine to and from Markdown, for RichTextControl's
// files and clipboard.  The subset both ways:
//
//   # to ######        headings              > text        block quote
//   - item, * item     bullet list           1. item       numbered list
//   (two spaces of indent per nested level)
//   **bold**  *italic*  ~~strike~~  `code`  <u>underline</u>  [text](url)
//   \* and friends     a literal character
//
// Blank lines separate paragraphs; lines without a blank line between
// them join with a space, as in Markdown.  Colours, highlights, sizes and
// alignment have no Markdown form and are dropped on export.

#include <graphics/textengine.h>

#include <string>
#include <vector>

namespace graphics
{

// The range as Markdown
std::string TextToMarkdown( const TextEngine& cEngine, const TextRange& cRange );

// Markdown parsed into what TextEngine::InsertRich() takes; the styles are
// interned in cEngine
void MarkdownToRich( const std::string& cMarkdown, TextEngine& cEngine, std::string* pcText, std::vector<int>* pcStyles,
		     std::vector<ParagraphStyle>* pcParaStyles, ParagraphStyle* psFirstStyle );

}

#endif	// __F_GRAPHICS_TEXTMARKDOWN_H__
