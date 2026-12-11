/*  Toasts and the on-screen display, without windows: where toasts go,
 *  the queue, timeouts and the pause while hovered on a simulated clock,
 *  the handlers and why a toast went; the OSD's same-kind update against
 *  a replace, its timeout and its clamping.
 */

#include <gtest/gtest.h>

#include <gui/toast.h>
#include <gui/osd.h>

#include <vector>

using namespace os;

namespace
{
	const bigtime_t MS = 1000;

	ToastInfo toast( const char* pzTitle, int nTimeout = 5000 )
	{
		ToastInfo s;
		s.cTitle = pzTitle;
		s.cBody = "Something happened";
		s.nTimeout = nTimeout;
		return s;
	}

	// Run a stack's clock from nFrom to nTo in 16 ms steps, as its timer would
	bigtime_t run( ToastStack& cStack, bigtime_t nFrom, bigtime_t nTo )
	{
		for( bigtime_t t = nFrom; t <= nTo; t += 16 * MS )
			cStack.Advance( t );
		cStack.Advance( nTo );
		return nTo;
	}

	bigtime_t run( OSD& cOSD, bigtime_t nFrom, bigtime_t nTo )
	{
		for( bigtime_t t = nFrom; t <= nTo; t += 16 * MS )
			cOSD.Advance( t );
		cOSD.Advance( nTo );
		return nTo;
	}

	struct Dismissal
	{
		int nId;
		ToastStack::DismissReason eReason;
	};
}

TEST( ToastStackTest, PlaceStacksFromEachCorner )
{
	const Rect cScreen( 0, 0, 999, 799 );
	std::vector<Point> cSizes = { Point( 300, 80 ), Point( 300, 100 ) };	// Oldest first

	std::vector<Rect> c = ToastStack::Place( cScreen, ToastStack::TOP_RIGHT, cSizes, 10, 5 );
	// The newest at the corner, the older one under it
	EXPECT_EQ( Rect( 690, 10, 989, 109 ), c[1] );
	EXPECT_EQ( Rect( 690, 115, 989, 194 ), c[0] );

	c = ToastStack::Place( cScreen, ToastStack::TOP_LEFT, cSizes, 10, 5 );
	EXPECT_EQ( Rect( 10, 10, 309, 109 ), c[1] );
	EXPECT_EQ( Rect( 10, 115, 309, 194 ), c[0] );

	c = ToastStack::Place( cScreen, ToastStack::BOTTOM_RIGHT, cSizes, 10, 5 );
	EXPECT_EQ( Rect( 690, 690, 989, 789 ), c[1] );
	EXPECT_EQ( Rect( 690, 605, 989, 684 ), c[0] );

	c = ToastStack::Place( cScreen, ToastStack::BOTTOM_LEFT, cSizes, 10, 5 );
	EXPECT_EQ( Rect( 10, 690, 309, 789 ), c[1] );
	EXPECT_EQ( Rect( 10, 605, 309, 684 ), c[0] );
}

TEST( ToastStackTest, ShowSlidesInAndSettlesInTheCorner )
{
	ToastStack cStack( false );
	cStack.SetScreen( Rect( 0, 0, 1023, 767 ) );
	const int nId = cStack.Show( toast( "One" ) );
	EXPECT_GT( nId, 0 );
	EXPECT_TRUE( cStack.IsShown( nId ) );
	cStack.Advance( 0 );
	EXPECT_FLOAT_EQ( 0.0f, cStack.GetOpacity( nId ) );
	const Rect cStart = cStack.GetFrame( nId );
	run( cStack, 0, ToastStack::ANIMATION_TIME + 20 * MS );
	EXPECT_FLOAT_EQ( 1.0f, cStack.GetOpacity( nId ) );
	const Rect cEnd = cStack.GetFrame( nId );
	// Slid in from the right, to the margin
	EXPECT_GT( cStart.left, cEnd.left );
	EXPECT_FLOAT_EQ( 1023 - ToastStack::MARGIN, cEnd.right );
	EXPECT_FLOAT_EQ( ToastStack::MARGIN, cEnd.top );
	EXPECT_FLOAT_EQ( ToastView::WIDTH - 1, cEnd.Width() );
}

TEST( ToastStackTest, NewestGoesNearestTheCornerAndOthersMoveDown )
{
	ToastStack cStack( false );
	cStack.SetScreen( Rect( 0, 0, 1023, 767 ) );
	const int a = cStack.Show( toast( "A" ) );
	bigtime_t t = run( cStack, 0, 300 * MS );
	const Rect cA = cStack.GetFrame( a );
	const int b = cStack.Show( toast( "B" ) );
	t = run( cStack, t, t + 600 * MS );
	EXPECT_FLOAT_EQ( ToastStack::MARGIN, cStack.GetFrame( b ).top );
	EXPECT_FLOAT_EQ( cStack.GetFrame( b ).bottom + 1 + ToastStack::SPACING, cStack.GetFrame( a ).top );
	EXPECT_GT( cStack.GetFrame( a ).top, cA.top );
}

TEST( ToastStackTest, QueueBeyondMaxVisible )
{
	ToastStack cStack( false );
	cStack.SetMaxVisible( 2 );
	std::vector<Dismissal> cGone;
	cStack.on_dismissed( [&]( int nId, ToastStack::DismissReason e ) { cGone.push_back( { nId, e } ); } );
	const int a = cStack.Show( toast( "A", 0 ) );
	const int b = cStack.Show( toast( "B", 0 ) );
	const int c = cStack.Show( toast( "C", 0 ) );
	const int d = cStack.Show( toast( "D", 0 ) );
	EXPECT_EQ( 2, cStack.GetShownCount() );
	EXPECT_EQ( 2, cStack.GetQueuedCount() );
	EXPECT_TRUE( cStack.IsShown( a ) );
	EXPECT_TRUE( cStack.IsShown( b ) );
	EXPECT_TRUE( cStack.IsQueued( c ) );
	EXPECT_TRUE( cStack.IsQueued( d ) );
	EXPECT_FALSE( cStack.GetFrame( c ).IsValid() );

	// One goes: the oldest queued one comes up at once
	EXPECT_TRUE( cStack.Dismiss( a ) );
	EXPECT_FALSE( cStack.IsShown( a ) );
	EXPECT_TRUE( cStack.IsShown( c ) );
	EXPECT_TRUE( cStack.IsQueued( d ) );
	ASSERT_EQ( 1u, cGone.size() );
	EXPECT_EQ( a, cGone[0].nId );
	EXPECT_EQ( ToastStack::PROGRAM, cGone[0].eReason );

	// A queued toast dismissed never shows
	EXPECT_TRUE( cStack.Dismiss( d ) );
	EXPECT_FALSE( cStack.IsQueued( d ) );
	EXPECT_EQ( 0, cStack.GetQueuedCount() );
	EXPECT_FALSE( cStack.Dismiss( d ) );

	// More room lets the queue up
	const int e = cStack.Show( toast( "E", 0 ) );
	EXPECT_TRUE( cStack.IsQueued( e ) );
	cStack.SetMaxVisible( 3 );
	EXPECT_TRUE( cStack.IsShown( e ) );

	cStack.DismissAll();
	EXPECT_EQ( 0, cStack.GetShownCount() );
	EXPECT_EQ( 5u, cGone.size() );
}

TEST( ToastStackTest, TimeoutDismissesAndHoverPauses )
{
	ToastStack cStack( false );
	std::vector<Dismissal> cGone;
	cStack.on_dismissed( [&]( int nId, ToastStack::DismissReason e ) { cGone.push_back( { nId, e } ); } );
	const int nId = cStack.Show( toast( "Timed", 1000 ) );
	// Coming in, then 1 s up
	bigtime_t t = run( cStack, 0, ToastStack::ANIMATION_TIME + 16 * MS );
	t = run( cStack, t, t + 600 * MS );
	EXPECT_TRUE( cStack.IsShown( nId ) );

	// The pointer on it stops the time
	cStack.PointerOver( nId, true );
	t = run( cStack, t, t + 5000 * MS );
	EXPECT_TRUE( cStack.IsShown( nId ) );
	EXPECT_TRUE( cGone.empty() );
	cStack.PointerOver( nId, false );

	// The rest of its second
	t = run( cStack, t, t + 300 * MS );
	EXPECT_TRUE( cStack.IsShown( nId ) );
	t = run( cStack, t, t + 200 * MS );
	EXPECT_FALSE( cStack.IsShown( nId ) );
	ASSERT_EQ( 1u, cGone.size() );
	EXPECT_EQ( ToastStack::TIMEOUT, cGone[0].eReason );

	// It fades out, then it is gone
	EXPECT_GT( cStack.GetOpacity( nId ), 0.0f );
	t = run( cStack, t, t + ToastStack::ANIMATION_TIME + 20 * MS );
	EXPECT_FALSE( cStack.GetFrame( nId ).IsValid() );
}

TEST( ToastStackTest, StickyStaysAndUpdateRestartsTheTime )
{
	ToastStack cStack( false );
	const int nSticky = cStack.Show( toast( "Sticky", 0 ) );
	const int nTimed = cStack.Show( toast( "Timed", 1000 ) );
	bigtime_t t = run( cStack, 0, ToastStack::ANIMATION_TIME + 800 * MS );
	EXPECT_TRUE( cStack.Update( nTimed, toast( "Timed again", 1000 ) ) );
	t = run( cStack, t, t + 800 * MS );
	EXPECT_TRUE( cStack.IsShown( nTimed ) );
	t = run( cStack, t, t + 300 * MS );
	EXPECT_FALSE( cStack.IsShown( nTimed ) );
	t = run( cStack, t, t + 60000 * MS );
	EXPECT_TRUE( cStack.IsShown( nSticky ) );
	EXPECT_FALSE( cStack.Update( 999, toast( "None" ) ) );
}

TEST( ToastStackTest, HandlersAndReasons )
{
	ToastStack cStack( false );
	std::vector<Dismissal> cGone;
	std::vector<std::pair<int, int>> cActions;
	std::vector<int> cClicks;
	cStack.on_dismissed( [&]( int nId, ToastStack::DismissReason e ) { cGone.push_back( { nId, e } ); } );
	cStack.on_action( [&]( int nId, int nAction ) { cActions.push_back( std::make_pair( nId, nAction ) ); } );
	const HandlerId nClick = cStack.on_clicked( [&]( int nId ) { cClicks.push_back( nId ); } );

	ToastInfo s = toast( "Actions" );
	s.cActions = { "Open", "Later", "Ignored" };	// At most two
	const int a = cStack.Show( s );
	cStack.ActionClicked( a, 2 );		// No third button: nothing
	EXPECT_TRUE( cStack.IsShown( a ) );
	cStack.ActionClicked( a, 1 );
	ASSERT_EQ( 1u, cActions.size() );
	EXPECT_EQ( std::make_pair( a, 1 ), cActions[0] );
	EXPECT_FALSE( cStack.IsShown( a ) );
	ASSERT_EQ( 1u, cGone.size() );
	EXPECT_EQ( ToastStack::USER, cGone[0].eReason );

	const int b = cStack.Show( toast( "Click" ) );
	cStack.Clicked( b );
	EXPECT_EQ( std::vector<int>{ b }, cClicks );
	EXPECT_EQ( ToastStack::USER, cGone.back().eReason );

	const int c = cStack.Show( toast( "Close" ) );
	cStack.CloseClicked( c );
	EXPECT_EQ( c, cGone.back().nId );
	EXPECT_EQ( ToastStack::USER, cGone.back().eReason );

	// A short drag goes back; a long one dismisses
	const int d = cStack.Show( toast( "Drag" ) );
	bigtime_t t = run( cStack, 0, 400 * MS );
	const Rect cHome = cStack.GetFrame( d );
	cStack.Dragged( d, 30.0f, false );
	EXPECT_FLOAT_EQ( cHome.left + 30.0f, cStack.GetFrame( d ).left );
	cStack.Dragged( d, 30.0f, true );
	EXPECT_TRUE( cStack.IsShown( d ) );
	EXPECT_FLOAT_EQ( cHome.left, cStack.GetFrame( d ).left );
	cStack.Dragged( d, 120.0f, false );
	cStack.Dragged( d, 120.0f, true );
	EXPECT_FALSE( cStack.IsShown( d ) );
	EXPECT_EQ( ToastStack::USER, cGone.back().eReason );
	t = run( cStack, t, t + 100 * MS );
	EXPECT_GT( cStack.GetFrame( d ).left, cHome.left + 120.0f );	// On out, the way it went

	// Removed handlers don't run
	EXPECT_TRUE( cStack.remove_handler( nClick ) );
	const int e = cStack.Show( toast( "No handler" ) );
	cStack.Clicked( e );
	EXPECT_EQ( 1u, cClicks.size() );
	EXPECT_EQ( 5u, cGone.size() );
}

TEST( ToastStackTest, HeightFollowsTheContent )
{
	ToastInfo s;
	s.cTitle = "Title";
	const float vTitle = ToastView::GetHeightFor( s );
	s.cBody = "One line";
	const float vOneLine = ToastView::GetHeightFor( s );
	s.cBody = "A body long enough to wrap over many lines in a toast that is only three hundred and sixty "
		  "points wide, so it must stop after the third line with an ellipsis, and not grow any taller "
		  "however much more text there is in it, which there is, a lot more, more than fits";
	const float vLong = ToastView::GetHeightFor( s );
	s.cBody += s.cBody;
	EXPECT_FLOAT_EQ( vLong, ToastView::GetHeightFor( s ) );
	EXPECT_GE( vOneLine, vTitle );
	EXPECT_GT( vLong, vOneLine );
	s.vProgress = 0.5f;
	const float vProgress = ToastView::GetHeightFor( s );
	EXPECT_GT( vProgress, vLong );
	s.cActions = { "OK" };
	EXPECT_GT( ToastView::GetHeightFor( s ), vProgress );
}

TEST( OSDTest, SameKindUpdatesAnotherReplaces )
{
	OSD cOSD( false );
	OSDInfo s;
	s.cKind = "volume";
	s.vLevel = 0.5f;
	const int a = cOSD.Show( s );
	EXPECT_TRUE( cOSD.IsShown() );
	bigtime_t t = run( cOSD, 0, 500 * MS );
	EXPECT_FLOAT_EQ( 1.0f, cOSD.GetOpacity() );
	s.vLevel = 0.6f;
	EXPECT_EQ( a, cOSD.Show( s ) );
	EXPECT_FLOAT_EQ( 0.6f, cOSD.GetCurrentInfo().vLevel );
	EXPECT_FLOAT_EQ( 1.0f, cOSD.GetOpacity() );	// In place, no new fade

	OSDInfo b;
	b.cKind = "brightness";
	b.vLevel = 0.3f;
	const int nB = cOSD.Show( b );
	EXPECT_NE( a, nB );
	EXPECT_EQ( nB, cOSD.GetCurrentId() );
	EXPECT_EQ( String( "brightness" ), cOSD.GetCurrentInfo().cKind );

	// No kind: every show is new
	OSDInfo n;
	n.cText = "Caps Lock on";
	const int n1 = cOSD.Show( n );
	const int n2 = cOSD.Show( n );
	EXPECT_NE( n1, n2 );
	(void)t;
}

TEST( OSDTest, TimeoutFadesAndShowingAgainRestartsIt )
{
	OSD cOSD( false );
	EXPECT_EQ( 1500, cOSD.GetDefaultTimeout() );
	OSDInfo s;
	s.cKind = "volume";
	s.vLevel = 0.2f;
	cOSD.Show( s );
	bigtime_t t = run( cOSD, 0, OSD::FADE_IN_TIME + 1000 * MS );
	EXPECT_TRUE( cOSD.IsShown() );
	cOSD.Show( s );		// The time starts again
	t = run( cOSD, t, t + 1300 * MS );
	EXPECT_TRUE( cOSD.IsShown() );
	t = run( cOSD, t, t + 300 * MS );
	EXPECT_FALSE( cOSD.IsShown() );
	EXPECT_GT( cOSD.GetOpacity(), 0.0f );	// Fading
	// Shown while fading: back in, the same id
	const int nId = cOSD.GetCurrentId();
	EXPECT_EQ( nId, cOSD.Show( s ) );
	EXPECT_TRUE( cOSD.IsShown() );
	t = run( cOSD, t, t + OSD::FADE_IN_TIME + 1600 * MS + OSD::FADE_OUT_TIME + 20 * MS );
	EXPECT_EQ( 0, cOSD.GetCurrentId() );
	EXPECT_FLOAT_EQ( 0.0f, cOSD.GetOpacity() );
	EXPECT_FALSE( cOSD.GetFrame().IsValid() );

	// Its own timeout
	s.nTimeout = 200;
	cOSD.Show( s );
	t = run( cOSD, t, t + OSD::FADE_IN_TIME + 250 * MS );
	EXPECT_FALSE( cOSD.IsShown() );

	cOSD.Show( s );
	cOSD.Hide();
	EXPECT_FALSE( cOSD.IsShown() );
}

TEST( OSDTest, ClampsAndPlaces )
{
	OSD cOSD( false );
	cOSD.SetScreen( Rect( 0, 0, 999, 599 ) );
	OSDInfo s;
	s.vLevel = 1.7f;
	s.nSegments = 400;
	cOSD.Show( s );
	EXPECT_FLOAT_EQ( 1.0f, cOSD.GetCurrentInfo().vLevel );
	EXPECT_EQ( 50, cOSD.GetCurrentInfo().nSegments );
	s.vLevel = -3.0f;
	s.nSegments = -2;
	cOSD.Show( s );
	EXPECT_FLOAT_EQ( -1.0f, cOSD.GetCurrentInfo().vLevel );
	EXPECT_EQ( 0, cOSD.GetCurrentInfo().nSegments );

	// Centred, in the lower third
	s.vLevel = 0.5f;
	cOSD.Show( s );
	Rect r = cOSD.GetFrame();
	EXPECT_NEAR( 500.0f, ( r.left + r.right + 1.0f ) / 2.0f, 1.0f );
	EXPECT_NEAR( 480.0f, ( r.top + r.bottom + 1.0f ) / 2.0f, 1.0f );
	EXPECT_FLOAT_EQ( OSDView::WIDTH - 1, r.Width() );

	// Kept on the screen, and the position clamped to it
	cOSD.SetPosition( Point( 2.0f, 1.0f ) );
	EXPECT_FLOAT_EQ( 1.0f, cOSD.GetPosition().x );
	r = cOSD.GetFrame();
	EXPECT_FLOAT_EQ( 999.0f, r.right );
	EXPECT_FLOAT_EQ( 599.0f, r.bottom );
}
