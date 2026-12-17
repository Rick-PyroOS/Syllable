// The layouts (gui/layout.h): groups, grids, cards, the builder, size
// hints on views

#include <gtest/gtest.h>
#include "test_util.h"

#include <gui/layout.h>
#include <gui/layoutbuilder.h>
#include <gui/button.h>
#include <gui/stringview.h>
#include <gui/view.h>

using namespace os;

namespace {

// A view of a set size; bGrowX: it may grow across
View* sized( float w, float h, bool bGrowX = false, float vMinW = -1.0f )
{
	View* pcView = new View( Rect(), "v" );
	pcView->SetExplicitMinSize( Point( vMinW >= 0.0f ? vMinW : w, h ) );
	pcView->SetExplicitPreferredSize( Point( w, h ) );
	pcView->SetExplicitMaxSize( Point( bGrowX ? SIZE_UNLIMITED : w, h ) );
	return pcView;
}

}

TEST( Layouts, GroupGrowsByWeightUpToMaximum )
{
	View* pcOwner = new View( Rect( 0, 0, 299, 49 ), "owner" );
	GroupLayout* pcGroup = new GroupLayout( HORIZONTAL, 10.0f );
	pcOwner->SetLayout( pcGroup );
	View* a = sized( 50, 20 );
	View* b = sized( 50, 20, true );
	View* c = sized( 50, 20 );
	c->SetExplicitMaxSize( Point( 80, 20 ) );
	pcGroup->AddView( a );
	pcGroup->AddView( b );
	pcGroup->AddView( c );
	EXPECT_EQ( pcOwner, a->GetParent() );
	// 280 to share: c stops at 80, b takes the rest; across, centred
	EXPECT_EQ( Rect( 0, 15, 49, 34 ), a->GetFrame() );
	EXPECT_EQ( Rect( 60, 15, 209, 34 ), b->GetFrame() );
	EXPECT_EQ( Rect( 220, 15, 299, 34 ), c->GetFrame() );
	// Its own sizes: the sum, with the spacing
	EXPECT_EQ( 170.0f, pcOwner->GetLayoutPreferredSize().x );
	EXPECT_EQ( 20.0f, pcOwner->GetLayoutMinSize().y );
	delete pcOwner;
}

TEST( Layouts, SpareSpaceStaysAtTheEndAndGlueTakesIt )
{
	View* pcOwner = new View( Rect( 0, 0, 299, 29 ), "owner" );
	View* a = sized( 50, 20 );
	View* b = sized( 50, 20 );
	LayoutBuilder::Group<>( pcOwner, HORIZONTAL, 0.0f ).Add( a ).Add( b );
	EXPECT_EQ( 0.0f, a->GetFrame().left );
	EXPECT_EQ( 50.0f, b->GetFrame().left );

	// Glue in front pushes them right
	View* pcOwner2 = new View( Rect( 0, 0, 299, 29 ), "owner" );
	View* c = sized( 50, 20 );
	View* d = sized( 50, 20 );
	LayoutBuilder::Group<>( pcOwner2, HORIZONTAL, 0.0f ).AddGlue().Add( c ).Add( d );
	EXPECT_EQ( 200.0f, c->GetFrame().left );
	EXPECT_EQ( 299.0f, d->GetFrame().right );

	// A hidden view takes no space
	c->Show( false );
	EXPECT_EQ( 250.0f, d->GetFrame().left );
	c->Show( true );
	EXPECT_EQ( 250.0f, d->GetFrame().left );
	EXPECT_EQ( 200.0f, c->GetFrame().left );
	delete pcOwner;
	delete pcOwner2;
}

TEST( Layouts, GroupShrinksTowardsMinimum )
{
	View* pcOwner = new View( Rect( 0, 0, 119, 29 ), "owner" );
	View* a = sized( 100, 20, false, 20 );
	View* b = sized( 100, 20, false, 20 );
	LayoutBuilder::Group<>( pcOwner, HORIZONTAL, 0.0f ).Add( a ).Add( b );
	EXPECT_EQ( 60.0f, a->GetFrame().Width() + 1.0f );
	EXPECT_EQ( 60.0f, b->GetFrame().Width() + 1.0f );
	delete pcOwner;
}

TEST( Layouts, GridColumnsAndSpans )
{
	View* pcOwner = new View( Rect( 0, 0, 299, 199 ), "owner" );
	View* pcLabel1 = sized( 60, 20 );
	View* pcField1 = sized( 100, 20, true );
	View* pcLabel2 = sized( 40, 20 );
	View* pcField2 = sized( 100, 20, true );
	View* pcWide = sized( 120, 20, true );
	LayoutBuilder::Grid<>( pcOwner, 10.0f, 10.0f )
		.Add( pcLabel1, 0, 0 ).Add( pcField1, 1, 0 )
		.Add( pcLabel2, 0, 1 ).Add( pcField2, 1, 1 )
		.Add( pcWide, 0, 2, 2 );
	// The label column is as wide as its widest label and doesn't grow
	EXPECT_EQ( Rect( 0, 0, 59, 19 ), pcLabel1->GetFrame() );
	EXPECT_EQ( Rect( 70, 0, 299, 19 ), pcField1->GetFrame() );
	EXPECT_EQ( Rect( 0, 30, 39, 49 ), pcLabel2->GetFrame() );
	EXPECT_EQ( Rect( 70, 30, 299, 49 ), pcField2->GetFrame() );
	// Across both columns
	EXPECT_EQ( Rect( 0, 60, 299, 79 ), pcWide->GetFrame() );
	delete pcOwner;
}

TEST( Layouts, BuilderNestsAndAligns )
{
	View* pcOwner = new View( Rect( 0, 0, 299, 199 ), "owner" );
	View* pcText = sized( 100, 50, true );
	pcText->SetExplicitMaxSize( Point( SIZE_UNLIMITED, SIZE_UNLIMITED ) );
	View* pcCancel = sized( 80, 24 );
	View* pcOk = sized( 80, 24 );
	View* pcNote = sized( 50, 20 );
	LayoutBuilder::Group<>( pcOwner, VERTICAL, 8.0f )
		.SetInsets( 10.0f )
		.Add( pcNote ).SetExplicitAlignment( LayoutAlignment( ALIGN_RIGHT, ALIGN_TOP ) )
		.Add( pcText )
		.AddGroup( HORIZONTAL, 6.0f, 0.0f )
			.AddGlue()
			.Add( pcCancel )
			.Add( pcOk )
		.End();
	EXPECT_EQ( Rect( 240, 10, 289, 29 ), pcNote->GetFrame() );
	// The text takes the height left; the buttons sit bottom right
	EXPECT_EQ( Rect( 10, 38, 289, 157 ), pcText->GetFrame() );
	EXPECT_EQ( Rect( 124, 166, 203, 189 ), pcCancel->GetFrame() );
	EXPECT_EQ( Rect( 210, 166, 289, 189 ), pcOk->GetFrame() );

	// Sizes change: it lays out again
	pcOk->SetExplicitPreferredSize( Point( 100, 24 ) );
	pcOk->SetExplicitMaxSize( Point( 100, 24 ) );
	EXPECT_EQ( Rect( 190, 166, 289, 189 ), pcOk->GetFrame() );
	EXPECT_EQ( Rect( 104, 166, 183, 189 ), pcCancel->GetFrame() );
	delete pcOwner;
}

TEST( Layouts, CardsShowOneAtATime )
{
	View* pcOwner = new View( Rect( 0, 0, 199, 99 ), "owner" );
	View* a = sized( 50, 20, true );
	View* b = sized( 80, 40, true );
	CardLayout* pcCards = NULL;
	LayoutBuilder::Cards<>( pcOwner ).Add( a ).Add( b ).GetLayout( &pcCards );
	EXPECT_TRUE( a->IsVisible() );
	EXPECT_FALSE( b->IsVisible() );
	pcCards->SetVisibleItem( 1 );
	EXPECT_FALSE( a->IsVisible() );
	EXPECT_TRUE( b->IsVisible() );
	EXPECT_EQ( Point( 80, 40 ), pcOwner->GetLayoutPreferredSize() );
	delete pcOwner;
}

TEST( Layouts, ControlsDontStretchAndWrappedTextIsTallerWhenNarrow )
{
	Button* pcButton = new Button( Rect(), "b", "OK", NULL );
	EXPECT_EQ( pcButton->GetLayoutPreferredSize(), pcButton->GetLayoutMaxSize() );

	StringView* pcText = new StringView( Rect(), "t", "A sentence long enough to wrap onto more than one line when it is narrow." );
	pcText->SetWrap( true );
	EXPECT_TRUE( pcText->HasHeightForWidth() );
	float vWideMin, vWideMax, vWide, vNarrowMin, vNarrowMax, vNarrow;
	pcText->GetHeightForWidth( 800.0f, &vWideMin, &vWideMax, &vWide );
	pcText->GetHeightForWidth( 100.0f, &vNarrowMin, &vNarrowMax, &vNarrow );
	EXPECT_GT( vNarrow, vWide );

	// In a column, its height follows the width it gets
	View* pcOwner = new View( Rect( 0, 0, 99, 299 ), "owner" );
	LayoutBuilder::Group<>( pcOwner, VERTICAL, 0.0f ).Add( pcText ).AddGlue();
	EXPECT_EQ( vNarrow, pcText->GetFrame().Height() + 1.0f );
	delete pcOwner;
	delete pcButton;
}
