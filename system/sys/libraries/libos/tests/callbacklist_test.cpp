/*  os::CallbackList: handlers run in order; a handler can remove itself or
 *  another, add one, or delete the list's owner, while it runs.
 */

#include <gtest/gtest.h>

#include <util/callbacklist.h>

#include <stdexcept>
#include <string>

using namespace os;

TEST( CallbackList, RunsInOrderAndRemoves )
{
	CallbackList<int> cList;
	std::string cLog;

	cList.Add( [&]( int n ) { cLog += "a" + std::to_string( n ); } );
	HandlerId nB = cList.Add( [&]( int n ) { cLog += "b" + std::to_string( n ); } );
	cList( 1 );
	EXPECT_EQ( "a1b1", cLog );

	EXPECT_TRUE( cList.Remove( nB ) );
	EXPECT_FALSE( cList.Remove( nB ) );
	cList( 2 );
	EXPECT_EQ( "a1b1a2", cLog );
}

TEST( CallbackList, EmptyFunctionIsRefused )
{
	CallbackList<> cList;
	EXPECT_EQ( 0, cList.Add( CallbackList<>::Function() ) );
	EXPECT_TRUE( cList.IsEmpty() );
}

TEST( CallbackList, RemoveSelfAndAddDuringACall )
{
	CallbackList<> cList;
	int nFirst = 0, nAdded = 0;
	HandlerId nId = 0;

	nId = cList.Add( [&]() {
		nFirst++;
		cList.Remove( nId );
		cList.Add( [&]() { nAdded++; } );
	} );
	cList();
	EXPECT_EQ( 1, nFirst );
	EXPECT_EQ( 0, nAdded );	// added during the call: runs from the next one
	cList();
	EXPECT_EQ( 1, nFirst );
	EXPECT_EQ( 1, nAdded );
}

TEST( CallbackList, RemoveALaterHandlerDuringACall )
{
	CallbackList<> cList;
	int nLater = 0;
	HandlerId nLaterId = 0;

	cList.Add( [&]() { cList.Remove( nLaterId ); } );
	nLaterId = cList.Add( [&]() { nLater++; } );
	cList();
	EXPECT_EQ( 0, nLater );
}

TEST( CallbackList, OwnerDeletedDuringACall )
{
	struct Owner
	{
		CallbackList<> cClicked;
	};
	Owner* pcOwner = new Owner;
	int nRuns = 0;

	pcOwner->cClicked.Add( [&]() { nRuns++; delete pcOwner; } );
	pcOwner->cClicked.Add( [&]() { nRuns++; } );
	pcOwner->cClicked();
	EXPECT_EQ( 1, nRuns );
}

TEST( CallbackList, UsableAfterAHandlerThrows )
{
	CallbackList<> cList;
	int nRuns = 0;

	cList.Add( [&]() { nRuns++; throw std::runtime_error( "test" ); } );
	EXPECT_THROW( cList(), std::runtime_error );
	cList.Clear();
	EXPECT_TRUE( cList.IsEmpty() );
	cList.Add( [&]() { nRuns += 10; } );
	cList();
	EXPECT_EQ( 11, nRuns );
}
