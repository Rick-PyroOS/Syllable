/*  os::Splitter: the layout from the ratio and the limits, dragging the
 *  bar, the keys, collapsing and restoring, the handlers, resizing, and a
 *  splitter in a splitter.
 */

#include <gtest/gtest.h>

#include <gui/splitter.h>
#include <gui/guidefines.h>

#include <vector>

using namespace os;

namespace
{
	// 400 x 200: 6 for the bar, 10 at least for each view
	struct Split
	{
		View* pcOne;
		View* pcTwo;
		Splitter* pcSplitter;
		Split( orientation eOrientation = HORIZONTAL, const Rect& cFrame = Rect( 0, 0, 399, 199 ) )
		{
			pcOne = new View( Rect( 0, 0, 10, 10 ), "one" );
			pcTwo = new View( Rect( 0, 0, 10, 10 ), "two" );
			pcSplitter = new Splitter( cFrame, "split", pcOne, pcTwo, eOrientation );
			pcSplitter->SetSeparatorWidth( 6 );
		}
		~Split()
		{
			delete pcSplitter;
		}
		View* Bar() const { return pcSplitter->SeparatorView(); }
		void Key( char c, uint32 nQualifiers = 0 )
		{
			const char z[2] = { c, 0 };
			Bar()->KeyDown( z, z, nQualifiers );
		}
	};
}

TEST( SplitterTest, RatioLaysOutTheViews )
{
	Split s;
	EXPECT_FLOAT_EQ( 0.5f, s.pcSplitter->GetSplitRatio() );
	// 10 + half of 400 - 6 - 20, rounded
	EXPECT_FLOAT_EQ( 197.0f, s.pcSplitter->GetSplitPosition() );
	EXPECT_EQ( Rect( 0, 0, 196, 199 ), s.pcOne->GetFrame() );
	EXPECT_EQ( Rect( 197, 0, 202, 199 ), s.Bar()->GetFrame() );
	EXPECT_EQ( Rect( 203, 0, 399, 199 ), s.pcTwo->GetFrame() );
	s.pcSplitter->SetSplitRatio( 0.0f );
	EXPECT_FLOAT_EQ( 10.0f, s.pcSplitter->GetSplitPosition() );
	s.pcSplitter->SetSplitRatio( 2.0f );	// Kept to 1
	EXPECT_FLOAT_EQ( 1.0f, s.pcSplitter->GetSplitRatio() );
	EXPECT_EQ( 399.0f, s.pcTwo->GetFrame().right );
	EXPECT_FLOAT_EQ( 10.0f, s.pcTwo->GetFrame().Width() + 1.0f );
}

TEST( SplitterTest, StackedViewsSplitTopToBottom )
{
	Split s( VERTICAL );
	EXPECT_EQ( VERTICAL, s.pcSplitter->GetOrientation() );
	// 10 + half of 200 - 6 - 20
	EXPECT_FLOAT_EQ( 97.0f, s.pcSplitter->GetSplitPosition() );
	EXPECT_EQ( Rect( 0, 97, 399, 102 ), s.Bar()->GetFrame() );
	EXPECT_EQ( Rect( 0, 103, 399, 199 ), s.pcTwo->GetFrame() );
	// Up and down move a level bar; left and right do not
	s.Key( VK_DOWN_ARROW );
	EXPECT_FLOAT_EQ( 107.0f, s.pcSplitter->GetSplitPosition() );
	s.Key( VK_RIGHT_ARROW );
	EXPECT_FLOAT_EQ( 107.0f, s.pcSplitter->GetSplitPosition() );
	s.pcSplitter->SetOrientation( HORIZONTAL );
	EXPECT_EQ( 199.0f, s.pcOne->GetFrame().bottom );
	EXPECT_FLOAT_EQ( 0.0f, s.Bar()->GetFrame().top );
}

TEST( SplitterTest, DragMovesTheBarWithinTheLimits )
{
	Split s;
	std::vector<float> cMoves;
	s.pcSplitter->on_moved( [&]( float v ) { cMoves.push_back( v ); } );
	s.pcSplitter->SetSplitLimits( 100, 150 );
	// 100 + half of 400 - 6 - 250
	EXPECT_FLOAT_EQ( 172.0f, s.pcSplitter->GetSplitPosition() );
	View* pcBar = s.Bar();
	pcBar->MouseMove( Point( 2, 50 ), MOUSE_ENTERED, 0, NULL );
	pcBar->MouseDown( Point( 2, 50 ), 1 );
	pcBar->MouseMove( Point( 32, 50 ), MOUSE_INSIDE, 1, NULL );
	EXPECT_FLOAT_EQ( 202.0f, s.pcSplitter->GetSplitPosition() );
	ASSERT_EQ( 1u, cMoves.size() );
	EXPECT_NEAR( ( 202.0f - 100.0f ) / 144.0f, cMoves[0], 0.001f );
	// The bar moved under the pointer: in its own place again
	pcBar->MouseMove( Point( -8, 50 ), MOUSE_INSIDE, 1, NULL );
	EXPECT_FLOAT_EQ( 192.0f, s.pcSplitter->GetSplitPosition() );
	// Stopped by the second view's limit; the way back starts from the
	// bar, not from where the pointer went (held 2 into the bar: -10 in
	// it is 12 back)
	pcBar->MouseMove( Point( 300, 50 ), MOUSE_OUTSIDE, 1, NULL );
	EXPECT_FLOAT_EQ( 244.0f, s.pcSplitter->GetSplitPosition() );
	pcBar->MouseMove( Point( -10, 50 ), MOUSE_OUTSIDE, 1, NULL );
	EXPECT_FLOAT_EQ( 232.0f, s.pcSplitter->GetSplitPosition() );
	pcBar->MouseUp( Point( -10, 50 ), 1, NULL );
	const size_t nMoves = cMoves.size();
	pcBar->MouseMove( Point( 50, 50 ), MOUSE_OUTSIDE, 0, NULL );
	EXPECT_FLOAT_EQ( 232.0f, s.pcSplitter->GetSplitPosition() );
	EXPECT_EQ( nMoves, cMoves.size() );
	// SetSplitRatio() is the program's: no handler
	s.pcSplitter->SetSplitRatio( 0.0f );
	EXPECT_FLOAT_EQ( 100.0f, s.pcSplitter->GetSplitPosition() );
	EXPECT_EQ( nMoves, cMoves.size() );
}

TEST( SplitterTest, KeysNudgeTheBar )
{
	Split s;
	int nMoves = 0;
	const HandlerId nId = s.pcSplitter->on_moved( [&]( float ) { ++nMoves; } );
	s.Key( VK_RIGHT_ARROW );
	EXPECT_FLOAT_EQ( 207.0f, s.pcSplitter->GetSplitPosition() );
	s.Key( VK_LEFT_ARROW, QUAL_LCTRL );
	EXPECT_FLOAT_EQ( 206.0f, s.pcSplitter->GetSplitPosition() );
	s.Key( VK_UP_ARROW );	// Not for an upright bar
	EXPECT_FLOAT_EQ( 206.0f, s.pcSplitter->GetSplitPosition() );
	s.Key( VK_HOME );
	EXPECT_FLOAT_EQ( 10.0f, s.pcSplitter->GetSplitPosition() );
	EXPECT_FLOAT_EQ( 0.0f, s.pcSplitter->GetSplitRatio() );
	s.Key( VK_END );
	EXPECT_FLOAT_EQ( 384.0f, s.pcSplitter->GetSplitPosition() );
	EXPECT_FLOAT_EQ( 1.0f, s.pcSplitter->GetSplitRatio() );
	EXPECT_EQ( 4, nMoves );
	EXPECT_TRUE( s.pcSplitter->remove_handler( nId ) );
	s.Key( VK_HOME );
	EXPECT_EQ( 4, nMoves );
}

TEST( SplitterTest, CollapseAndRestore )
{
	Split s;
	std::vector<float> cMoves;
	s.pcSplitter->on_moved( [&]( float v ) { cMoves.push_back( v ); } );
	s.pcSplitter->SetSplitRatio( 0.25f );
	const float vBefore = s.pcSplitter->GetSplitPosition();

	// A double-click collapses the first view by default
	EXPECT_EQ( 1, s.pcSplitter->GetCollapsible() );
	s.pcSplitter->ToggleCollapse();
	EXPECT_EQ( 1, s.pcSplitter->GetCollapsed() );
	EXPECT_FLOAT_EQ( 0.0f, s.pcSplitter->GetSplitPosition() );
	EXPECT_FLOAT_EQ( 0.0f, s.Bar()->GetFrame().left );
	EXPECT_EQ( Rect( 6, 0, 399, 199 ), s.pcTwo->GetFrame() );
	// And back to where it was
	s.pcSplitter->ToggleCollapse();
	EXPECT_EQ( 0, s.pcSplitter->GetCollapsed() );
	EXPECT_FLOAT_EQ( vBefore, s.pcSplitter->GetSplitPosition() );
	EXPECT_EQ( ( std::vector<float>{ 0.0f, 0.25f } ), cMoves );

	// Return does it too
	s.Key( VK_ENTER );
	EXPECT_EQ( 1, s.pcSplitter->GetCollapsed() );
	s.Key( VK_SPACE );
	EXPECT_EQ( 0, s.pcSplitter->GetCollapsed() );

	// The second view
	s.pcSplitter->SetCollapsible( 2 );
	s.pcSplitter->ToggleCollapse();
	EXPECT_EQ( 2, s.pcSplitter->GetCollapsed() );
	EXPECT_EQ( Rect( 394, 0, 399, 199 ), s.Bar()->GetFrame() );
	EXPECT_EQ( 393.0f, s.pcOne->GetFrame().right );
	EXPECT_FLOAT_EQ( 1.0f, cMoves.back() );
	s.pcSplitter->Restore();
	EXPECT_FLOAT_EQ( vBefore, s.pcSplitter->GetSplitPosition() );

	// Neither
	s.pcSplitter->SetCollapsible( 0 );
	const size_t nMoves = cMoves.size();
	s.pcSplitter->ToggleCollapse();
	EXPECT_EQ( 0, s.pcSplitter->GetCollapsed() );
	EXPECT_EQ( nMoves, cMoves.size() );
	// The program can still collapse either
	s.pcSplitter->Collapse( 1 );
	EXPECT_EQ( 1, s.pcSplitter->GetCollapsed() );
}

TEST( SplitterTest, DraggingACollapsedViewOpensIt )
{
	Split s;
	s.pcSplitter->Collapse( 1 );
	View* pcBar = s.Bar();
	pcBar->MouseDown( Point( 3, 50 ), 1 );
	pcBar->MouseMove( Point( 53, 50 ), MOUSE_INSIDE, 1, NULL );
	EXPECT_EQ( 0, s.pcSplitter->GetCollapsed() );
	EXPECT_FLOAT_EQ( 50.0f, s.pcSplitter->GetSplitPosition() );
	pcBar->MouseUp( Point( 3, 50 ), 1, NULL );
}

TEST( SplitterTest, ResizeKeepsTheRatio )
{
	Split s;
	s.pcSplitter->SetSplitRatio( 0.25f );
	s.pcSplitter->ResizeTo( 799, 199 );
	// 10 + a quarter of 800 - 6 - 20, rounded
	EXPECT_FLOAT_EQ( 0.25f, s.pcSplitter->GetSplitRatio() );
	EXPECT_FLOAT_EQ( floor( 10.0f + 774.0f * 0.25f + 0.5f ), s.pcSplitter->GetSplitPosition() );
	EXPECT_EQ( 799.0f, s.pcTwo->GetFrame().right );
}

TEST( SplitterTest, SplitterInASplitter )
{
	View* pcLeft = new View( Rect( 0, 0, 10, 10 ), "left" );
	View* pcTop = new View( Rect( 0, 0, 10, 10 ), "top" );
	View* pcBottom = new View( Rect( 0, 0, 10, 10 ), "bottom" );
	Splitter* pcInner = new Splitter( Rect( 0, 0, 99, 99 ), "inner", pcTop, pcBottom, VERTICAL );
	Splitter* pcOuter = new Splitter( Rect( 0, 0, 399, 199 ), "outer", pcLeft, pcInner, HORIZONTAL );
	pcOuter->SetSeparatorWidth( 6 );
	pcInner->SetSeparatorWidth( 6 );
	// The inner splitter fills the right; its own split is top to bottom
	EXPECT_EQ( 399.0f, pcInner->GetFrame().right );
	EXPECT_FLOAT_EQ( 200.0f, pcInner->GetFrame().Height() + 1.0f );
	EXPECT_FLOAT_EQ( 0.0f, pcInner->SeparatorView()->GetFrame().left );
	EXPECT_FLOAT_EQ( pcInner->GetFrame().Width(), pcInner->SeparatorView()->GetFrame().right );
	// Stacked, it wants both views and its bar tall, the wider view wide
	EXPECT_FLOAT_EQ( 26.0f, pcInner->GetPreferredSize( false ).y );
	EXPECT_FLOAT_EQ( 10.0f, pcInner->GetPreferredSize( false ).x );
	// Moving the outer bar resizes the inner, which keeps its ratio
	pcOuter->SplitTo( 100 );
	EXPECT_FLOAT_EQ( 294.0f, pcInner->GetFrame().Width() + 1.0f );
	EXPECT_FLOAT_EQ( 0.5f, pcInner->GetSplitRatio() );
	EXPECT_FLOAT_EQ( 293.0f, pcInner->SeparatorView()->GetFrame().right );
	delete pcOuter;
}
