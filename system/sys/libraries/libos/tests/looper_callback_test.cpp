/*  Looper callback timers (Handler::on_timer_tick(), after(), remove_timer(),
 *  Looper::AddTimer( Handler*, bigtime_t, bool, Callback )), Looper::Post(),
 *  and Looper::RemoveHandler() removing a handler's timers.  A real looper
 *  thread, no app server.
 */

#include <gtest/gtest.h>

#include <util/looper.h>
#include <util/handler.h>
#include <atheos/messages.h>
#include <atheos/threads.h>
#include <atheos/time.h>

#include <atomic>
#include <memory>
#include <vector>

using namespace os;

namespace
{

/* Wait up to nTimeout for bDone to become true */
template<typename F>
bool WaitFor( F bDone, bigtime_t nTimeout = 2000000 )
{
	bigtime_t nEnd = get_system_time() + nTimeout;
	while( !bDone() )
	{
		if( get_system_time() > nEnd )
			return false;
		snooze( 1000 );
	}
	return true;
}

/* A running looper, quit and joined at the end of the test */
class LooperTest : public ::testing::Test
{
protected:
	void SetUp()
	{
		m_pcLooper = new Looper( "looper_callback_test" );
		m_hThread = m_pcLooper->Run();
		ASSERT_GE( m_hThread, 0 );
	}
	void TearDown()
	{
		m_pcLooper->PostMessage( M_QUIT );
		wait_for_thread( m_hThread );	// the looper deletes itself
	}

	Looper* m_pcLooper;
	thread_id m_hThread;
};

TEST_F( LooperTest, AfterRunsOnceOnTheLooperThreadLocked )
{
	std::atomic<int> nRuns( 0 );
	std::atomic<bool> bRightThread( false );

	m_pcLooper->Lock();
	Handler::TimerId nId = m_pcLooper->after( 10000, [&]() {
		bRightThread = get_thread_id( NULL ) == m_hThread && m_pcLooper->GetLockingThread() == m_hThread;
		nRuns++;
	} );
	m_pcLooper->Unlock();

	EXPECT_GT( nId, 0 );
	EXPECT_TRUE( WaitFor( [&]() { return nRuns > 0; } ) );
	snooze( 100000 );
	EXPECT_EQ( 1, nRuns.load() );
	EXPECT_TRUE( bRightThread.load() );

	// It has fired, so there is nothing to remove
	m_pcLooper->Lock();
	EXPECT_FALSE( m_pcLooper->remove_timer( nId ) );
	m_pcLooper->Unlock();
}

TEST_F( LooperTest, RemoveTimerBeforeItFires )
{
	std::atomic<int> nRuns( 0 );

	m_pcLooper->Lock();
	Handler::TimerId nId = m_pcLooper->after( 200000, [&]() { nRuns++; } );
	EXPECT_TRUE( m_pcLooper->remove_timer( nId ) );
	m_pcLooper->Unlock();

	snooze( 400000 );
	EXPECT_EQ( 0, nRuns.load() );
}

TEST_F( LooperTest, RepeatingTimerRemovesItselfAndKeepsItsCaptures )
{
	std::atomic<int> nRuns( 0 );
	std::shared_ptr<int> pnCapture = std::make_shared<int>( 42 );
	std::weak_ptr<int> pnWatch = pnCapture;
	std::atomic<bool> bCaptureValid( true );
	Handler::TimerId nId = 0;

	m_pcLooper->Lock();
	nId = m_pcLooper->on_timer_tick( 5000, [&, pnCapture]() {
		if( ++nRuns == 3 )
		{
			m_pcLooper->remove_timer( nId );
			// The node and its copy of the lambda are gone; this call's copy isn't
			bCaptureValid = *pnCapture == 42;
		}
	} );
	m_pcLooper->Unlock();
	pnCapture.reset();

	EXPECT_TRUE( WaitFor( [&]() { return nRuns >= 3; } ) );
	snooze( 100000 );
	EXPECT_EQ( 3, nRuns.load() );
	EXPECT_TRUE( bCaptureValid.load() );
	EXPECT_TRUE( WaitFor( [&]() { return pnWatch.expired(); } ) );	// the lambda was destroyed
}

TEST_F( LooperTest, RemoveHandlerRemovesItsTimers )
{
	std::atomic<int> nLambda( 0 );

	class Ticker : public Handler
	{
	public:
		Ticker() : Handler( "ticker" ), m_nTicks( 0 ) {}
		void TimerTick( int ) { m_nTicks++; }
		std::atomic<int> m_nTicks;
	};
	Ticker* pcTicker = new Ticker;

	m_pcLooper->Lock();
	m_pcLooper->AddHandler( pcTicker );
	m_pcLooper->AddTimer( pcTicker, 1, 100000, true );	// the old kind
	pcTicker->after( 100000, [&]() { nLambda++; } );	// the new kind
	m_pcLooper->RemoveHandler( pcTicker );
	delete pcTicker;	// before this fix, the old timer then ticked freed memory
	m_pcLooper->Unlock();

	snooze( 300000 );
	EXPECT_EQ( 0, nLambda.load() );
}

TEST_F( LooperTest, OldTimersStillWork )
{
	class Ticker : public Handler
	{
	public:
		Ticker() : Handler( "ticker" ), m_nTicks( 0 ) {}
		void TimerTick( int nID ) { if( nID == 7 ) m_nTicks++; }
		std::atomic<int> m_nTicks;
	};
	Ticker* pcTicker = new Ticker;

	m_pcLooper->Lock();
	m_pcLooper->AddHandler( pcTicker );
	m_pcLooper->AddTimer( pcTicker, 7, 10000, true );
	m_pcLooper->Unlock();

	EXPECT_TRUE( WaitFor( [&]() { return pcTicker->m_nTicks > 0; } ) );

	m_pcLooper->Lock();
	m_pcLooper->RemoveHandler( pcTicker );
	delete pcTicker;
	m_pcLooper->Unlock();
}

TEST_F( LooperTest, UnattachedHandlerGetsNoTimer )
{
	Handler cLoose( "loose" );
	EXPECT_LT( cLoose.after( 1000, []() {} ), 0 );
	EXPECT_LT( cLoose.on_timer_tick( 1000, []() {} ), 0 );
	EXPECT_FALSE( cLoose.remove_timer( 1 ) );
}

TEST_F( LooperTest, PostRunsInOrderOnTheLooperThreadLocked )
{
	std::vector<int> cOrder;
	std::atomic<int> nDone( 0 );
	std::atomic<bool> bRightThread( true );

	for( int i = 0; i < 50; ++i )
	{
		EXPECT_EQ( 0, m_pcLooper->Post( [&, i]() {
			if( get_thread_id( NULL ) != m_hThread || m_pcLooper->GetLockingThread() != m_hThread )
				bRightThread = false;
			cOrder.push_back( i );
			nDone++;
		} ) );
	}

	EXPECT_TRUE( WaitFor( [&]() { return nDone == 50; } ) );
	EXPECT_TRUE( bRightThread.load() );
	ASSERT_EQ( 50u, cOrder.size() );
	for( int i = 0; i < 50; ++i )
		EXPECT_EQ( i, cOrder[i] );
}

TEST_F( LooperTest, PostFromATimerAndATimerFromAPost )
{
	std::atomic<int> nStep( 0 );

	m_pcLooper->Post( [&]() {
		nStep = 1;
		m_pcLooper->after( 5000, [&]() {
			nStep = 2;
			m_pcLooper->Post( [&]() { nStep = 3; } );
		} );
	} );

	EXPECT_TRUE( WaitFor( [&]() { return nStep == 3; } ) );
}

TEST_F( LooperTest, EmptyCallbacksAreRefused )
{
	EXPECT_LT( m_pcLooper->Post( Looper::Callback() ), 0 );
	m_pcLooper->Lock();
	EXPECT_LT( m_pcLooper->after( 1000, Looper::Callback() ), 0 );
	m_pcLooper->Unlock();
}

}
