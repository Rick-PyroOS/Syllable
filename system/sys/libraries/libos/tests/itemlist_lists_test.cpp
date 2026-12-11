/*  What ItemList does in place of ListView and TreeView: sorting a tree,
 *  check-box rows, the disabled state, selecting with a rectangle,
 *  dragging the selection, and DirectoryView on a FolderView.  Without a
 *  window, so the mouse and keys are called directly.
 */

#include <gtest/gtest.h>

#include <gui/itemlist.h>
#include <gui/itemmodel.h>
#include <gui/directoryview.h>

#include <fcntl.h>
#include <stdlib.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

using namespace os;

namespace
{
	void key( ItemList& cList, char nKey )
	{
		char z[2] = { nKey, 0 };
		cList.KeyDown( z, z, 0 );
	}

	Point centre( const Rect& cRect )
	{
		return Point( floor( ( cRect.left + cRect.right ) / 2.0f ), floor( ( cRect.top + cRect.bottom ) / 2.0f ) );
	}

	void rows( VectorItemModel& cModel, int nCount )
	{
		for( int i = 0; i < nCount; ++i )
			cModel.AddRow( String().Format( "row %d", i ) );
	}
}

TEST( ItemListLists, TreeSortsSiblingsAndKeepsTheSelection )
{
	TreeItemModel cTree;
	TreeItemModel::Node* pcDocs = cTree.AddNode( NULL, "docs" );
	cTree.AddNode( pcDocs, "Readme" );
	cTree.AddNode( pcDocs, "changes" );
	TreeItemModel::Node* pcApps = cTree.AddNode( NULL, "Apps" );
	cTree.AddNode( pcApps, "file10" );
	cTree.AddNode( pcApps, "file9" );
	cTree.ExpandAll();
	ItemList cList( Rect( 0, 0, 299, 299 ), "tree", &cTree );
	cList.AddColumn( "Name", 200 );
	ASSERT_EQ( 6, cTree.GetCount() );
	cList.Select( cTree.IndexOf( pcDocs ) + 1 );	// "Readme"

	cList.SortBy( 0, true );
	// Each level on its own, case ignored, numbers by value; the shape stays
	EXPECT_STREQ( "Apps", cTree.GetData( cTree.GetNode( 0 ) ).cTitle.c_str() );
	EXPECT_STREQ( "file9", cTree.GetData( cTree.GetNode( 1 ) ).cTitle.c_str() );
	EXPECT_STREQ( "file10", cTree.GetData( cTree.GetNode( 2 ) ).cTitle.c_str() );
	EXPECT_STREQ( "docs", cTree.GetData( cTree.GetNode( 3 ) ).cTitle.c_str() );
	EXPECT_STREQ( "changes", cTree.GetData( cTree.GetNode( 4 ) ).cTitle.c_str() );
	EXPECT_STREQ( "Readme", cTree.GetData( cTree.GetNode( 5 ) ).cTitle.c_str() );
	EXPECT_EQ( 1, cTree.GetDepth( cTree.GetNode( 5 ) ) );
	// The same node is still selected, at its new row
	EXPECT_STREQ( "Readme", cTree.GetData( cTree.GetNode( cList.GetSelected() ) ).cTitle.c_str() );

	cList.SortBy( 0, false );
	EXPECT_STREQ( "docs", cTree.GetData( cTree.GetNode( 0 ) ).cTitle.c_str() );
	EXPECT_STREQ( "Readme", cTree.GetData( cTree.GetNode( 1 ) ).cTitle.c_str() );
	EXPECT_STREQ( "Readme", cTree.GetData( cTree.GetNode( cList.GetSelected() ) ).cTitle.c_str() );
	cList.SetModel( NULL );
}

TEST( ItemListLists, LazyChildrenAndKeyboardExpand )
{
	TreeItemModel cTree;
	int nPopulated = 0;
	cTree.SetPopulateFunction( [&]( TreeItemModel& cModel, TreeItemModel::Node* pcNode ) {
		nPopulated++;
		cModel.AddNode( pcNode, "child" );
	} );
	cTree.AddNode( NULL, "folder", NULL, true );
	ItemList cList( Rect( 0, 0, 299, 299 ), "tree", &cTree );
	EXPECT_EQ( 1, cTree.GetCount() );
	EXPECT_EQ( 0, nPopulated );
	cList.Select( 0 );
	key( cList, VK_RIGHT_ARROW );
	EXPECT_EQ( 1, nPopulated );
	EXPECT_EQ( 2, cTree.GetCount() );
	key( cList, VK_LEFT_ARROW );
	EXPECT_EQ( 1, cTree.GetCount() );
	key( cList, VK_RIGHT_ARROW );		// the children are kept
	EXPECT_EQ( 1, nPopulated );
	EXPECT_EQ( 2, cTree.GetCount() );
	cList.SetModel( NULL );
}

TEST( ItemListLists, LazyChildrenFollowTheSort )
{
	TreeItemModel cTree;
	cTree.SetPopulateFunction( []( TreeItemModel& cModel, TreeItemModel::Node* pcNode ) {
		cModel.AddNode( pcNode, "b" );
		cModel.AddNode( pcNode, "C" );
		cModel.AddNode( pcNode, "a" );
	} );
	cTree.AddNode( NULL, "folder", NULL, true );
	ItemList cList( Rect( 0, 0, 299, 299 ), "tree", &cTree );
	cList.AddColumn( "Name", 200 );
	cList.SortBy( 0, false );
	cList.Expand( 0 );
	ASSERT_EQ( 4, cTree.GetCount() );
	EXPECT_STREQ( "C", cTree.GetData( cTree.GetNode( 1 ) ).cTitle.c_str() );
	EXPECT_STREQ( "b", cTree.GetData( cTree.GetNode( 2 ) ).cTitle.c_str() );
	EXPECT_STREQ( "a", cTree.GetData( cTree.GetNode( 3 ) ).cTitle.c_str() );
	cList.SetModel( NULL );
}

TEST( ItemListLists, CheckBoxRows )
{
	VectorItemModel cModel;
	ItemData sItem;
	sItem.cTitle = "Wrap lines";
	sItem.eCheck = ItemData::CHECK_OFF;
	cModel.Add( sItem );
	sItem.cTitle = "Show tabs";
	sItem.eCheck = ItemData::CHECK_ON;
	cModel.Add( sItem );
	cModel.AddRow( "plain" );
	ItemList cList( Rect( 0, 0, 299, 299 ), "checks", &cModel );

	std::vector<std::pair<ItemIndex, bool> > cEvents;
	cList.on_check( [&]( ItemIndex n, bool b ) { cEvents.push_back( std::make_pair( n, b ) ); } );

	Rect cBox = cList.GetCheckRect( 0 );
	ASSERT_TRUE( cBox.IsValid() );
	EXPECT_FALSE( cList.GetCheckRect( 2 ).IsValid() );	// no check box
	EXPECT_LT( cBox.right, cList.GetItemRect( 0 ).right );

	// A click on the box ticks it, and doesn't select the row
	cList.MouseDown( centre( cBox ), 1 );
	cList.MouseUp( centre( cBox ), 1, NULL );
	EXPECT_EQ( ItemData::CHECK_ON, cModel.At( 0 ).eCheck );
	EXPECT_EQ( -1, cList.GetSelected() );
	ASSERT_EQ( 1u, cEvents.size() );
	EXPECT_EQ( 0, cEvents[0].first );
	EXPECT_TRUE( cEvents[0].second );

	// Space on the current row
	cList.Select( 1 );
	key( cList, ' ' );
	EXPECT_EQ( ItemData::CHECK_OFF, cModel.At( 1 ).eCheck );
	ASSERT_EQ( 2u, cEvents.size() );
	EXPECT_FALSE( cEvents[1].second );

	// The models that can't change a row say so
	EXPECT_FALSE( cModel.SetChecked( 2, true ) );
	cList.SetModel( NULL );
}

TEST( ItemListLists, DisabledTakesNoInput )
{
	VectorItemModel cModel;
	rows( cModel, 5 );
	ItemList cList( Rect( 0, 0, 299, 299 ), "list", &cModel );
	EXPECT_TRUE( cList.IsEnabled() );
	cList.Select( 0 );
	cList.SetEnable( false );
	EXPECT_FALSE( cList.IsEnabled() );

	Point cRow2 = centre( cList.GetItemRect( 2 ) );
	cList.MouseDown( cRow2, 1 );
	cList.MouseUp( cRow2, 1, NULL );
	EXPECT_EQ( 0, cList.GetSelected() );
	key( cList, VK_DOWN_ARROW );
	EXPECT_EQ( 0, cList.GetSelected() );

	// The program still can
	cList.Select( 3 );
	EXPECT_EQ( 3, cList.GetSelected() );
	cList.SetEnable( true );
	key( cList, VK_DOWN_ARROW );
	EXPECT_EQ( 4, cList.GetSelected() );
	cList.SetModel( NULL );
}

TEST( ItemListLists, RectangleSelects )
{
	VectorItemModel cModel;
	rows( cModel, 10 );
	ItemList cList( Rect( 0, 0, 299, 399 ), "list", &cModel );
	cList.SetMultiSelect( true );

	// From row 1 down to row 4
	Point cFrom = centre( cList.GetItemRect( 1 ) );
	Point cTo = centre( cList.GetItemRect( 4 ) );
	cList.MouseDown( cFrom, 1 );
	cList.MouseMove( Point( cFrom.x + 10.0f, cFrom.y + 10.0f ), MOUSE_INSIDE, 1, NULL );
	cList.MouseMove( cTo, MOUSE_INSIDE, 1, NULL );
	std::vector<ItemIndex> cSel;
	cList.GetSelection( &cSel );
	EXPECT_EQ( ( std::vector<ItemIndex>{ 1, 2, 3, 4 } ), cSel );
	// Back up: rows leave it again
	cList.MouseMove( centre( cList.GetItemRect( 2 ) ), MOUSE_INSIDE, 1, NULL );
	cList.GetSelection( &cSel );
	EXPECT_EQ( ( std::vector<ItemIndex>{ 1, 2 } ), cSel );
	cList.MouseUp( centre( cList.GetItemRect( 2 ) ), 1, NULL );
	cList.GetSelection( &cSel );
	EXPECT_EQ( ( std::vector<ItemIndex>{ 1, 2 } ), cSel );

	// From the empty space below the rows, with Ctrl's rows kept
	cList.Select( 0 );
	Point cBelow( 50.0f, cList.GetItemRect( 9 ).bottom + 20.0f );
	cList.MouseDown( cBelow, 1 );	// clears
	cList.GetSelection( &cSel );
	EXPECT_TRUE( cSel.empty() );
	cList.MouseMove( Point( 60.0f, cBelow.y - 10.0f ), MOUSE_INSIDE, 1, NULL );
	cList.MouseMove( centre( cList.GetItemRect( 8 ) ), MOUSE_INSIDE, 1, NULL );
	cList.GetSelection( &cSel );
	EXPECT_EQ( ( std::vector<ItemIndex>{ 8, 9 } ), cSel );
	cList.MouseUp( centre( cList.GetItemRect( 8 ) ), 1, NULL );
	cList.SetModel( NULL );
}

TEST( ItemListLists, DraggingTheSelection )
{
	VectorItemModel cModel;
	rows( cModel, 6 );
	ItemList cList( Rect( 0, 0, 299, 399 ), "list", &cModel );
	cList.SetMultiSelect( true );
	cList.Select( 1 );
	cList.Select( 3, true );

	int nDrags = 0;
	Point cDragFrom;
	cList.on_drag( [&]( const Point& cPos ) { nDrags++; cDragFrom = cPos; return true; } );

	// Pressed on a selected row and moved: the selection is dragged, whole
	Point cPress = centre( cList.GetItemRect( 2 ) );
	cList.MouseDown( cPress, 1 );
	cList.MouseMove( Point( cPress.x, cPress.y + 30.0f ), MOUSE_INSIDE, 1, NULL );
	EXPECT_EQ( 1, nDrags );
	EXPECT_FLOAT_EQ( cPress.y, cDragFrom.y );
	std::vector<ItemIndex> cSel;
	cList.GetSelection( &cSel );
	EXPECT_EQ( ( std::vector<ItemIndex>{ 1, 2, 3 } ), cSel );
	cList.MouseUp( Point( cPress.x, cPress.y + 30.0f ), 1, NULL );

	// A click (no move) on one of them selects just it
	cList.MouseDown( cPress, 1 );
	cList.MouseUp( cPress, 1, NULL );
	cList.GetSelection( &cSel );
	EXPECT_EQ( ( std::vector<ItemIndex>{ 2 } ), cSel );
	EXPECT_EQ( 1, nDrags );
	cList.SetModel( NULL );
}

namespace
{
	class TestDirectoryView : public DirectoryView
	{
	public:
		TestDirectoryView( const String& cPath ) : DirectoryView( Rect( 0, 0, 399, 299 ), cPath ) {}
		virtual void DirChanged( const String& cNewPath ) { cChanges.push_back( cNewPath.c_str() ); }
		virtual void Invoked( int nFirstRow, int nLastRow ) { nInvoked = nFirstRow; }
		std::vector<std::string> cChanges;
		int nInvoked = -1;
	};
}

TEST( DirectoryViewTest, ReadsOpensAndInvokes )
{
	char zDir[] = "/tmp/dirview_test_XXXXXX";
	ASSERT_TRUE( mkdtemp( zDir ) != NULL );
	std::string cDir = zDir;
	close( open( ( cDir + "/b.txt" ).c_str(), O_CREAT | O_WRONLY, 0644 ) );
	close( open( ( cDir + "/A.txt" ).c_str(), O_CREAT | O_WRONLY, 0644 ) );
	mkdir( ( cDir + "/sub" ).c_str(), 0755 );
	close( open( ( cDir + "/sub/inner.txt" ).c_str(), O_CREAT | O_WRONLY, 0644 ) );

	TestDirectoryView cView( cDir.c_str() );
	EXPECT_EQ( std::string( cDir ), std::string( cView.GetPath().c_str() ) );
	EXPECT_TRUE( cView.IsMultiSelect() );
	EXPECT_EQ( FolderView::VIEW_DETAILS, cView.GetViewMode() );
	ASSERT_EQ( 3, cView.GetFileCount() );
	ASSERT_TRUE( cView.GetFile( 0 ) != NULL );
	EXPECT_STREQ( "sub", cView.GetFile( 0 )->GetName().c_str() );	// folders first
	EXPECT_TRUE( S_ISDIR( cView.GetFile( 0 )->GetFileStat().st_mode ) );
	EXPECT_STREQ( "A.txt", cView.GetFile( 1 )->GetName().c_str() );
	EXPECT_STREQ( "b.txt", cView.GetFile( 2 )->GetName().c_str() );
	EXPECT_TRUE( cView.GetFile( 3 ) == NULL );

	// A file: Invoked()
	cView.Select( 2 );
	cView.InvokeSelected();
	EXPECT_EQ( 2, cView.nInvoked );

	// A folder: opens in the view, DirChanged()
	cView.Select( 0 );
	cView.InvokeSelected();
	ASSERT_EQ( 1u, cView.cChanges.size() );
	EXPECT_EQ( cDir + "/sub", cView.cChanges[0] );
	ASSERT_EQ( 1, cView.GetFileCount() );
	EXPECT_STREQ( "inner.txt", cView.GetFile( 0 )->GetName().c_str() );

	// SetPath() and ReRead()
	cView.SetPath( cDir.c_str() );
	EXPECT_EQ( 3, cView.GetFileCount() );
	close( open( ( cDir + "/c.txt" ).c_str(), O_CREAT | O_WRONLY, 0644 ) );
	cView.ReRead();
	EXPECT_EQ( 4, cView.GetFileCount() );

	for( const char* pz : { "/b.txt", "/A.txt", "/c.txt", "/sub/inner.txt" } )
		unlink( ( cDir + pz ).c_str() );
	rmdir( ( cDir + "/sub" ).c_str() );
	rmdir( cDir.c_str() );
}
