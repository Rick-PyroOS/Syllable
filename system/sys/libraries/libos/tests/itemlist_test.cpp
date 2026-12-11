/*  os::ItemList and its models, without a window: selection, keyboard
 *  moves that skip section headers, geometry, the model's change
 *  notifications and the lambda events.  ItemList is a View, which needs
 *  an os::Application, so these run under LibosGuiTests.
 */

#include <gtest/gtest.h>

#include <gui/itemlist.h>
#include <gui/itemmodel.h>
#include <gui/folderview.h>

#include <fcntl.h>
#include <stdlib.h>
#include <string>
#include <unistd.h>

#include <sys/time.h>
#include <vector>

using namespace os;

namespace
{
	// Section, row, row, Section, row, row, row
	void fill( VectorItemModel& cModel )
	{
		cModel.AddSection( "First" );
		cModel.AddRow( "a" );
		cModel.AddRow( "b", "sub" );
		cModel.AddSection( "Second" );
		cModel.AddRow( "c" );
		cModel.AddRow( "d" );
		cModel.AddRow( "e" );
	}

	double now_ms()
	{
		struct timeval tv;
		gettimeofday( &tv, NULL );
		return tv.tv_sec * 1000.0 + tv.tv_usec / 1000.0;
	}
}

TEST( ItemListTest, SelectFirstSkipsSections )
{
	VectorItemModel cModel;
	fill( cModel );
	ItemList cList( Rect( 0, 0, 299, 199 ), "list", &cModel );
	EXPECT_EQ( -1, cList.GetSelected() );
	EXPECT_TRUE( cList.SelectFirst() );
	EXPECT_EQ( 1, cList.GetSelected() );
	cList.Select( 0 );	// a section: ignored
	EXPECT_EQ( 1, cList.GetSelected() );
	cList.SetModel( NULL );
}

TEST( ItemListTest, NextAndPreviousSkipSections )
{
	VectorItemModel cModel;
	fill( cModel );
	ItemList cList( Rect( 0, 0, 299, 199 ), "list", &cModel );
	cList.Select( 2 );
	EXPECT_TRUE( cList.SelectNext() );
	EXPECT_EQ( 4, cList.GetSelected() );
	EXPECT_TRUE( cList.SelectPrevious() );
	EXPECT_EQ( 2, cList.GetSelected() );
	cList.Select( 6 );
	EXPECT_FALSE( cList.SelectNext() );
	EXPECT_EQ( 6, cList.GetSelected() );
	cList.SetModel( NULL );
}

TEST( ItemListTest, GeometryMatchesIndexAt )
{
	VectorItemModel cModel;
	fill( cModel );
	ItemList cList( Rect( 0, 0, 299, 199 ), "list", &cModel );
	float vTotal = 0.0f;
	for( int i = 0; i < cModel.GetCount(); ++i )
	{
		Rect r = cList.GetItemRect( i );
		EXPECT_FLOAT_EQ( vTotal, r.top ) << "row " << i;
		EXPECT_EQ( i, cList.IndexAt( Point( 5, r.top ) ) );
		EXPECT_EQ( i, cList.IndexAt( Point( 5, r.bottom ) ) );
		vTotal = r.bottom + 1.0f;
	}
	EXPECT_FLOAT_EQ( vTotal, cList.GetContentHeight() );
	EXPECT_LT( cList.GetItemRect( 0 ).Height(), cList.GetItemRect( 1 ).Height() );	// headers are shorter
	EXPECT_EQ( -1, cList.IndexAt( Point( 5, vTotal + 10.0f ) ) );
	cList.SetModel( NULL );
}

TEST( ItemListTest, ModelInsertAndRemoveKeepTheSelection )
{
	VectorItemModel cModel;
	fill( cModel );
	ItemList cList( Rect( 0, 0, 299, 199 ), "list", &cModel );
	cList.Select( 4 );	// "c"
	cModel.Insert( 1, ItemData() );
	EXPECT_EQ( 5, cList.GetSelected() );
	cModel.Remove( 1, 2 );
	EXPECT_EQ( 3, cList.GetSelected() );
	cModel.Remove( 3 );	// the selected row
	EXPECT_FALSE( cList.IsSelected( 3 ) );
	cList.SetModel( NULL );
}

TEST( ItemListTest, MultiSelect )
{
	VectorItemModel cModel;
	fill( cModel );
	ItemList cList( Rect( 0, 0, 299, 199 ), "list", &cModel );
	cList.SetMultiSelect( true );
	cList.Select( 1 );
	cList.Select( 5, true );	// Shift: 1 to 5, without the section at 3
	std::vector<ItemIndex> cSel;
	cList.GetSelection( &cSel );
	EXPECT_EQ( ( std::vector<ItemIndex>{ 1, 2, 4, 5 } ), cSel );
	cList.SelectAll();
	cList.GetSelection( &cSel );
	EXPECT_EQ( 5u, cSel.size() );
	cList.ClearSelection();
	cList.GetSelection( &cSel );
	EXPECT_TRUE( cSel.empty() );
	cList.SetModel( NULL );
}

TEST( ItemListTest, LambdaEvents )
{
	VectorItemModel cModel;
	fill( cModel );
	ItemList cList( Rect( 0, 0, 299, 199 ), "list", &cModel );
	int nChanged = 0;
	ItemIndex nInvoked = -1;
	HandlerId nId = cList.on_selection_changed( [&]() { ++nChanged; } );
	cList.on_invoke( [&]( ItemIndex n ) { nInvoked = n; } );
	cList.Select( 2 );
	EXPECT_EQ( 1, nChanged );
	cList.Select( 2 );	// no change, no event
	EXPECT_EQ( 1, nChanged );
	cList.InvokeSelected();
	EXPECT_EQ( 2, nInvoked );
	EXPECT_TRUE( cList.remove_handler( nId ) );
	cList.Select( 4 );
	EXPECT_EQ( 1, nChanged );
	EXPECT_FALSE( cList.remove_handler( nId ) );
	cList.SetModel( NULL );
}

TEST( ItemListTest, LambdaModelMillionRows )
{
	const int nCount = 1000000;
	LambdaItemModel cModel( [=]() { return nCount; },
				[]( ItemIndex i, ItemData* p ) { p->cTitle = "row"; },
				[]( ItemIndex i ) { return i % 1000 == 0; } );
	double vStart = now_ms();
	ItemList cList( Rect( 0, 0, 299, 399 ), "list", &cModel );
	double vMade = now_ms() - vStart;
	printf( "ItemList: 1,000,000 rows, 1,000 sections, made in %.2f ms\n", vMade );
	EXPECT_LT( vMade, 1000.0 );
	cList.SelectFirst();
	EXPECT_EQ( 1, cList.GetSelected() );
	cList.Select( nCount - 1 );
	EXPECT_EQ( nCount - 1, cList.GetSelected() );
	// Scrolled to the end: the last row is in view
	Rect r = cList.GetItemRect( nCount - 1 );
	EXPECT_GE( r.top, 0.0f );
	EXPECT_LE( r.bottom, 399.0f );
	EXPECT_EQ( nCount - 1, cList.IndexAt( Point( 5, r.top + 1.0f ) ) );
	cList.SetModel( NULL );
}

// --- Columns --------------------------------------------------------------------

namespace
{
	// Files: name, size; a section between
	void fill_table( VectorItemModel& cModel )
	{
		cModel.AddSection( "Docs" );
		cModel.AddRow( std::vector<String>{ "file10", "10 KB" } );
		cModel.AddRow( std::vector<String>{ "file9", "9 KB" } );
		cModel.AddRow( std::vector<String>{ "File2", "200 KB" } );
		cModel.AddSection( "Pictures" );
		cModel.AddRow( std::vector<String>{ "b.png", "2 KB" } );
		cModel.AddRow( std::vector<String>{ "a.png", "1 KB" } );
	}
}

TEST( ItemListTest, ColumnsGeometry )
{
	VectorItemModel cModel;
	fill_table( cModel );
	ItemList cList( Rect( 0, 0, 399, 299 ), "table", &cModel );
	EXPECT_EQ( 0.0f, cList.GetHeaderHeight() );
	EXPECT_EQ( 0, cList.AddColumn( "Name", 150 ) );
	EXPECT_EQ( 1, cList.AddColumn( "Size", 80, graphics::TEXTLAYOUT_ALIGN_RIGHT ) );
	EXPECT_EQ( 2, cList.GetColumnCount() );
	EXPECT_GT( cList.GetHeaderHeight(), 0.0f );

	// The rows start under the header
	Rect cFirst = cList.GetItemRect( 0 );
	EXPECT_FLOAT_EQ( cList.GetHeaderHeight(), cFirst.top );
	EXPECT_EQ( -1, cList.IndexAt( Point( 5, 1 ) ) );
	EXPECT_EQ( 0, cList.IndexAt( Point( 5, cFirst.top ) ) );

	// The last column takes the rest of the width
	Rect cName = cList.GetCellRect( 1, 0 );
	Rect cSize = cList.GetCellRect( 1, 1 );
	EXPECT_FLOAT_EQ( 0.0f, cName.left );
	EXPECT_FLOAT_EQ( 149.0f, cName.right );
	EXPECT_FLOAT_EQ( 150.0f, cSize.left );
	EXPECT_FLOAT_EQ( 399.0f, cSize.right );
	EXPECT_EQ( 0, cList.ColumnAt( 10 ) );
	EXPECT_EQ( 1, cList.ColumnAt( 160 ) );
	EXPECT_EQ( graphics::TEXTLAYOUT_ALIGN_RIGHT, cList.GetColumnAlignment( 1 ) );

	// Widths have a minimum
	cList.SetColumnWidth( 0, 3 );
	EXPECT_GE( cList.GetColumnWidth( 0 ), 20.0f );

	cList.SetHeaderVisible( false );
	EXPECT_EQ( 0.0f, cList.GetHeaderHeight() );
	EXPECT_FLOAT_EQ( 0.0f, cList.GetItemRect( 0 ).top );
	cList.SetModel( NULL );
}

TEST( ItemListTest, SortKeepsSectionsAndSelection )
{
	VectorItemModel cModel;
	fill_table( cModel );
	ItemList cList( Rect( 0, 0, 399, 299 ), "table", &cModel );
	cList.AddColumn( "Name", 150 );
	cList.AddColumn( "Size", 80 );
	cList.Select( 2 );	// "file9"

	cList.SortBy( 0, true );
	EXPECT_EQ( 0, cList.GetSortColumn() );
	EXPECT_TRUE( cList.IsSortAscending() );
	EXPECT_STREQ( "Docs", cModel.At( 0 ).cTitle.c_str() );
	EXPECT_STREQ( "File2", cModel.At( 1 ).cTitle.c_str() );		// no case
	EXPECT_STREQ( "file9", cModel.At( 2 ).cTitle.c_str() );		// 9 before 10
	EXPECT_STREQ( "file10", cModel.At( 3 ).cTitle.c_str() );
	EXPECT_STREQ( "Pictures", cModel.At( 4 ).cTitle.c_str() );
	EXPECT_STREQ( "a.png", cModel.At( 5 ).cTitle.c_str() );
	EXPECT_EQ( 2, cList.GetSelected() );
	EXPECT_STREQ( "file9", cModel.At( cList.GetSelected() ).cTitle.c_str() );

	// By size, descending: numbers by value
	cList.SortBy( 1, false );
	EXPECT_STREQ( "File2", cModel.At( 1 ).cTitle.c_str() );	// 200 KB
	EXPECT_STREQ( "file10", cModel.At( 2 ).cTitle.c_str() );	// 10 KB
	EXPECT_STREQ( "file9", cModel.At( 3 ).cTitle.c_str() );		// 9 KB
	EXPECT_STREQ( "file9", cModel.At( cList.GetSelected() ).cTitle.c_str() );
	cList.SetModel( NULL );
}

TEST( ItemListTest, SortHandlerReplacesTheBuiltInSort )
{
	VectorItemModel cModel;
	fill_table( cModel );
	ItemList cList( Rect( 0, 0, 399, 299 ), "table", &cModel );
	cList.AddColumn( "Name", 150 );
	int nColumn = -1;
	bool bAscending = true;
	cList.on_sort( [&]( int c, bool a ) { nColumn = c; bAscending = a; } );
	cList.SortBy( 0, false );
	EXPECT_EQ( 0, nColumn );
	EXPECT_FALSE( bAscending );
	EXPECT_STREQ( "file10", cModel.At( 1 ).cTitle.c_str() );	// untouched
	cList.SetModel( NULL );
}

// --- Grid -----------------------------------------------------------------------

namespace
{
	// Section, 7 tiles, section, 3 tiles
	void fill_grid( VectorItemModel& cModel )
	{
		cModel.AddSection( "One" );
		for( int i = 0; i < 7; ++i )
			cModel.AddRow( "tile" );
		cModel.AddSection( "Two" );
		for( int i = 0; i < 3; ++i )
			cModel.AddRow( "tile" );
	}

	void press( ItemList& cList, char nKey )
	{
		char z[2] = { nKey, 0 };
		cList.KeyDown( z, z, 0 );
	}
}

TEST( ItemListTest, GridGeometry )
{
	VectorItemModel cModel;
	fill_grid( cModel );
	// 3 tiles of at least 100 fit in 400 less the scroll bar and padding
	ItemList cList( Rect( 0, 0, 399, 599 ), "grid", &cModel );
	cList.SetTileSize( Point( 100, 80 ) );
	cList.SetGridMode( true );
	EXPECT_TRUE( cList.IsGridMode() );
	EXPECT_EQ( 3, cList.GetGridColumns() );

	Rect a = cList.GetItemRect( 1 ), b = cList.GetItemRect( 2 ), d = cList.GetItemRect( 4 );
	EXPECT_FLOAT_EQ( a.top, b.top );		// same row
	EXPECT_GT( b.left, a.right );			// side by side, with a gap
	EXPECT_FLOAT_EQ( a.left, d.left );		// next row, same column
	EXPECT_GT( d.top, a.bottom );
	EXPECT_FLOAT_EQ( 79.0f, a.Height() );
	EXPECT_GE( a.Width() + 1.0f, 100.0f );
	// A section header is a whole row
	Rect s = cList.GetItemRect( 8 );
	EXPECT_FLOAT_EQ( 0.0f, s.left );
	EXPECT_GT( s.Width(), 300.0f );

	// Every tile is found at its centre; the gap between tiles is nothing
	for( int i = 0; i < cModel.GetCount(); ++i )
	{
		Rect r = cList.GetItemRect( i );
		EXPECT_EQ( i, cList.IndexAt( Point( ( r.left + r.right ) / 2, ( r.top + r.bottom ) / 2 ) ) ) << i;
	}
	EXPECT_EQ( -1, cList.IndexAt( Point( ( a.right + b.left ) / 2, ( a.top + a.bottom ) / 2 ) ) );

	cList.SetGridMode( false );
	EXPECT_EQ( 1, cList.GetGridColumns() );
	EXPECT_FLOAT_EQ( 0.0f, cList.GetItemRect( 1 ).left );
	cList.SetModel( NULL );
}

TEST( ItemListTest, GridKeyboardMovesIn2D )
{
	VectorItemModel cModel;
	fill_grid( cModel );
	ItemList cList( Rect( 0, 0, 399, 599 ), "grid", &cModel );
	cList.SetTileSize( Point( 100, 80 ) );
	cList.SetGridMode( true );
	cList.Select( 1 );
	press( cList, VK_RIGHT_ARROW );
	EXPECT_EQ( 2, cList.GetSelected() );
	press( cList, VK_DOWN_ARROW );
	EXPECT_EQ( 5, cList.GetSelected() );
	press( cList, VK_DOWN_ARROW );		// to the short last row
	EXPECT_EQ( 7, cList.GetSelected() );
	press( cList, VK_DOWN_ARROW );		// across the section, same column
	EXPECT_EQ( 9, cList.GetSelected() );
	press( cList, VK_UP_ARROW );
	EXPECT_EQ( 7, cList.GetSelected() );
	press( cList, VK_LEFT_ARROW );
	EXPECT_EQ( 6, cList.GetSelected() );
	press( cList, VK_UP_ARROW );
	EXPECT_EQ( 3, cList.GetSelected() );
	press( cList, VK_UP_ARROW );		// top row: stays
	EXPECT_EQ( 3, cList.GetSelected() );
	cList.SetModel( NULL );
}

TEST( ItemListTest, GridOfAMillionTiles )
{
	const int nCount = 1000000;
	LambdaItemModel cModel( [=]() { return nCount; },
				[]( ItemIndex i, ItemData* p ) { p->cTitle = "tile"; },
				[]( ItemIndex i ) { return i % 1000 == 0; } );
	ItemList cList( Rect( 0, 0, 799, 599 ), "grid", &cModel );
	timeval t0, t1;
	gettimeofday( &t0, NULL );
	cList.SetGridMode( true );
	int nColumns = cList.GetGridColumns();
	cList.Select( nCount - 1 );
	gettimeofday( &t1, NULL );
	double vMs = ( t1.tv_sec - t0.tv_sec ) * 1000.0 + ( t1.tv_usec - t0.tv_usec ) / 1000.0;
	printf( "ItemList grid: 1,000,000 tiles, %d to a row, laid out and scrolled to the end in %.2f ms\n", nColumns, vMs );
	EXPECT_GT( nColumns, 1 );
	Rect r = cList.GetItemRect( nCount - 1 );
	EXPECT_GE( r.top, 0.0f );
	EXPECT_LE( r.bottom, 599.0f );
	cList.SetModel( NULL );
}

// --- Tree -----------------------------------------------------------------------


namespace
{
	// Counts the model's notifications
	struct Recorder : public ItemModelListener
	{
		std::string cLog;
		virtual void ItemsInserted( ItemIndex nFirst, int nCount ) { cLog += "+" + std::to_string( nFirst ) + "x" + std::to_string( nCount ) + " "; }
		virtual void ItemsRemoved( ItemIndex nFirst, int nCount ) { cLog += "-" + std::to_string( nFirst ) + "x" + std::to_string( nCount ) + " "; }
		virtual void ItemsChanged( ItemIndex nFirst, int nCount ) { cLog += "~" + std::to_string( nFirst ) + " "; }
		virtual void ModelReset() { cLog += "reset "; }
	};
}

TEST( TreeItemModelTest, ExpandAndCollapse )
{
	TreeItemModel cTree;
	TreeItemModel::Node* a = cTree.AddNode( NULL, "a" );
	TreeItemModel::Node* a1 = cTree.AddNode( a, "a1" );
	cTree.AddNode( a1, "a1x" );
	cTree.AddNode( a, "a2" );
	cTree.AddNode( NULL, "b" );
	EXPECT_EQ( 2, cTree.GetCount() );		// a, b
	Recorder cRec;
	cTree.AddListener( &cRec );

	cTree.SetExpanded( a, true );			// a, a1, a2, b
	EXPECT_EQ( 4, cTree.GetCount() );
	EXPECT_EQ( "~0 +1x2 ", cRec.cLog );
	ItemData s;
	cTree.GetItem( 1, &s );
	EXPECT_STREQ( "a1", s.cTitle.c_str() );
	EXPECT_EQ( 1, s.nIndent );
	EXPECT_EQ( ItemData::EXPANDER_COLLAPSED, s.eExpander );
	cTree.GetItem( 2, &s );
	EXPECT_EQ( ItemData::EXPANDER_NONE, s.eExpander );

	cTree.SetExpanded( a1, true );			// a, a1, a1x, a2, b
	EXPECT_EQ( 5, cTree.GetCount() );
	EXPECT_EQ( 1, cTree.GetParent( 2 ) );
	EXPECT_EQ( 0, cTree.GetParent( 3 ) );
	EXPECT_EQ( -1, cTree.GetParent( 4 ) );

	cRec.cLog.clear();
	cTree.SetExpanded( a, false );			// a, b; a1 stays open inside
	EXPECT_EQ( 2, cTree.GetCount() );
	EXPECT_EQ( "-1x3 ~0 ", cRec.cLog );
	cTree.SetExpanded( a, true );			// its open subtree comes back
	EXPECT_EQ( 5, cTree.GetCount() );
	EXPECT_EQ( 2, cTree.IndexOf( cTree.GetChild( a1, 0 ) ) );

	cTree.RemoveNode( a1 );
	EXPECT_EQ( 3, cTree.GetCount() );		// a, a2, b
	cTree.RemoveListener( &cRec );
}

TEST( TreeItemModelTest, LazyChildren )
{
	TreeItemModel cTree;
	int nCalls = 0;
	cTree.SetPopulateFunction( [&]( TreeItemModel& cModel, TreeItemModel::Node* pcNode ) {
		nCalls++;
		if( cModel.GetData( pcNode ).cTitle == "full" )
			for( int i = 0; i < 3; ++i )
				cModel.AddNode( pcNode, "child" );
	} );
	TreeItemModel::Node* pcFull = cTree.AddNode( NULL, "full", NULL, true );
	TreeItemModel::Node* pcEmpty = cTree.AddNode( NULL, "empty", NULL, true );
	ItemData s;
	cTree.GetItem( 0, &s );
	EXPECT_EQ( ItemData::EXPANDER_COLLAPSED, s.eExpander );	// before it is read
	cTree.SetExpanded( pcFull, true );
	EXPECT_EQ( 5, cTree.GetCount() );
	cTree.SetExpanded( pcFull, false );
	cTree.SetExpanded( pcFull, true );
	EXPECT_EQ( 1, nCalls );					// read once
	cTree.SetExpanded( pcEmpty, true );
	cTree.GetItem( cTree.IndexOf( pcEmpty ), &s );
	EXPECT_EQ( ItemData::EXPANDER_NONE, s.eExpander );		// nothing in it
}

TEST( ItemListTest, TreeKeys )
{
	TreeItemModel cTree;
	TreeItemModel::Node* a = cTree.AddNode( NULL, "a" );
	cTree.AddNode( a, "a1" );
	cTree.AddNode( a, "a2" );
	cTree.AddNode( NULL, "b" );
	ItemList cList( Rect( 0, 0, 299, 299 ), "tree", &cTree );
	cList.Select( 0 );
	press( cList, VK_RIGHT_ARROW );		// open a
	EXPECT_EQ( 4, cTree.GetCount() );
	EXPECT_EQ( 0, cList.GetSelected() );
	press( cList, VK_RIGHT_ARROW );		// to a1
	EXPECT_EQ( 1, cList.GetSelected() );
	press( cList, VK_LEFT_ARROW );		// a1 has no children: to a
	EXPECT_EQ( 0, cList.GetSelected() );
	cList.Select( 2 );
	cList.Collapse( 0 );			// a2 hidden: a takes the selection
	EXPECT_EQ( 2, cTree.GetCount() );
	EXPECT_EQ( 0, cList.GetSelected() );
	EXPECT_GT( cList.GetExpanderRect( 0 ).Width(), 0.0f );
	cList.SetModel( NULL );
}

// --- Folder ---------------------------------------------------------------------

TEST( FolderModelTest, ReadsSortsAndFollowsChanges )
{
	char zDir[] = "/tmp/folder_test_XXXXXX";
	ASSERT_TRUE( mkdtemp( zDir ) != NULL );
	std::string cDir = zDir;
	const char* apzFiles[] = { "file10.txt", "file9.txt", "File2.txt", ".hidden" };
	for( const char* pz : apzFiles )
		close( open( ( cDir + "/" + pz ).c_str(), O_CREAT | O_WRONLY, 0644 ) );
	mkdir( ( cDir + "/zeta" ).c_str(), 0755 );

	FolderModel cModel;
	ASSERT_TRUE( cModel.SetPath( cDir.c_str() ) );
	ASSERT_EQ( 4, cModel.GetCount() );		// no .hidden
	EXPECT_STREQ( "zeta", cModel.GetName( 0 ).c_str() );	// folders first
	EXPECT_TRUE( cModel.IsDirectory( 0 ) );
	EXPECT_STREQ( "File2.txt", cModel.GetName( 1 ).c_str() );
	EXPECT_STREQ( "file9.txt", cModel.GetName( 2 ).c_str() );
	EXPECT_STREQ( "file10.txt", cModel.GetName( 3 ).c_str() );
	EXPECT_EQ( cDir + "/file9.txt", std::string( cModel.GetEntryPath( 2 ).c_str() ) );

	cModel.SetShowHidden( true );
	EXPECT_EQ( 5, cModel.GetCount() );
	cModel.SetShowHidden( false );

	close( open( ( cDir + "/file3.txt" ).c_str(), O_CREAT | O_WRONLY, 0644 ) );
	EXPECT_EQ( 2, cModel.EntryCreated( "file3.txt" ) );	// in its sorted place
	EXPECT_EQ( -1, cModel.EntryCreated( "file3.txt" ) );	// already there
	unlink( ( cDir + "/file9.txt" ).c_str() );
	EXPECT_EQ( 3, cModel.EntryRemoved( "file9.txt" ) );
	EXPECT_EQ( 4, cModel.GetCount() );

	cModel.Sort( FolderModel::COLUMN_NAME, false );
	EXPECT_STREQ( "zeta", cModel.GetName( 0 ).c_str() );	// still first
	EXPECT_STREQ( "file10.txt", cModel.GetName( 1 ).c_str() );

	EXPECT_FALSE( cModel.SetPath( "/no/such/folder" ) );
	for( const char* pz : { "file10.txt", "File2.txt", ".hidden", "file3.txt" } )
		unlink( ( cDir + "/" + pz ).c_str() );
	rmdir( ( cDir + "/zeta" ).c_str() );
	rmdir( cDir.c_str() );
}
