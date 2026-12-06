#include <stdio.h>
#include <math.h>
#include "view.h"

#include <graphics/controllook.h>
#include <graphics/colour.h>
#include <graphics/fillstyle.h>
#include <graphics/penstyle.h>
#include <graphics/textmetrics.h>

using namespace graphics;

///////////////////////////////////////////////////////////////////////////////
// FieldStatesView
///////////////////////////////////////////////////////////////////////////////

/* What a sample shows besides the field's frame */
enum
{
	SAMPLE_CARET		= 0x01,	/* the caret after the text */
	SAMPLE_PLACEHOLDER	= 0x02,	/* the text is a placeholder, drawn faded */
	SAMPLE_SEARCH		= 0x04,	/* a search glyph before the text */
	SAMPLE_CLEAR		= 0x08,	/* a clear glyph at the end */
	SAMPLE_CLEAR_HOVER	= 0x10,	/* ... with the mouse over it */
	SAMPLE_SELECTION	= 0x20	/* "some" in the text is selected */
};

struct FieldStateSample
{
	const char* pzName;
	uint32 nState;
	const char* pzText;
	uint32 nShow;
};

static const FieldStateSample g_asFieldStates[] =
{
	{ "Normal",				ControlLook::STATE_NORMAL,	"Plain text", 0 },
	{ "Hover",				ControlLook::STATE_HOVER,	"Mouse over it", 0 },
	{ "Focused",			ControlLook::STATE_FOCUSED,	"Typing here", SAMPLE_CARET },
	{ "Disabled",			ControlLook::STATE_DISABLED,	"Can't edit", 0 },
	{ "Warning",			ControlLook::STATE_WARNING,	"Looks odd", 0 },
	{ "Error",				ControlLook::STATE_ERROR,	"Not a number", 0 },
	{ "Error, focused",		ControlLook::STATE_ERROR | ControlLook::STATE_FOCUSED, "12a", SAMPLE_CARET },
	{ "Focused, inactive window", ControlLook::STATE_FOCUSED | ControlLook::STATE_INACTIVE_WINDOW, "Was typing", SAMPLE_CARET },
	{ "Disabled, warning",	ControlLook::STATE_DISABLED | ControlLook::STATE_WARNING, "Can't edit", 0 },
	{ "No frame, focused",	ControlLook::STATE_NO_FRAME | ControlLook::STATE_FOCUSED, "Borderless", SAMPLE_CARET },
	{ "No frame, error",	ControlLook::STATE_NO_FRAME | ControlLook::STATE_ERROR, "Borderless", 0 },
	{ "Search, empty",		ControlLook::STATE_NORMAL,	"Search", SAMPLE_SEARCH | SAMPLE_PLACEHOLDER },
	{ "Search, focused",	ControlLook::STATE_FOCUSED,	"pyro", SAMPLE_SEARCH | SAMPLE_CLEAR | SAMPLE_CLEAR_HOVER | SAMPLE_CARET },
	{ "Selection",			ControlLook::STATE_FOCUSED,	"Select some text", SAMPLE_SELECTION },
	{ "Selection, inactive window", ControlLook::STATE_FOCUSED | ControlLook::STATE_INACTIVE_WINDOW, "Select some text", SAMPLE_SELECTION },
	{ "Search, disabled",	ControlLook::STATE_DISABLED,	"pyro", SAMPLE_SEARCH | SAMPLE_CLEAR },
};

static const int g_nFieldStates = sizeof( g_asFieldStates ) / sizeof( g_asFieldStates[0] );
static const int g_nColumns = 3;
static const float g_vCellWidth = 196.0f;
static const float g_vLabelHeight = 16.0f;
static const float g_vFieldHeight = 24.0f;
static const float g_vCellHeight = g_vLabelHeight + 2.0f + g_vFieldHeight;
static const float g_vGapX = 10.0f;
static const float g_vGapY = 6.0f;

FieldStatesView::FieldStatesView(const os::Rect& cFrame)
	: os::View(cFrame, "field_states", os::CF_FOLLOW_LEFT | os::CF_FOLLOW_TOP, os::WID_WILL_DRAW | os::WID_FULL_UPDATE_ON_RESIZE) {
}

os::Point FieldStatesView::GetPreferredSize(bool bLargest) const {
	const int nRows = ( g_nFieldStates + g_nColumns - 1 ) / g_nColumns;
	return os::Point( g_nColumns * g_vCellWidth + ( g_nColumns - 1 ) * g_vGapX,
					  nRows * g_vCellHeight + ( nRows - 1 ) * g_vGapY );
}

void FieldStatesView::Paint(const os::Rect& cUpdateRect) {
	// Drawn in Paint( const Rect&, graphics::Graphics& ), by the control look
}

/* The text colour of a field: faded when disabled or a placeholder */
static void text_colour( Colour& cResult, uint32 nState, bool bPlaceholder )
{
	Colour cText( Colour::COL_TEXT );
	Colour cBackground( Colour::COL_TEXT_BACKGROUND );
	double vFade = 0.0;
	if( nState & ControlLook::STATE_DISABLED )
		vFade = 0.55;
	else if( bPlaceholder )
		vFade = 0.45;
	cResult.m_nRed = cText.m_nRed * ( 1.0 - vFade ) + cBackground.m_nRed * vFade;
	cResult.m_nGreen = cText.m_nGreen * ( 1.0 - vFade ) + cBackground.m_nGreen * vFade;
	cResult.m_nBlue = cText.m_nBlue * ( 1.0 - vFade ) + cBackground.m_nBlue * vFade;
	cResult.m_nAlpha = 1.0;
}

void FieldStatesView::Paint(const os::Rect& cUpdateRect, graphics::Graphics& cGraphics) {
	ControlLook* pcLook = ControlLook::Get();

	pcLook->DrawBackground( cGraphics, this, GetBounds(), ControlLook::STATE_NORMAL );

	for( int i = 0; i < g_nFieldStates; ++i )
	{
		const FieldStateSample& sSample = g_asFieldStates[i];
		const float x = ( i % g_nColumns ) * ( g_vCellWidth + g_vGapX );
		const float y = ( i / g_nColumns ) * ( g_vCellHeight + g_vGapY );
		const uint32 nState = sSample.nState;

		// The name above the field
		const os::Rect cLabel( x, y, x + g_vCellWidth - 1, y + g_vLabelHeight - 1 );
		pcLook->DrawLabel( cGraphics, this, cLabel, sSample.pzName, ControlLook::STATE_NORMAL,
						   TEXTLAYOUT_ALIGN_LEFT, TEXTLAYOUT_ALIGN_MIDDLE );

		// The field, as a text field's Paint() would draw it with a fixed state
		const float vTop = y + g_vLabelHeight + 2.0f;
		const os::Rect cField( x, vTop, x + g_vCellWidth - 1, vTop + g_vFieldHeight - 1 );
		pcLook->DrawTextField( cGraphics, this, cField, nState );

		os::Rect cContent = pcLook->GetTextFieldContentRect( this, cField, nState );
		const float vGlyph = 16.0f;
		const float vGlyphTop = floor( cContent.top + ( cContent.Height() + 1.0f - vGlyph ) / 2.0f );
		if( sSample.nShow & SAMPLE_SEARCH )
		{
			const os::Rect cGlyph( cContent.left, vGlyphTop, cContent.left + vGlyph - 1, vGlyphTop + vGlyph - 1 );
			pcLook->DrawFieldGlyph( cGraphics, this, cGlyph, ControlLook::FIELD_GLYPH_SEARCH, nState );
			cContent.left += vGlyph + 4.0f;
		}
		if( sSample.nShow & SAMPLE_CLEAR )
		{
			const os::Rect cGlyph( cContent.right - vGlyph + 1, vGlyphTop, cContent.right, vGlyphTop + vGlyph - 1 );
			uint32 nGlyphState = nState;
			if( sSample.nShow & SAMPLE_CLEAR_HOVER )
				nGlyphState |= ControlLook::STATE_HOVER;
			pcLook->DrawFieldGlyph( cGraphics, this, cGlyph, ControlLook::FIELD_GLYPH_CLEAR, nGlyphState );
			cContent.right -= vGlyph + 4.0f;
		}

		// The text
		Colour cText;
		text_colour( cText, nState, ( sSample.nShow & SAMPLE_PLACEHOLDER ) != 0 );
		PenStyle cTextPen( cText );
		cGraphics.SetPen( cTextPen );
		cGraphics.DrawText( cContent, sSample.pzText, TEXTLAYOUT_ALIGN_LEFT, false, TEXTLAYOUT_ALIGN_MIDDLE );

		// The selection: "some", over the text in the selection colours
		if( sSample.nShow & SAMPLE_SELECTION )
		{
			const os::String cBefore( "Select " );
			const os::String cSelected( "some" );
			const float vStart = cContent.left + MeasureText( cBefore, false ).x;
			const float vWidth = MeasureText( cSelected, false ).x;
			const os::Rect cSelection( floor( vStart ), cContent.top + 1, floor( vStart + vWidth ), cContent.bottom - 1 );

			Colour cSelBackground, cSelText;
			pcLook->GetSelectionColours( this, nState, cSelBackground, cSelText );
			FillStyleSolid cSelFill( cSelBackground );
			cGraphics.SetFillStyle( cSelFill );
			cGraphics.FillRectangle( cSelection );

			PenStyle cSelPen( cSelText );
			cGraphics.SetPen( cSelPen );
			os::Rect cSelTextRect = cContent;
			cSelTextRect.left = vStart;
			cGraphics.DrawText( cSelTextRect, cSelected, TEXTLAYOUT_ALIGN_LEFT, false, TEXTLAYOUT_ALIGN_MIDDLE );
		}

		// The caret, just after the text
		if( ( sSample.nShow & SAMPLE_CARET ) && !( sSample.nShow & SAMPLE_PLACEHOLDER ) )
		{
			const float vCaretX = cContent.left + MeasureText( sSample.pzText, false ).x + 1.0f;
			const os::Rect cCaret( vCaretX, cContent.top + 1, vCaretX, cContent.bottom - 1 );
			pcLook->DrawCaret( cGraphics, this, cCaret, nState );
		}
	}
}

///////////////////////////////////////////////////////////////////////////////
// FieldsLayoutView
///////////////////////////////////////////////////////////////////////////////

FieldsLayoutView::FieldsLayoutView(const os::Rect& cFrame) : BaseView(cFrame) {
}

void FieldsLayoutView::layout() {
	os::VLayoutNode* root = new os::VLayoutNode("");
	root->SetVAlignment(os::ALIGN_TOP);

	// Every state, as the control look draws it
	os::HLayoutNode* pcStates = new os::HLayoutNode("states", 0.0f);
	pcStates->SetBorders(os::Rect(0, 3, 0, 3));
	FieldStatesView* pcStatesView = new FieldStatesView(os::Rect());
	const os::Point cStatesSize = pcStatesView->GetPreferredSize(false);
	os::LayoutNode* pcStatesNode = pcStates->AddChild(pcStatesView, 0.0f);
	pcStatesNode->ExtendMinSize(cStatesSize);
	pcStatesNode->LimitMaxSize(cStatesSize);
	pcStates->AddChild(new os::HLayoutSpacer(""));
	root->AddChild(pcStates);

	// The rows keep their own height (weight 0); this takes the rest
	root->AddChild(new os::VLayoutSpacer("bottom"));

	insertNode(root);
}

void FieldsLayoutView::alignmentChanged(os::alignment) {
}

void FieldsLayoutView::stateChanged(uint32 nState) {
	// The samples show every state already
}

void FieldsLayoutView::styleChanged(struct Style s) {
}

void FieldsLayoutView::reset(os::alignment alignment, os::state state) {
	alignmentChanged(alignment);
	stateChanged(state);
}
