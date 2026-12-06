/*  LibosGuiTests' main(): Google Test's flags, then the tests with an
 *  os::Application in place (a View's Font needs one, and so the app
 *  server).  The application's loop is never run: the tests call the views
 *  directly, on this thread.
 */

#include <gtest/gtest.h>

#include <util/application.h>

int main( int argc, char **argv )
{
	::testing::InitGoogleTest( &argc, argv );

	// The constructor leaves the application locked; as in shutdown.cpp,
	// unlock it and delete it ourselves, since Run() never takes over
	os::Application *pcApp = new os::Application( "application/x-vnd.pyro-libos-guitests" );
	pcApp->Unlock();

	int nResult = RUN_ALL_TESTS();

	delete pcApp;
	return nResult;
}
