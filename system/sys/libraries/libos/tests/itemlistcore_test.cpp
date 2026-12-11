/*  ItemList's RowOffsets and ItemSelection on the host, and a benchmark of
 *  the costs the design promises: a 10,000- and 1,000,000-row reset, and
 *  finding the rows on screen.
 */

#include <gtest/gtest.h>

#include "../gui/itemlistcore.h"

#include <chrono>
#include <stdio.h>

using namespace os::itemlist;

static bool every_tenth( int i ) { return i % 10 == 0; }

TEST( RowOffsets, UniformIsArithmetic )
{
	RowOffsets o;
	o.SetHeights( 20, 30 );
	o.Reset( 100, RowOffsets::IsSection() );
	EXPECT_EQ( 0, o.SectionCount() );
	EXPECT_DOUBLE_EQ( 2000, o.Total() );
	EXPECT_DOUBLE_EQ( 200, o.Offset( 10 ) );
	EXPECT_EQ( 10, o.IndexAt( 205 ) );
	EXPECT_EQ( 0, o.IndexAt( -5 ) );
	EXPECT_EQ( 99, o.IndexAt( 1e9 ) );
}

TEST( RowOffsets, Sections )
{
	RowOffsets o;
	o.SetHeights( 20, 30 );
	o.Reset( 100, every_tenth );
	EXPECT_EQ( 10, o.SectionCount() );
	EXPECT_TRUE( o.IsSectionRow( 20 ) );
	EXPECT_DOUBLE_EQ( 30, o.Height( 0 ) );
	EXPECT_DOUBLE_EQ( 20, o.Height( 1 ) );
	EXPECT_DOUBLE_EQ( 90 * 20 + 10 * 30, o.Total() );
	// Row 11: sections 0 and 10 before it
	EXPECT_DOUBLE_EQ( 9 * 20 + 2 * 30, o.Offset( 11 ) );
	for( int i = 0; i < 100; ++i )
	{
		EXPECT_EQ( i, o.IndexAt( o.Offset( i ) ) );
		EXPECT_EQ( i, o.IndexAt( o.Offset( i ) + o.Height( i ) - 0.5 ) );
	}
}

TEST( RowOffsets, InsertAndRemove )
{
	RowOffsets o;
	o.SetHeights( 20, 30 );
	o.Reset( 30, every_tenth );	// sections 0, 10, 20
	o.Inserted( 5, 3, []( int i ) { return i == 6; } );	// a section at 6
	EXPECT_EQ( 33, o.Count() );
	EXPECT_TRUE( o.IsSectionRow( 6 ) );
	EXPECT_TRUE( o.IsSectionRow( 13 ) );
	EXPECT_TRUE( o.IsSectionRow( 23 ) );
	o.Removed( 6, 10 );	// takes sections 6 and 13
	EXPECT_EQ( 23, o.Count() );
	EXPECT_EQ( 2, o.SectionCount() );
	EXPECT_TRUE( o.IsSectionRow( 0 ) );
	EXPECT_TRUE( o.IsSectionRow( 13 ) );
}

TEST( RowOffsets, Empty )
{
	RowOffsets o;
	o.Reset( 0, RowOffsets::IsSection() );
	EXPECT_EQ( -1, o.IndexAt( 10 ) );
	EXPECT_DOUBLE_EQ( 0, o.Total() );
}

TEST( ItemSelection, SingleMode )
{
	ItemSelection s;
	s.Reset( 10 );
	s.Select( 3 );
	s.Toggle( 5 );	// single: same as Select
	EXPECT_FALSE( s.IsSelected( 3 ) );
	EXPECT_TRUE( s.IsSelected( 5 ) );
	s.ExtendTo( 8 );
	EXPECT_EQ( 1, s.SelectedCount() );
	EXPECT_EQ( 8, s.First() );
	s.SelectAll();
	EXPECT_EQ( 1, s.SelectedCount() );
}

TEST( ItemSelection, MultiMode )
{
	ItemSelection s;
	s.SetMulti( true );
	s.Reset( 10 );
	s.Select( 2 );
	s.ExtendTo( 5 );
	EXPECT_EQ( 4, s.SelectedCount() );
	EXPECT_EQ( 5, s.Current() );
	EXPECT_EQ( 2, s.Anchor() );
	s.ExtendTo( 0 );	// from the same anchor
	std::vector<int> c;
	s.GetSelected( &c );
	EXPECT_EQ( std::vector<int>( { 0, 1, 2 } ), c );
	s.Toggle( 7 );
	EXPECT_EQ( 4, s.SelectedCount() );
	s.Toggle( 7 );
	EXPECT_EQ( 3, s.SelectedCount() );
	s.SelectAll();
	EXPECT_EQ( 10, s.SelectedCount() );
	s.SetMulti( false );
	EXPECT_EQ( 1, s.SelectedCount() );
}

TEST( ItemSelection, FollowsInsertsAndRemoves )
{
	ItemSelection s;
	s.SetMulti( true );
	s.Reset( 10 );
	s.Select( 4 );
	s.Toggle( 6 );
	s.Inserted( 0, 2 );
	EXPECT_TRUE( s.IsSelected( 6 ) );
	EXPECT_TRUE( s.IsSelected( 8 ) );
	EXPECT_EQ( 8, s.Current() );
	s.Removed( 7, 2 );	// takes row 8 (the current one)
	EXPECT_EQ( 1, s.SelectedCount() );
	EXPECT_TRUE( s.IsSelected( 6 ) );
	EXPECT_EQ( -1, s.Current() );
	EXPECT_EQ( 10, s.Count() );
}

TEST( NextSelectable, SkipsSections )
{
	auto fn = []( int i ) { return i % 10 != 0; };
	EXPECT_EQ( 11, next_selectable( 9, 1, 1, 30, fn ) );
	EXPECT_EQ( 9, next_selectable( 11, -1, 1, 30, fn ) );
	EXPECT_EQ( 1, next_selectable( -1, 1, 1, 30, fn ) );
	EXPECT_EQ( 29, next_selectable( 29, 1, 1, 30, fn ) );	// at the end: stays
	EXPECT_EQ( 29, next_selectable( 20, 1, 100, 30, fn ) );	// a page past the end: the last
}

TEST( ItemListBench, ResetAndFind )
{
	for( int n : { 10000, 1000000 } )
	{
		RowOffsets o;
		ItemSelection s;
		o.SetHeights( 36, 26 );
		auto t0 = std::chrono::steady_clock::now();
		o.Reset( n, []( int i ) { return i % 50 == 0; } );
		s.Reset( n );
		auto t1 = std::chrono::steady_clock::now();
		volatile unsigned nSum = 0;
		for( int k = 0; k < 10000; ++k )
		{
			int nFirst = o.IndexAt( ( double )k * 997.0 );
			nSum = nSum + nFirst + ( unsigned )o.Offset( nFirst );
		}
		auto t2 = std::chrono::steady_clock::now();
		typedef std::chrono::duration<double, std::milli> ms;
		double vReset = ms( t1 - t0 ).count();
		printf( "  %8d rows: reset %.3f ms, 10000 IndexAt+Offset %.3f ms\n", n, vReset, ms( t2 - t1 ).count() );
		if( n == 10000 )
		{
			EXPECT_LT( vReset, 5.0 );
		}
	}
}

// --- GridLayout -----------------------------------------------------------------

namespace
{
	// Section at 0 and 8; 7 items, then 3 items; 3 columns
	//   0: [Section]
	//   1 2 3
	//   4 5 6
	//   7
	//   8: [Section]
	//   9 10 11
	os::itemlist::GridLayout make_grid()
	{
		os::itemlist::RowOffsets cRows;
		cRows.Reset( 12, []( int i ) { return i == 0 || i == 8; } );
		os::itemlist::GridLayout cGrid;
		cGrid.Build( cRows, 3, 100.0, 20.0 );
		return cGrid;
	}
}

TEST( GridLayout, Offsets )
{
	os::itemlist::GridLayout g = make_grid();
	EXPECT_DOUBLE_EQ( 0.0, g.Offset( 0 ) );
	EXPECT_DOUBLE_EQ( 20.0, g.Offset( 1 ) );
	EXPECT_DOUBLE_EQ( 20.0, g.Offset( 3 ) );
	EXPECT_DOUBLE_EQ( 120.0, g.Offset( 4 ) );
	EXPECT_DOUBLE_EQ( 220.0, g.Offset( 7 ) );
	EXPECT_DOUBLE_EQ( 320.0, g.Offset( 8 ) );
	EXPECT_DOUBLE_EQ( 340.0, g.Offset( 9 ) );
	EXPECT_DOUBLE_EQ( 440.0, g.Total() );
	EXPECT_EQ( 2, g.Column( 3 ) );
	EXPECT_EQ( 0, g.Column( 7 ) );
	EXPECT_EQ( 1, g.Column( 10 ) );
	EXPECT_EQ( 6, g.RowEnd( 4 ) );
	EXPECT_EQ( 7, g.RowEnd( 7 ) );
}

TEST( GridLayout, IndexAt )
{
	os::itemlist::GridLayout g = make_grid();
	EXPECT_EQ( 0, g.IndexAt( 5.0 ) );
	EXPECT_EQ( 1, g.IndexAt( 25.0 ) );
	EXPECT_EQ( 4, g.IndexAt( 150.0 ) );
	EXPECT_EQ( 7, g.IndexAt( 300.0 ) );
	EXPECT_EQ( 8, g.IndexAt( 330.0 ) );
	EXPECT_EQ( 9, g.IndexAt( 350.0 ) );
	EXPECT_EQ( 9, g.IndexAt( 10000.0 ) );		// clamped to the last row
	EXPECT_EQ( 5, g.IndexAt( 150.0, 1 ) );
	EXPECT_EQ( -1, g.IndexAt( 250.0, 1 ) );		// past the short row
	EXPECT_EQ( 8, g.IndexAt( 330.0, 2 ) );		// a header is the whole row
	// Every item is found at its own place
	for( int i = 0; i < g.Count(); ++i )
		EXPECT_EQ( i, g.IndexAt( g.Offset( i ) + 1.0, g.Column( i ) ) ) << i;
}

TEST( GridLayout, UpAndDown )
{
	os::itemlist::GridLayout g = make_grid();
	EXPECT_EQ( -1, g.Above( 2 ) );
	EXPECT_EQ( 5, g.Below( 2 ) );
	EXPECT_EQ( 7, g.Below( 5 ) );		// to the shorter last row
	EXPECT_EQ( 7, g.Below( 4 ) );
	EXPECT_EQ( 9, g.Below( 7 ) );		// across the section, same column
	EXPECT_EQ( 7, g.Below( 6 ) );
	EXPECT_EQ( 7, g.Above( 9 ) );
	EXPECT_EQ( 7, g.Above( 11 ) );		// the shorter row's nearest
	EXPECT_EQ( -1, g.Below( 10 ) );
	EXPECT_EQ( 3, g.Above( 6 ) );
}

TEST( GridLayout, OneColumnMatchesRowOffsets )
{
	os::itemlist::RowOffsets cRows;
	cRows.SetHeights( 30.0, 20.0 );
	cRows.Reset( 50, []( int i ) { return i % 7 == 0; } );
	os::itemlist::GridLayout g;
	g.Build( cRows, 1, 30.0, 20.0 );
	for( int i = 0; i < 50; ++i )
		EXPECT_DOUBLE_EQ( cRows.Offset( i ), g.Offset( i ) ) << i;
	EXPECT_DOUBLE_EQ( cRows.Total(), g.Total() );
	for( double y = 0; y < cRows.Total(); y += 7.0 )
		EXPECT_EQ( cRows.IndexAt( y ), g.IndexAt( y ) ) << y;
}

TEST( GridLayout, LargeBuildIsFast )
{
	os::itemlist::RowOffsets cRows;
	cRows.Reset( 1000000, []( int i ) { return i % 1000 == 0; } );
	auto t0 = std::chrono::steady_clock::now();
	os::itemlist::GridLayout g;
	g.Build( cRows, 7, 110.0, 28.0 );
	int nHits = 0;
	for( int k = 0; k < 10000; ++k )
	{
		int i = ( k * 7919 ) % 1000000;
		nHits += g.IndexAt( g.Offset( i ) + 1.0, g.Column( i ) ) == i;
	}
	double vMs = std::chrono::duration<double, std::milli>( std::chrono::steady_clock::now() - t0 ).count();
	printf( "GridLayout: 1,000,000 items, 1,000 sections, 7 columns: build + 10,000 lookups %.2f ms\n", vMs );
	EXPECT_EQ( 10000, nHits );
}
