/*  What ItemList's grid does in place of IconView: the icon style,
 *  sorting a list without columns, a rectangle that selects tiles, the
 *  keys in a grid, the disabled state, SetSelected(); and what the file
 *  requester uses of FolderView (it took over from IconDirectoryView).
 */

#include <gtest/gtest.h>

#include <gui/itemlist.h>
#include <gui/itemmodel.h>
#include <gui/folderview.h>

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

	// Nine icons, out of order; a 3 x 3 grid in a 400 wide list
	void icons( VectorItemModel& cModel )
	{
		const char* apz[] = { "Music", "docs", "File10", "Apps", "file9", "Zeta", "beta", "Notes", "trash" };
		for( const char* pz : apz )
			cModel.AddRow( pz );
	}

	std::string title( VectorItemModel& cModel, int n )
	{
		return cModel.At( n ).cTitle.c_str();
	}
}

TEST( ItemListIcons, GridStyle )
{
	VectorItemModel cModel;
	icons( cModel );
	ItemList cList( Rect( 0, 0, 299, 399 ), "icons", &cModel );
	EXPECT_EQ( ItemList::GRID_TILES, cList.GetGridStyle() );
	cList.SetGridStyle( ItemList::GRID_ICONS );
	EXPECT_EQ( ItemList::GRID_ICONS, cList.GetGridStyle() );
	cList.SetModel( NULL );
}

TEST( ItemListIcons, SortsWithoutColumns )
{
	VectorItemModel cModel;
	icons( cModel );
	ItemList cList( Rect( 0, 0, 399, 599 ), "icons", &cModel );
	cList.SetTileSize( Point( 100, 90 ) );
	cList.SetGridMode( true );
	cList.Select( 4 );	// "file9"
	ASSERT_EQ( 0, cList.GetColumnCount() );
	cList.SortBy( 0, true );
	EXPECT_EQ( 0, cList.GetSortColumn() );
	EXPECT_EQ( "Apps", title( cModel, 0 ) );
	EXPECT_EQ( "beta", title( cModel, 1 ) );
	EXPECT_EQ( "docs", title( cModel, 2 ) );
	EXPECT_EQ( "file9", title( cModel, 3 ) );
	EXPECT_EQ( "File10", title( cModel, 4 ) );
	EXPECT_EQ( "trash", title( cModel, 7 ) );
	EXPECT_EQ( "Zeta", title( cModel, 8 ) );
	EXPECT_EQ( "file9", title( cModel, cList.GetSelected() ) );
	cList.SortBy( 0, false );
	EXPECT_EQ( "Zeta", title( cModel, 0 ) );
	cList.SetModel( NULL );
}

TEST( ItemListIcons, RectangleSelectsTiles )
{
	VectorItemModel cModel;
	icons( cModel );
	ItemList cList( Rect( 0, 0, 399, 599 ), "icons", &cModel );
	cList.SetTileSize( Point( 100, 90 ) );
	cList.SetGridMode( true );
	cList.SetMultiSelect( true );
	ASSERT_EQ( 3, cList.GetGridColumns() );

	// From the middle of tile 0 to the middle of tile 4: the 2 x 2 block
	Point cFrom = centre( cList.GetItemRect( 0 ) );
	Point cTo = centre( cList.GetItemRect( 4 ) );
	cList.MouseDown( cFrom, 1 );
	cList.MouseMove( Point( cFrom.x + 8.0f, cFrom.y + 8.0f ), MOUSE_INSIDE, 1, NULL );
	cList.MouseMove( cTo, MOUSE_INSIDE, 1, NULL );
	std::vector<ItemIndex> cSel;
	cList.GetSelection( &cSel );
	EXPECT_EQ( ( std::vector<ItemIndex>{ 0, 1, 3, 4 } ), cSel );
	cList.MouseUp( cTo, 1, NULL );

	// In the gap below the last row: nothing
	Point cBelow( 20.0f, cList.GetItemRect( 8 ).bottom + 30.0f );
	cList.MouseDown( cBelow, 1 );
	cList.MouseMove( Point( 40.0f, cBelow.y + 10.0f ), MOUSE_INSIDE, 1, NULL );
	cList.GetSelection( &cSel );
	EXPECT_TRUE( cSel.empty() );
	cList.MouseUp( Point( 40.0f, cBelow.y + 10.0f ), 1, NULL );
	cList.SetModel( NULL );
}

TEST( ItemListIcons, KeysAndDisabled )
{
	VectorItemModel cModel;
	icons( cModel );
	ItemList cList( Rect( 0, 0, 399, 599 ), "icons", &cModel );
	cList.SetTileSize( Point( 100, 90 ) );
	cList.SetGridMode( true );
	cList.Select( 0 );
	key( cList, VK_RIGHT_ARROW );
	EXPECT_EQ( 1, cList.GetSelected() );
	key( cList, VK_DOWN_ARROW );
	EXPECT_EQ( 4, cList.GetSelected() );
	cList.SetEnable( false );
	key( cList, VK_DOWN_ARROW );
	EXPECT_EQ( 4, cList.GetSelected() );
	cList.MouseDown( centre( cList.GetItemRect( 8 ) ), 1 );
	cList.MouseUp( centre( cList.GetItemRect( 8 ) ), 1, NULL );
	EXPECT_EQ( 4, cList.GetSelected() );
	cList.SetModel( NULL );
}

TEST( ItemListIcons, SetSelectedAddsAndRemovesOne )
{
	VectorItemModel cModel;
	icons( cModel );
	ItemList cList( Rect( 0, 0, 299, 399 ), "icons", &cModel );
	cList.SetMultiSelect( true );
	int nChanges = 0;
	cList.on_selection_changed( [&]() { nChanges++; } );
	cList.Select( 2 );
	cList.SetSelected( 5, true );
	cList.SetSelected( 7, true );
	std::vector<ItemIndex> cSel;
	cList.GetSelection( &cSel );
	EXPECT_EQ( ( std::vector<ItemIndex>{ 2, 5, 7 } ), cSel );
	cList.SetSelected( 5, false );
	cList.GetSelection( &cSel );
	EXPECT_EQ( ( std::vector<ItemIndex>{ 2, 7 } ), cSel );
	cList.SetSelected( 5, false );		// no change, no event
	EXPECT_EQ( 4, nChanges );
	cList.SetModel( NULL );
}

TEST( FolderViewTest, FileRequesterCalls )
{
	char zDir[] = "/tmp/folderview_test_XXXXXX";
	ASSERT_TRUE( mkdtemp( zDir ) != NULL );
	std::string cDir = zDir;
	int nFd = open( ( cDir + "/big.txt" ).c_str(), O_CREAT | O_WRONLY, 0644 );
	ASSERT_GE( nFd, 0 );
	std::string cBytes( 3000, 'x' );
	ASSERT_EQ( 3000, ( int )write( nFd, cBytes.data(), cBytes.size() ) );
	close( nFd );
	close( open( ( cDir + "/a.txt" ).c_str(), O_CREAT | O_WRONLY, 0644 ) );
	mkdir( ( cDir + "/sub" ).c_str(), 0755 );

	FolderView cView( Rect( 0, 0, 399, 299 ), "folder", cDir.c_str() );
	std::vector<std::string> cChanges;
	std::vector<std::string> cInvoked;
	cView.on_path_changed( [&]( const String& cPath ) { cChanges.push_back( cPath.c_str() ); } );
	cView.on_file_invoked( [&]( const String& cPath ) { cInvoked.push_back( cPath.c_str() ); } );
	EXPECT_FALSE( cView.HasFileOperations() );
	cView.SetFileOperations( true );
	EXPECT_TRUE( cView.HasFileOperations() );
	cView.SetAutoLaunch( false );
	cView.SetMultiSelect( true );
	EXPECT_EQ( ItemList::GRID_ICONS, cView.GetGridStyle() );
	cView.SetViewMode( FolderView::VIEW_DETAILS );
	EXPECT_EQ( FolderView::VIEW_DETAILS, cView.GetViewMode() );

	FolderModel* pcModel = cView.GetFolderModel();
	ASSERT_EQ( 3, pcModel->GetCount() );
	EXPECT_STREQ( "sub", pcModel->GetName( 0 ).c_str() );	// folders first
	EXPECT_STREQ( "a.txt", pcModel->GetName( 1 ).c_str() );
	EXPECT_STREQ( "big.txt", pcModel->GetName( 2 ).c_str() );
	EXPECT_EQ( 3000, ( int )pcModel->GetStat( 2 ).st_size );
	EXPECT_TRUE( S_ISDIR( pcModel->GetStat( 0 ).st_mode ) );

	// The selected paths a load requester sends
	cView.ClearSelection();
	cView.SetSelected( 1, true );
	cView.SetSelected( 2, true );
	std::vector<String> cPaths;
	cView.GetSelectedPaths( &cPaths );
	ASSERT_EQ( 2u, cPaths.size() );
	EXPECT_EQ( cDir + "/a.txt", std::string( cPaths[0].c_str() ) );
	EXPECT_EQ( cDir + "/big.txt", std::string( cPaths[1].c_str() ) );

	// A file: on_file_invoked()
	cView.Select( 2 );
	cView.InvokeSelected();
	ASSERT_EQ( 1u, cInvoked.size() );
	EXPECT_EQ( cDir + "/big.txt", cInvoked[0] );

	// Folders not opened: the folder goes to on_file_invoked() too
	cView.SetOpenFolders( false );
	cView.Select( 0 );
	cView.InvokeSelected();
	ASSERT_EQ( 2u, cInvoked.size() );
	EXPECT_EQ( cDir + "/sub", cInvoked[1] );
	EXPECT_EQ( cDir, std::string( cView.GetPath().c_str() ) );
	EXPECT_TRUE( cChanges.empty() );
	char zBackspace[2] = { VK_BACKSPACE, 0 };
	cView.KeyDown( zBackspace, zBackspace, 0 );
	EXPECT_EQ( cDir, std::string( cView.GetPath().c_str() ) );

	// Opened: the view goes in
	cView.SetOpenFolders( true );
	cView.Select( 0 );
	cView.InvokeSelected();
	ASSERT_EQ( 1u, cChanges.size() );
	EXPECT_EQ( cDir + "/sub", std::string( cView.GetPath().c_str() ) );
	EXPECT_EQ( 0, pcModel->GetCount() );
	cView.KeyDown( zBackspace, zBackspace, 0 );
	EXPECT_EQ( cDir, std::string( cView.GetPath().c_str() ) );
	EXPECT_EQ( 0, cView.GetSelected() );	// GoUp() selects the folder it came out of
	EXPECT_FALSE( cView.JobsPending() );
	cView.SetFileOperations( false );
	EXPECT_FALSE( cView.HasFileOperations() );

	for( const char* pz : { "/big.txt", "/a.txt" } )
		unlink( ( cDir + pz ).c_str() );
	rmdir( ( cDir + "/sub" ).c_str() );
	rmdir( cDir.c_str() );
}

// A dialog keeps its models as members: they go before the window deletes
// its views, so a list must outlive its model
TEST( ItemListTest, ModelDeletedFirst )
{
	VectorItemModel* pcModel = new VectorItemModel();
	pcModel->AddRow( "one" );
	pcModel->AddRow( "two" );
	ItemList* pcList = new ItemList( Rect( 0, 0, 199, 99 ), "list", pcModel );
	pcList->Select( 1 );
	int nChanges = 0;
	pcList->on_selection_changed( [&]() { ++nChanges; } );
	delete pcModel;
	EXPECT_TRUE( pcList->GetModel() == NULL );
	EXPECT_EQ( -1, pcList->GetSelected() );
	EXPECT_EQ( 0, nChanges );		// quietly
	EXPECT_EQ( -1, pcList->IndexAt( Point( 10, 5 ) ) );
	delete pcList;				// no call into the deleted model
}
