/*  ChartView, GaugeView, RingGauge and TimelineView: the numbers behind
 *  them (nice ticks, value to angle, the rolling window, time to x with
 *  zoom) and the selection drag.  No window: views still need the app
 *  server for their fonts, so these run under LibosGuiTests.
 */

#include <gtest/gtest.h>

#include <gui/chartview.h>
#include <gui/gaugeview.h>
#include <gui/timelineview.h>
#include <graphics/gfont.h>

#include <vector>

using namespace os;

// The charts pass fonts by value: a copy has a description of its own (the
// implicit copy shared one, and the second to go freed it again)
TEST( ChartMaths, FontCopiesAreDeep )
{
	graphics::GFont cFont;
	cFont.SetWeight( graphics::FONT_WEIGHT_SEMIBOLD );
	{
		graphics::GFont cCopy( cFont );
		EXPECT_EQ( cFont.GetSize(), cCopy.GetSize() );
		cCopy.SetWeight( graphics::FONT_WEIGHT_NORMAL );
	}
	graphics::GFont cAgain = cFont;		// Copy-initialised: the same constructor
	EXPECT_EQ( cFont.GetSize(), cAgain.GetSize() );
	EXPECT_TRUE( cFont.GetSize() > 0 );
}

static void expect_ticks( const std::vector<double>& cGot, const std::vector<double>& cWant )
{
	ASSERT_EQ( cWant.size(), cGot.size() );
	for( size_t i = 0; i < cWant.size(); ++i )
		EXPECT_NEAR( cWant[i], cGot[i], 1e-9 ) << "tick " << i;
}

TEST( ChartMaths, NiceNumbers )
{
	EXPECT_DOUBLE_EQ( 1.0, ChartView::NiceNumber( 1.4, true ) );
	EXPECT_DOUBLE_EQ( 2.0, ChartView::NiceNumber( 2.9, true ) );
	EXPECT_DOUBLE_EQ( 5.0, ChartView::NiceNumber( 6.9, true ) );
	EXPECT_DOUBLE_EQ( 10.0, ChartView::NiceNumber( 7.1, true ) );
	EXPECT_DOUBLE_EQ( 2.0, ChartView::NiceNumber( 1.01, false ) );
	EXPECT_DOUBLE_EQ( 5.0, ChartView::NiceNumber( 5.0, false ) );
	EXPECT_DOUBLE_EQ( 0.02, ChartView::NiceNumber( 0.025, true ) );
	EXPECT_DOUBLE_EQ( 5000.0, ChartView::NiceNumber( 2345.0, false ) );
	EXPECT_DOUBLE_EQ( 0.0, ChartView::NiceNumber( 0.0, true ) );
}

TEST( ChartMaths, NiceTicks )
{
	double vStep = 0.0;
	expect_ticks( ChartView::NiceTicks( 0, 97, 5, &vStep ), { 0, 20, 40, 60, 80, 100 } );
	EXPECT_DOUBLE_EQ( 20.0, vStep );
	expect_ticks( ChartView::NiceTicks( 0.013, 0.087, 5, &vStep ), { 0, 0.02, 0.04, 0.06, 0.08, 0.1 } );
	EXPECT_NEAR( 0.02, vStep, 1e-12 );
	expect_ticks( ChartView::NiceTicks( -3, 7, 6, &vStep ), { -4, -2, 0, 2, 4, 6, 8 } );
	// Backwards is the same range; one value is one tick
	expect_ticks( ChartView::NiceTicks( 100, 0, 3 ), ChartView::NiceTicks( 0, 100, 3 ) );
	EXPECT_EQ( 1u, ChartView::NiceTicks( 5, 5, 5 ).size() );
	// Round ticks cover the data
	std::vector<double> c = ChartView::NiceTicks( 13.7, 1234.5, 6, &vStep );
	EXPECT_LE( c.front(), 13.7 );
	EXPECT_GE( c.back(), 1234.5 );
	EXPECT_LE( c.size(), 8u );
}

TEST( ChartMaths, FormatValue )
{
	EXPECT_STREQ( "42%", ChartView::FormatValue( 42, 0, "%" ).c_str() );
	EXPECT_STREQ( "0.25 s", ChartView::FormatValue( 0.25, 2, " s" ).c_str() );
	EXPECT_STREQ( "1.5", ChartView::FormatValue( 1.5, -1, "" ).c_str() );
}

TEST( ChartView, RollingWindowKeepsTheNewest )
{
	ChartView cChart( Rect( 0, 0, 299, 199 ), "chart" );
	const int a = cChart.AddSeries( "a" );
	const int b = cChart.AddSeries( "b", true );
	EXPECT_EQ( 2, cChart.GetSeriesCount() );
	cChart.SetCapacity( 3 );
	for( int i = 1; i <= 5; ++i )
		cChart.AddSample( a, i );
	EXPECT_EQ( ( std::vector<double>{ 3, 4, 5 } ), cChart.GetData( a ) );
	ChartView::Stats s = cChart.GetStats( a );
	EXPECT_DOUBLE_EQ( 5, s.vCurrent );
	EXPECT_DOUBLE_EQ( 3, s.vMin );
	EXPECT_DOUBLE_EQ( 4, s.vAverage );
	EXPECT_DOUBLE_EQ( 5, s.vMax );
	EXPECT_EQ( 3, s.nCount );
	// Every series at once
	cChart.AddSamples( { 6, 60 } );
	EXPECT_EQ( ( std::vector<double>{ 4, 5, 6 } ), cChart.GetData( a ) );
	EXPECT_EQ( ( std::vector<double>{ 60 } ), cChart.GetData( b ) );
	// A smaller window drops the oldest
	cChart.SetCapacity( 2 );
	EXPECT_EQ( ( std::vector<double>{ 5, 6 } ), cChart.GetData( a ) );
	cChart.Clear();
	EXPECT_TRUE( cChart.GetData( a ).empty() );
	EXPECT_EQ( 0, cChart.GetStats( a ).nCount );
	// Out of range series: nothing happens
	cChart.AddSample( 7, 1 );
	EXPECT_TRUE( cChart.GetData( 7 ).empty() );
}

TEST( ChartView, NewestSampleIsAtTheRight )
{
	ChartView cChart( Rect( 0, 0, 399, 199 ), "chart" );
	const int a = cChart.AddSeries( "a" );
	cChart.SetCapacity( 10 );
	cChart.SetRange( 0, 100 );
	for( int i = 0; i < 4; ++i )
		cChart.AddSample( a, i * 10 );
	const Rect cPlot = cChart.GetPlotRect();
	ASSERT_TRUE( cPlot.IsValid() );
	// The last of 4 at the right edge, at its value's height
	Point p = cChart.ValueToPoint( 3, 4, 30 );
	EXPECT_FLOAT_EQ( cPlot.right, p.x );
	EXPECT_NEAR( cPlot.bottom - 0.3f * cPlot.Height(), p.y, 0.01f );
	EXPECT_FLOAT_EQ( cPlot.bottom, cChart.ValueToPoint( 0, 4, 0 ).y );
	EXPECT_FLOAT_EQ( cPlot.top, cChart.ValueToPoint( 0, 4, 100 ).y );
	// And the x back to the sample
	EXPECT_EQ( 3, cChart.IndexAt( cPlot.right ) );
	EXPECT_EQ( 2, cChart.IndexAt( cChart.ValueToPoint( 2, 4, 0 ).x + 1.0f ) );
	EXPECT_EQ( -1, cChart.IndexAt( cPlot.left ) );		// Room for samples not there yet
	EXPECT_EQ( -1, cChart.IndexAt( cPlot.right + 50.0f ) );
}

TEST( ChartView, HoverStaysUnderThePointer )
{
	ChartView cChart( Rect( 0, 0, 399, 199 ), "chart" );
	const int a = cChart.AddSeries( "a" );
	cChart.SetCapacity( 10 );
	cChart.SetRange( 0, 100 );
	for( int i = 0; i < 4; ++i )
		cChart.AddSample( a, i * 10 );
	// On the newest sample, at the right edge
	const Rect cPlot = cChart.GetPlotRect();
	cChart.MouseMove( Point( cPlot.right, cPlot.top + 10.0f ), MOUSE_INSIDE, 0, NULL );
	EXPECT_EQ( 3, cChart.GetHoverIndex() );
	// A new sample moves the data left: the hover is on the new one, still
	// under the pointer, and not on the one that moved away
	cChart.AddSample( a, 40 );
	EXPECT_EQ( 4, cChart.GetHoverIndex() );
	cChart.MouseMove( Point( cPlot.right, cPlot.top + 10.0f ), MOUSE_EXITED, 0, NULL );
	EXPECT_EQ( -1, cChart.GetHoverIndex() );
}

TEST( ChartView, AutoRangeIsNice )
{
	ChartView cChart( Rect( 0, 0, 299, 199 ), "chart" );
	const int a = cChart.AddSeries( "a" );
	cChart.SetData( a, { 12, 47, 33, 81 } );
	double vMin, vMax;
	cChart.GetDisplayRange( &vMin, &vMax );
	EXPECT_DOUBLE_EQ( 0, vMin );		// Mostly above zero: from zero
	EXPECT_DOUBLE_EQ( 100, vMax );
	cChart.SetRange( 0, 50 );
	cChart.GetDisplayRange( &vMin, &vMax );
	EXPECT_DOUBLE_EQ( 50, vMax );
	cChart.SetAutoRange();
	cChart.GetDisplayRange( &vMin, &vMax );
	EXPECT_DOUBLE_EQ( 100, vMax );
	// Stacked: the top of the stack sets the range
	const int b = cChart.AddSeries( "b" );
	cChart.SetData( b, { 50, 50, 50, 50 } );
	cChart.SetStacked( true );
	cChart.GetDisplayRange( &vMin, &vMax );
	EXPECT_GE( vMax, 131.0 );
}

TEST( GaugeMaths, ValueToAngle )
{
	EXPECT_FLOAT_EQ( 0.0f, GaugeView::MapValueToAngle( 50, 0, 100, -135, 135 ) );
	EXPECT_FLOAT_EQ( -135.0f, GaugeView::MapValueToAngle( 0, 0, 100, -135, 135 ) );
	EXPECT_FLOAT_EQ( 135.0f, GaugeView::MapValueToAngle( 100, 0, 100, -135, 135 ) );
	EXPECT_FLOAT_EQ( 67.5f, GaugeView::MapValueToAngle( 75, 0, 100, -135, 135 ) );
	// Clamped at the ends
	EXPECT_FLOAT_EQ( -135.0f, GaugeView::MapValueToAngle( -20, 0, 100, -135, 135 ) );
	EXPECT_FLOAT_EQ( 135.0f, GaugeView::MapValueToAngle( 1e9, 0, 100, -135, 135 ) );
	// Any range, any direction
	EXPECT_FLOAT_EQ( 90.0f, GaugeView::MapValueToAngle( 3000, 1000, 5000, 0, 180 ) );
	EXPECT_FLOAT_EQ( 45.0f, GaugeView::MapValueToAngle( 0.25, 0, 1, 90, -90 ) );
	EXPECT_FLOAT_EQ( 10.0f, GaugeView::MapValueToAngle( 5, 5, 5, 10, 20 ) );	// No range
}

TEST( GaugeView, ValuesWithoutAWindowJump )
{
	GaugeView cGauge( Rect( 0, 0, 159, 159 ), "gauge" );
	cGauge.SetRange( 0, 200 );
	cGauge.SetValue( 150 );
	EXPECT_DOUBLE_EQ( 150, cGauge.GetValue() );
	EXPECT_DOUBLE_EQ( 150, cGauge.GetShownValue() );
	EXPECT_FLOAT_EQ( 67.5f, cGauge.ValueToAngle( 150 ) );
	cGauge.SetAngles( -90, 90 );
	EXPECT_FLOAT_EQ( 45.0f, cGauge.ValueToAngle( 150 ) );
	// A backwards range is turned round
	cGauge.SetRange( 10, 0 );
	EXPECT_DOUBLE_EQ( 0, cGauge.GetMin() );
	EXPECT_DOUBLE_EQ( 10, cGauge.GetMax() );
}

TEST( RingGauge, SweepAndLevels )
{
	RingGauge cRing( Rect( 0, 0, 119, 119 ), "ring" );
	EXPECT_FLOAT_EQ( 180.0f, cRing.ValueToAngle( 50 ) );	// Full ring from 12 o'clock
	cRing.SetAngles( -135, 270 );
	EXPECT_FLOAT_EQ( 0.0f, cRing.ValueToAngle( 50 ) );
	EXPECT_FLOAT_EQ( 135.0f, cRing.ValueToAngle( 500 ) );
	cRing.SetAngles( 0, 720 );			// No more than one turn
	EXPECT_FLOAT_EQ( 360.0f, cRing.ValueToAngle( 100 ) );

	cRing.SetValue( 40 );
	EXPECT_EQ( 0, cRing.GetLevel() );		// No thresholds
	cRing.SetThresholds( 60, 85 );
	EXPECT_EQ( 0, cRing.GetLevel() );
	cRing.SetValue( 60 );
	EXPECT_EQ( 1, cRing.GetLevel() );
	cRing.SetValue( 90 );
	EXPECT_EQ( 2, cRing.GetLevel() );
	cRing.ClearThresholds();
	EXPECT_EQ( 0, cRing.GetLevel() );
}

TEST( TimelineMaths, TimeToX )
{
	EXPECT_FLOAT_EQ( 100.0f, TimelineView::MapTimeToX( 0, 0, 10, 100, 599 ) );
	EXPECT_FLOAT_EQ( 350.0f, TimelineView::MapTimeToX( 5, 0, 10, 100, 599 ) );
	EXPECT_FLOAT_EQ( 600.0f, TimelineView::MapTimeToX( 10, 0, 10, 100, 599 ) );
	EXPECT_DOUBLE_EQ( 5.0, TimelineView::MapXToTime( 350, 0, 10, 100, 599 ) );
	EXPECT_DOUBLE_EQ( 2.5, TimelineView::MapXToTime( 100, 2.5, 7.5, 100, 599 ) );
}

TEST( TimelineMaths, FormatTime )
{
	EXPECT_STREQ( "250 ms", TimelineView::FormatTime( 0.25, 0.05 ).c_str() );
	EXPECT_STREQ( "1.5 s", TimelineView::FormatTime( 1.5, 0.5 ).c_str() );
	EXPECT_STREQ( "3 s", TimelineView::FormatTime( 3, 1 ).c_str() );
	EXPECT_STREQ( "40 µs", TimelineView::FormatTime( 40e-6, 10e-6 ).c_str() );
	EXPECT_STREQ( "12.5 ms", TimelineView::FormatTime( 0.0125, 0.0005 ).c_str() );
}

TEST( TimelineView, ZoomKeepsTheAnchor )
{
	TimelineView cTime( Rect( 0, 0, 599, 199 ), "time" );
	cTime.SetLabelWidth( 100 );
	cTime.SetDuration( 10 );
	EXPECT_FLOAT_EQ( 100.0f, cTime.TimeToX( 0 ) );
	EXPECT_FLOAT_EQ( 350.0f, cTime.TimeToX( 5 ) );

	// Twice as close about 5 s: 5 s stays put, the ends move out
	cTime.Zoom( 2, 5 );
	double vStart, vEnd;
	cTime.GetVisibleRange( &vStart, &vEnd );
	EXPECT_DOUBLE_EQ( 2.5, vStart );
	EXPECT_DOUBLE_EQ( 7.5, vEnd );
	EXPECT_FLOAT_EQ( 350.0f, cTime.TimeToX( 5 ) );
	EXPECT_FLOAT_EQ( 100.0f, cTime.TimeToX( 2.5 ) );
	EXPECT_NEAR( 6.0, cTime.XToTime( cTime.TimeToX( 6.0 ) ), 1e-6 );

	// About 3 s, off centre: 3 s stays put
	const float x3 = cTime.TimeToX( 3 );
	cTime.Zoom( 4, 3 );
	EXPECT_NEAR( x3, cTime.TimeToX( 3 ), 0.01f );

	// Panning stops at the ends, keeping the span
	cTime.Pan( -100 );
	cTime.GetVisibleRange( &vStart, &vEnd );
	EXPECT_DOUBLE_EQ( 0.0, vStart );
	EXPECT_NEAR( 1.25, vEnd, 1e-9 );
	cTime.Pan( 100 );
	cTime.GetVisibleRange( &vStart, &vEnd );
	EXPECT_DOUBLE_EQ( 10.0, vEnd );

	// No closer than 2000 times, no further than all of it
	cTime.Zoom( 1e9, 5 );
	cTime.GetVisibleRange( &vStart, &vEnd );
	EXPECT_NEAR( 10.0 / 2000.0, vEnd - vStart, 1e-9 );
	cTime.Zoom( 1e-9, 5 );
	cTime.GetVisibleRange( &vStart, &vEnd );
	EXPECT_DOUBLE_EQ( 0.0, vStart );
	EXPECT_DOUBLE_EQ( 10.0, vEnd );
}

TEST( TimelineView, DragSelectsARange )
{
	TimelineView cTime( Rect( 0, 0, 599, 199 ), "time" );
	cTime.SetLabelWidth( 100 );
	cTime.SetDuration( 10 );
	cTime.SetTrackHeight( 30 );
	const int a = cTime.AddTrack( "a" );
	cTime.AddTrack( "b" );
	cTime.SetTrackData( a, { 1, 2, 3 } );
	EXPECT_EQ( 2, cTime.GetTrackCount() );
	const Rect cArea = cTime.GetTrackArea();
	EXPECT_EQ( 0, cTime.TrackAt( cArea.top + 1 ) );
	EXPECT_EQ( 1, cTime.TrackAt( cArea.top + 31 ) );
	EXPECT_EQ( -1, cTime.TrackAt( cArea.top + 61 ) );
	EXPECT_EQ( -1, cTime.TrackAt( cArea.top - 1 ) );

	int nCalls = 0;
	double vGotStart = -1, vGotEnd = -1;
	cTime.on_range_selected( [&]( double s, double e ) {
		++nCalls;
		vGotStart = s;
		vGotEnd = e;
	} );
	// From 6 s back to 2 s
	const float y = cArea.top + 10;
	cTime.MouseDown( Point( cTime.TimeToX( 6 ), y ), 1 );
	cTime.MouseMove( Point( cTime.TimeToX( 4 ), y ), MOUSE_INSIDE, 1, NULL );
	cTime.MouseMove( Point( cTime.TimeToX( 2 ), y ), MOUSE_INSIDE, 1, NULL );
	EXPECT_EQ( 0, nCalls );				// Only when the button comes up
	cTime.MouseUp( Point( cTime.TimeToX( 2 ), y ), 1, NULL );
	EXPECT_EQ( 1, nCalls );
	EXPECT_NEAR( 2.0, vGotStart, 1e-6 );
	EXPECT_NEAR( 6.0, vGotEnd, 1e-6 );
	double vStart, vEnd;
	ASSERT_TRUE( cTime.GetSelection( &vStart, &vEnd ) );
	EXPECT_NEAR( 2.0, vStart, 1e-6 );

	// A click without a drag clears it, and tells nobody
	cTime.MouseDown( Point( cTime.TimeToX( 5 ), y ), 1 );
	cTime.MouseUp( Point( cTime.TimeToX( 5 ), y ), 1, NULL );
	EXPECT_FALSE( cTime.GetSelection( NULL, NULL ) );
	EXPECT_EQ( 1, nCalls );

	// A drag on the ruler pans instead (when zoomed in)
	cTime.Zoom( 2, 5 );
	double vBefore, vDummy;
	cTime.GetVisibleRange( &vBefore, &vDummy );
	cTime.MouseDown( Point( 350, 5 ), 1 );
	cTime.MouseMove( Point( 300, 5 ), MOUSE_INSIDE, 1, NULL );
	cTime.MouseUp( Point( 300, 5 ), 1, NULL );
	cTime.GetVisibleRange( &vStart, &vEnd );
	EXPECT_NEAR( vBefore + 0.5, vStart, 1e-6 );	// 50 px of 500 over 5 s
	EXPECT_FALSE( cTime.GetSelection( NULL, NULL ) );
}
