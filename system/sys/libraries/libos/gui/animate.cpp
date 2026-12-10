/*  libos - os::animate, animations of views and values
 *  Copyright (C) 2026 The Pyro developers
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 *
 *  This library is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 *  Library General Public License for more details.
 */

// The one file built with C++17: tweeny (thirdparty/tweeny) needs it.

#include <gui/animate.h>
#include <gui/view.h>
#include <gui/window.h>
#include <util/looper.h>
#include <util/locker.h>
#include <graphics/colour.h>
#include <graphics/controllook.h>
#include <util/appserverconfig.h>
#include <atheos/time.h>
#include <atheos/threads.h>

#include <tweeny/tweeny.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <optional>

using namespace os;

namespace
{

// A tween runs over this many frames for a whole run: seek()ing to a
// fraction of it is precise to 1/10000
const uint32_t FRAMES = 10000U;

const double PI = 3.14159265358979323846;

// One of tweeny's easings, by our name
template <typename T>
T ease_value( ease::type eEase, float p, T a, T b )
{
	namespace e = tweeny::easing;
	switch( eEase )
	{
		case ease::linear:			return e::linear( p, a, b );
		case ease::in_quad:			return e::quadraticIn( p, a, b );
		case ease::out_quad:		return e::quadraticOut( p, a, b );
		case ease::in_out_quad:		return e::quadraticInOut( p, a, b );
		case ease::in_cubic:		return e::cubicIn( p, a, b );
		case ease::out_cubic:		return e::cubicOut( p, a, b );
		case ease::in_out_cubic:	return e::cubicInOut( p, a, b );
		case ease::in_quart:		return e::quarticIn( p, a, b );
		case ease::out_quart:		return e::quarticOut( p, a, b );
		case ease::in_out_quart:	return e::quarticInOut( p, a, b );
		case ease::in_quint:		return e::quinticIn( p, a, b );
		case ease::out_quint:		return e::quinticOut( p, a, b );
		case ease::in_out_quint:	return e::quinticInOut( p, a, b );
		case ease::in_sine:			return e::sinusoidalIn( p, a, b );
		case ease::out_sine:		return e::sinusoidalOut( p, a, b );
		case ease::in_out_sine:		return e::sinusoidalInOut( p, a, b );
		case ease::in_expo:			return e::exponentialIn( p, a, b );
		case ease::out_expo:		return e::exponentialOut( p, a, b );
		case ease::in_out_expo:		return e::exponentialInOut( p, a, b );
		case ease::in_circ:			return e::circularIn( p, a, b );
		case ease::out_circ:		return e::circularOut( p, a, b );
		case ease::in_out_circ:		return e::circularInOut( p, a, b );
		case ease::in_back:			return e::backIn( p, a, b );
		case ease::out_back:		return e::backOut( p, a, b );
		case ease::in_out_back:		return e::backInOut( p, a, b );
		case ease::in_elastic:		return e::elasticIn( p, a, b );
		case ease::out_elastic:		return e::elasticOut( p, a, b );
		case ease::in_out_elastic:	return e::elasticInOut( p, a, b );
		case ease::in_bounce:		return e::bounceIn( p, a, b );
		case ease::out_bounce:		return e::bounceOut( p, a, b );
		case ease::in_out_bounce:	return e::bounceInOut( p, a, b );
		case ease::step:			return p < 1.0f ? a : b;
		default:					return e::linear( p, a, b );
	}
}

// From one set of values to another, by a tweeny tween made for the
// curve when it is first needed (the curve can be set after the values)
template <typename... T>
class Lerp
{
public:
	typedef tweeny::tween<T...> tween_t;
	typedef typename tween_t::tween_value_t value_t;

	Lerp( std::tuple<T...> cFrom, std::tuple<T...> cTo ) : m_cFrom( cFrom ), m_cTo( cTo ) {}

	value_t At( float p, ease::type eEase )
	{
		if( !m_cTween || m_eBuilt != eEase )
		{
			auto fnEase = [eEase]( float vPos, auto a, auto b ) { return ease_value( eEase, vPos, a, b ); };
			m_cTween.emplace( std::apply( []( auto... v ) { return tweeny::from( v... ); }, m_cFrom )
				.to( std::get<T>( m_cTo )... ).via( fnEase ).during( FRAMES ).build() );
			m_eBuilt = eEase;
		}
		p = std::max( 0.0f, std::min( 1.0f, p ) );
		return m_cTween->peek( uint32_t( p * float( FRAMES ) + 0.5f ) );
	}

private:
	std::tuple<T...> m_cFrom;
	std::tuple<T...> m_cTo;
	std::optional<tween_t> m_cTween;
	ease::type m_eBuilt = ease::linear;
};

// tweeny wants distinct types per std::get<T>: these hold one type each
template <typename T>
class Lerp1
{
public:
	Lerp1( T a, T b ) : m_cLerp( std::make_tuple( a ), std::make_tuple( b ) ) {}
	T At( float p, ease::type e ) { return m_cLerp.At( p, e ); }
private:
	Lerp<T> m_cLerp;
};

class Lerp4
{
public:
	Lerp4( double a0, double a1, double a2, double a3, double b0, double b1, double b2, double b3 )
		: m_c0( a0, b0 ), m_c1( a1, b1 ), m_c2( a2, b2 ), m_c3( a3, b3 ) {}
	void At( float p, ease::type e, double* v )
	{
		v[0] = m_c0.At( p, e );
		v[1] = m_c1.At( p, e );
		v[2] = m_c2.At( p, e );
		v[3] = m_c3.At( p, e );
	}
private:
	Lerp1<double> m_c0, m_c1, m_c2, m_c3;
};

int look_duration( animation_kind eKind )
{
	graphics::ControlLook* pcLook = graphics::ControlLook::Get();
	return pcLook != NULL ? std::max( 0, pcLook->GetAnimationDuration( eKind ) ) : 200;
}

ease::type look_ease( animation_kind eKind )
{
	graphics::ControlLook* pcLook = graphics::ControlLook::Get();
	return pcLook != NULL ? pcLook->GetAnimationEase( eKind ) : ease::out_cubic;
}

// The motion setting: the appserver's, read when first needed and again
// after the appearance settings change, unless set_motion() set it here
motion g_eMotion = motion::full;
bool g_bMotionKnown = false;
bool g_bMotionSet = false;

// What motion::reduced keeps: fades, and the controls' state changes,
// which are fades too (colour and opacity only)
bool is_fade( int nKind )
{
	return nKind == ANIM_FADE || ( nKind >= ANIM_HOVER_IN && nKind <= ANIM_ENABLE );
}

}	// namespace

motion os::get_motion()
{
	if( g_bMotionSet || g_bMotionKnown )
		return g_eMotion;
	motion eMotion = motion::full;
	try
	{
		AppserverConfig cConfig;
		const int nMotion = cConfig.GetMotion();
		eMotion = nMotion == 2 ? motion::off : nMotion == 1 ? motion::reduced : motion::full;
	}
	catch( ... )
	{
		// No appserver to ask: everything moves
	}
	if( !g_bMotionSet )
	{
		g_eMotion = eMotion;
		g_bMotionKnown = true;
	}
	return g_eMotion;
}

void os::set_motion( motion eMotion )
{
	g_eMotion = eMotion;
	g_bMotionSet = true;
}

void os::set_motion_from_settings()
{
	g_bMotionSet = false;
	g_bMotionKnown = false;
}

void os_priv::animations_settings_changed()
{
	if( !g_bMotionSet )
		g_bMotionKnown = false;
}

float ease::apply( type eEase, float t )
{
	t = std::max( 0.0f, std::min( 1.0f, t ) );
	if( t <= 0.0f )
		return 0.0f;
	if( t >= 1.0f )
		return 1.0f;
	return ease_value( eEase, t, 0.0f, 1.0f );
}

// ---------------------------------------------------------------------------
// The parts
// ---------------------------------------------------------------------------

namespace
{

// One thing an animation changes, from 0 (its start) to 1 (its end)
struct Track
{
	std::function<void()> fnBegin;		// Reads where it starts from
	std::function<void( float, ease::type )> fnApply;	// p (0 to 1, not eased)
	std::function<void()> fnEnd;		// After its end, at 1
	std::function<void()> fnRestore;	// Undoes a prime
	ease::type eEase = ease::out_cubic;
	int nLookMs = -1;					// Its length from the look; -1: no kind
	int nKind = -1;						// Its animation_kind; -1: none
	bool bEntrance = false;				// Shown at its start at once (primed)
	bool bBegun = false;
	bool bPrimed = false;
	bool bEnded = false;
};

}	// namespace

class Animator::Private
{
public:
	Looper* pcLooper = NULL;
	int32 nTimer = -1;		// One-shot: each tick sets the next
	bigtime_t nLastCPU = -1;	// The looper thread's run time at the last tick
	std::vector<std::shared_ptr<Animation::Private>> cRoots;
	bigtime_t nNow = 0;
	bool bHaveNow = false;

	void Register( std::shared_ptr<Animation::Private> pcRoot );
	void Unregister( Animation::Private* pcRoot );
	void EnsureTimer();
	void Tick();
	void Advance( bigtime_t nNow );
	bool IsBusy() const;
};

namespace
{

// Every clock, for animations_view_gone(), and the loopers' clocks
Locker g_cLock( "os::animate" );
std::vector<Animator::Private*> g_cClocks;
std::map<Looper*, Animator*> g_cLooperClocks;
int g_nRunning = 0;		// Roots on clocks: none, and a dying view has nothing to do

}	// namespace

class Animation::Private : public std::enable_shared_from_this<Animation::Private>
{
public:
	enum Kind { LEAF, SEQUENCE, PARALLEL };

	Kind eKind = LEAF;
	Animator::Private* pcClock = NULL;	// The clock it is on: roots only
	Private* pcParent = NULL;
	bool bImmediate = false;			// No clock: it ends as it is made
	bool bForce = false;				// Moves whatever the motion setting
	Animator::Private* pcWanted = NULL;	// Its clock, if motion were on
	View* pcView = NULL;				// animate( pcView )
	std::vector<View*> cOwners;			// Cancelled with any of these
	std::vector<Track> cTracks;
	std::vector<std::shared_ptr<Private>> cParts;

	int nOver = -1;
	ease::type eEase = ease::out_cubic;
	bool bEaseSet = false;
	double vDelay = 0.0;
	int nRepeat = 1;
	bool bYoyo = false;
	std::vector<std::function<void()>> cThen;
	size_t nFired = 0;

	bool bStarted = false;
	bool bDone = false;
	bool bCancelled = false;
	bool bPaused = false;
	bigtime_t nStart = 0;
	bigtime_t nPausedAt = 0;
	bool bSettled = false;
	long nCycle = -1;

	~Private()
	{
		if( bImmediate && !bDone && !bCancelled && pcParent == NULL )
			Settle();
	}

	bool HasKinds() const
	{
		for( const Track& t : cTracks )
			if( t.nLookMs >= 0 )
				return true;
		return false;
	}

	motion Motion() const
	{
		return bForce ? motion::full : get_motion();
	}

	// With motion::reduced, all but fades jump to their ends
	bool Jumps( const Track& t ) const
	{
		return !is_fade( t.nKind ) && Motion() == motion::reduced;
	}

	// One run, in milliseconds
	double RunLength() const
	{
		if( eKind == LEAF )
		{
			const motion eMotion = Motion();
			if( eMotion == motion::off )
				return 0.0;
			double vLength = 200.0;
			if( nOver >= 0 )
				vLength = nOver;
			else if( HasKinds() )
			{
				int nMax = 0;
				for( const Track& t : cTracks )
					nMax = std::max( nMax, t.nLookMs );
				vLength = nMax;
			}
			if( eMotion == motion::reduced )
			{
				bool bFade = false;
				for( const Track& t : cTracks )
					bFade = bFade || !Jumps( t );
				return bFade ? std::min( vLength, double( REDUCED_FADE ) ) : 0.0;
			}
			return vLength;
		}
		double vLength = 0.0;
		for( const auto& pcPart : cParts )
		{
			const double vPart = pcPart->Total();
			vLength = eKind == SEQUENCE ? vLength + vPart : std::max( vLength, vPart );
		}
		return vLength;
	}

	double Total() const
	{
		const double vRun = RunLength();
		if( nRepeat == Animation::FOREVER )
			return vRun > 0.0 ? std::numeric_limits<double>::infinity() : vDelay;
		return vDelay + vRun * std::max( 1, nRepeat );
	}

	ease::type EaseFor( const Track& t ) const
	{
		return bEaseSet ? eEase : t.eEase;
	}

	// Where a run ends: back at its start when it went there and back an
	// even number of times
	float EndPosition() const
	{
		return ( bYoyo && nRepeat != Animation::FOREVER && nRepeat % 2 == 0 ) ? 0.0f : 1.0f;
	}

	void ApplyLeaf( float p )
	{
		for( Track& t : cTracks )
		{
			if( !t.bBegun )
			{
				if( t.fnBegin )
					t.fnBegin();
				t.bBegun = true;
			}
			if( t.fnApply )
				t.fnApply( Jumps( t ) ? EndPosition() : p, EaseFor( t ) );
		}
	}

	void EndTracks( float p )
	{
		for( Track& t : cTracks )
		{
			if( p >= 1.0f && t.fnEnd && !t.bEnded )
				t.fnEnd();
			t.bEnded = true;
		}
	}

	void Unsettle()
	{
		bSettled = false;
		for( auto& pcPart : cParts )
			pcPart->Unsettle();
	}

	// Show the animation at t, milliseconds from its start
	void Evaluate( double t );

	void ApplyComposite( double c, bool bEnd )
	{
		double vOffset = 0.0;
		for( auto& pcPart : cParts )
		{
			const double vTotal = pcPart->Total();
			if( eKind == PARALLEL )
				pcPart->Evaluate( bEnd ? vTotal : std::min( c, vTotal ) );
			else
			{
				if( bEnd || c >= vOffset )
					pcPart->Evaluate( bEnd ? vTotal : std::min( c - vOffset, vTotal ) );
				vOffset += vTotal;
			}
		}
	}

	void FireThen()
	{
		while( nFired < cThen.size() )
		{
			std::function<void()> fn = cThen[nFired++];
			if( fn )
				fn();
		}
	}

	// Show its start now, for presets that would otherwise show their
	// end state for a frame before they start
	void Prime( Track& t )
	{
		if( t.bBegun || bImmediate || Jumps( t ) )
			return;
		if( t.fnBegin )
			t.fnBegin();
		t.bBegun = true;
		t.bPrimed = true;
		if( t.fnApply )
			t.fnApply( 0.0f, EaseFor( t ) );
	}

	void Unprime()
	{
		for( Track& t : cTracks )
		{
			if( !t.bPrimed )
				continue;
			if( t.fnRestore )
				t.fnRestore();
			t.bPrimed = false;
			t.bBegun = false;
		}
		for( auto& pcPart : cParts )
			pcPart->Unprime();
	}

	// To its end at once, for an animation with no clock
	void Settle()
	{
		if( bCancelled )
			return;
		for( auto& pcPart : cParts )
			pcPart->Settle();
		for( Track& t : cTracks )
		{
			if( t.bEnded )
				continue;
			if( !t.bBegun )
			{
				if( t.fnBegin )
					t.fnBegin();
				t.bBegun = true;
			}
			const float vEnd = EndPosition();
			if( t.fnApply )
				t.fnApply( vEnd, EaseFor( t ) );
			if( vEnd >= 1.0f && t.fnEnd )
				t.fnEnd();
			t.bEnded = true;
		}
		bDone = true;
		bSettled = true;
		FireThen();
	}

	// After each call in a chain: an animation with no clock ends now
	void Chained()
	{
		if( bImmediate && pcParent == NULL )
			Settle();
	}

	void AddOwner( View* pcView )
	{
		if( pcView != NULL && std::find( cOwners.begin(), cOwners.end(), pcView ) == cOwners.end() )
			cOwners.push_back( pcView );
	}

	bool OwnedBy( View* pcView ) const
	{
		return std::find( cOwners.begin(), cOwners.end(), pcView ) != cOwners.end();
	}

	void Cancel()
	{
		if( bCancelled || bDone )
			return;
		bCancelled = true;
		if( pcClock != NULL )
			pcClock->Unregister( this );
	}

	void Finish();

	void Track_( Track&& t, bool bPrime )
	{
		cTracks.push_back( std::move( t ) );
		if( bPrime && cTracks.back().bEntrance && pcParent == NULL )
			Prime( cTracks.back() );
	}
};

void Animation::Private::Evaluate( double t )
{
	if( bCancelled )
		return;
	if( t < vDelay && t < Total() )
		return;
	const double vRun = RunLength();
	const double r = t - vDelay;
	bool bEnd = false;
	float p = 0.0f;
	if( vRun <= 0.0 )
		bEnd = true;
	else
	{
		const long k = long( std::floor( r / vRun ) );
		if( nRepeat != Animation::FOREVER && k >= nRepeat )
			bEnd = true;
		else
		{
			double vFrac = ( r - double( k ) * vRun ) / vRun;
			if( bYoyo && ( k & 1 ) )
				vFrac = 1.0 - vFrac;
			p = float( vFrac );
			if( k != nCycle )
			{
				// A new run: the parts run again
				nCycle = k;
				for( auto& pcPart : cParts )
					pcPart->Unsettle();
			}
		}
	}
	if( bEnd )
	{
		if( bSettled )
			return;
		const float vEnd = EndPosition();
		if( eKind == LEAF )
			ApplyLeaf( vEnd );
		else
			ApplyComposite( vEnd * vRun, vEnd >= 1.0f );
		EndTracks( vEnd );
		bSettled = true;
		if( pcParent != NULL )
			FireThen();
		return;
	}
	bSettled = false;
	if( eKind == LEAF )
		ApplyLeaf( p );
	else
		ApplyComposite( p * vRun, false );
}

void Animation::Private::Finish()
{
	if( bCancelled || bDone )
		return;
	if( pcParent != NULL )
	{
		// A part: its end now, and the whole leaves it alone
		Evaluate( std::isinf( Total() ) ? vDelay : Total() );
		bCancelled = true;
		return;
	}
	if( std::isinf( Total() ) )
	{
		Cancel();
		return;
	}
	bSettled = false;
	Evaluate( Total() );
	bDone = true;
	if( pcClock != NULL )
		pcClock->Unregister( this );
	FireThen();
}

// ---------------------------------------------------------------------------
// The clock
// ---------------------------------------------------------------------------

namespace os
{
struct AnimatorAccess
{
	static Animator::Private* Get( Animator* pcClock ) { return pcClock != NULL ? pcClock->m : NULL; }
	static Animator* Make( Looper* pcLooper ) { return new Animator( pcLooper ); }
};
}

const bigtime_t Animator::TICK = 16000;

void Animator::Private::Register( std::shared_ptr<Animation::Private> pcRoot )
{
	g_cLock.Lock();
	pcRoot->pcClock = this;
	cRoots.push_back( pcRoot );
	++g_nRunning;
	g_cLock.Unlock();
	EnsureTimer();
}

void Animator::Private::Unregister( Animation::Private* pcRoot )
{
	g_cLock.Lock();
	for( size_t i = 0; i < cRoots.size(); ++i )
	{
		if( cRoots[i].get() == pcRoot )
		{
			cRoots.erase( cRoots.begin() + i );
			--g_nRunning;
			break;
		}
	}
	pcRoot->pcClock = NULL;
	g_cLock.Unlock();
}

void Animator::Private::EnsureTimer()
{
	if( pcLooper == NULL || nTimer >= 0 || !IsBusy() )
		return;
	if( get_thread_id( NULL ) != pcLooper->GetThread() && pcLooper->GetLockingThread() != get_thread_id( NULL ) )
	{
		// Not its thread: the looper starts the timer itself
		Animator::Private* pcThis = this;
		pcLooper->Post( [pcThis]() { pcThis->EnsureTimer(); } );
		return;
	}
	nLastCPU = -1;
	nTimer = pcLooper->AddTimer( pcLooper, Animator::TICK, true, [this]() { Tick(); } );
}

// The looper thread's run time so far, -1 if the kernel won't say
static bigtime_t thread_run_time()
{
	thread_info sInfo;
	if( get_thread_info( get_thread_id( NULL ), &sInfo ) != 0 )
		return -1;
	return sInfo.ti_real_time;
}

/* A frame: the next one comes a TICK later, or later still when frames cost
 * more than half of that.  The cost is the looper thread's run time since
 * the last tick (the paints, everything else it did) and the wait for the
 * appserver to finish drawing the last frame.  A window thread runs above
 * normal threads, so without this a frame that takes longer than a TICK to
 * draw (a slow machine, an emulator, many views moving) would leave nothing
 * for them: no shell, no clock. */
void Animator::Private::Tick()
{
	nTimer = -1;		// It has fired
	Window* pcWindow = dynamic_cast<Window*>( pcLooper );
	bigtime_t nCost = 0;
	const bigtime_t nWait = get_system_time();
	if( pcWindow != NULL )
		pcWindow->Sync();
	nCost += get_system_time() - nWait;
	const bigtime_t nCPU = thread_run_time();
	if( nCPU >= 0 && nLastCPU >= 0 )
		nCost += nCPU - nLastCPU;
	nLastCPU = nCPU;

	Advance( get_system_time() );
	if( pcWindow != NULL )
		pcWindow->Flush();
	if( IsBusy() && nTimer < 0 )
	{
		const bigtime_t nDelay = std::max( bigtime_t( Animator::TICK ), std::min( bigtime_t( 250000 ), nCost * 2 ) );
		nTimer = pcLooper->AddTimer( pcLooper, nDelay, true, [this]() { Tick(); } );
	}
}

bool Animator::Private::IsBusy() const
{
	for( const auto& pcRoot : cRoots )
		if( !pcRoot->bPaused && !pcRoot->bCancelled && !pcRoot->bDone )
			return true;
	return false;
}

void Animator::Private::Advance( bigtime_t nTime )
{
	nNow = nTime;
	bHaveNow = true;
	g_cLock.Lock();
	std::vector<std::shared_ptr<Animation::Private>> cNow = cRoots;
	g_cLock.Unlock();
	for( auto& pcRoot : cNow )
	{
		if( pcRoot->bCancelled || pcRoot->bDone || pcRoot->bPaused || pcRoot->pcClock != this )
			continue;
		if( !pcRoot->bStarted )
		{
			pcRoot->nStart = nTime;
			pcRoot->bStarted = true;
		}
		const double t = double( nTime - pcRoot->nStart ) / 1000.0;
		const double vTotal = pcRoot->Total();
		if( t >= vTotal )
		{
			pcRoot->Evaluate( vTotal );
			if( pcRoot->bCancelled )	// A setter cancelled it
				continue;
			pcRoot->bDone = true;
			Unregister( pcRoot.get() );
			pcRoot->FireThen();
		}
		else
			pcRoot->Evaluate( t );
	}
}

Animator::Animator()
{
	m = new Private;
	g_cLock.Lock();
	g_cClocks.push_back( m );
	g_cLock.Unlock();
}

Animator::Animator( Looper* pcLooper )
{
	m = new Private;
	m->pcLooper = pcLooper;
	g_cLock.Lock();
	g_cClocks.push_back( m );
	g_cLock.Unlock();
}

Animator::~Animator()
{
	g_cLock.Lock();
	for( auto& pcRoot : m->cRoots )
	{
		pcRoot->bCancelled = true;
		pcRoot->pcClock = NULL;
		--g_nRunning;
	}
	m->cRoots.clear();
	g_cClocks.erase( std::remove( g_cClocks.begin(), g_cClocks.end(), m ), g_cClocks.end() );
	g_cLock.Unlock();
	delete m;
}

Animator* Animator::ForLooper( Looper* pcLooper )
{
	if( pcLooper == NULL )
		return NULL;
	AutoLocker cLock( &g_cLock );
	auto i = g_cLooperClocks.find( pcLooper );
	if( i != g_cLooperClocks.end() )
		return i->second;
	Animator* pcClock = AnimatorAccess::Make( pcLooper );
	g_cLooperClocks[pcLooper] = pcClock;
	return pcClock;
}

void Animator::Advance( bigtime_t nNow )
{
	m->Advance( nNow );
}

bool Animator::IsBusy() const
{
	return m->IsBusy();
}

int Animator::GetCount() const
{
	int n = 0;
	for( const auto& pcRoot : m->cRoots )
		if( !pcRoot->bCancelled && !pcRoot->bDone )
			++n;
	return n;
}

void os_priv::animations_view_gone( View* pcView )
{
	AutoLocker cLock( &g_cLock );
	if( g_nRunning == 0 )
		return;
	for( Animator::Private* pcClock : g_cClocks )
	{
		for( size_t i = 0; i < pcClock->cRoots.size(); )
		{
			Animation::Private* pcRoot = pcClock->cRoots[i].get();
			if( pcRoot->OwnedBy( pcView ) )
			{
				pcRoot->bCancelled = true;
				pcRoot->pcClock = NULL;
				pcClock->cRoots.erase( pcClock->cRoots.begin() + i );
				--g_nRunning;
				continue;
			}
			++i;
		}
	}
}

void os_priv::animations_looper_gone( Looper* pcLooper )
{
	Animator* pcClock = NULL;
	g_cLock.Lock();
	auto i = g_cLooperClocks.find( pcLooper );
	if( i != g_cLooperClocks.end() )
	{
		pcClock = i->second;
		g_cLooperClocks.erase( i );
	}
	g_cLock.Unlock();
	if( pcClock != NULL )
	{
		AnimatorAccess::Get( pcClock )->nTimer = -1;	// The looper takes its timers with it
		delete pcClock;
	}
}

// ---------------------------------------------------------------------------
// Making them
// ---------------------------------------------------------------------------

namespace
{

// The clock for an animation made now: the view's window's, else this
// thread's looper's, else none
Animator::Private* clock_for( View* pcView )
{
	Looper* pcLooper = NULL;
	if( pcView != NULL )
		pcLooper = pcView->GetLooper();
	else
		pcLooper = Looper::GetLooperForThread( get_thread_id( NULL ) );
	Animator* pcClock = Animator::ForLooper( pcLooper );
	return AnimatorAccess::Get( pcClock );
}

}	// namespace

Animation::Animation()
{
}

Animation::Animation( std::shared_ptr<Private> pcPrivate ) : m( pcPrivate )
{
}

static std::shared_ptr<Animation::Private> make_root( View* pcView )
{
	auto pcNode = std::make_shared<Animation::Private>();
	pcNode->pcView = pcView;
	pcNode->AddOwner( pcView );
	Animator::Private* pcClock = clock_for( pcView );
	if( pcView != NULL && pcView->GetWindow() == NULL )
		pcClock = NULL;
	pcNode->pcWanted = pcClock;
	if( pcClock == NULL || get_motion() == motion::off )
		pcNode->bImmediate = true;	// No timer, no tick: over by the end of the statement
	else
		pcClock->Register( pcNode );
	return pcNode;
}

Animation os::animate( View* pcView )
{
	return Animation( make_root( pcView ) );
}

static std::shared_ptr<Animation::Private> value_animation( std::function<void( float, ease::type )> fnApply )
{
	auto pcNode = make_root( NULL );
	Track t;
	t.fnApply = fnApply;
	pcNode->cTracks.push_back( std::move( t ) );
	return pcNode;
}

Animation os::animate( float vFrom, float vTo, std::function<void( float )> fnSetter )
{
	auto pcLerp = std::make_shared<Lerp1<float>>( vFrom, vTo );
	return Animation( value_animation( [pcLerp, fnSetter]( float p, ease::type e ) {
		if( fnSetter )
			fnSetter( pcLerp->At( p, e ) );
	} ) );
}

Animation os::animate( double vFrom, double vTo, std::function<void( double )> fnSetter )
{
	auto pcLerp = std::make_shared<Lerp1<double>>( vFrom, vTo );
	return Animation( value_animation( [pcLerp, fnSetter]( float p, ease::type e ) {
		if( fnSetter )
			fnSetter( pcLerp->At( p, e ) );
	} ) );
}

Animation os::animate( const Point& cFrom, const Point& cTo, std::function<void( const Point& )> fnSetter )
{
	auto pcX = std::make_shared<Lerp1<float>>( cFrom.x, cTo.x );
	auto pcY = std::make_shared<Lerp1<float>>( cFrom.y, cTo.y );
	return Animation( value_animation( [pcX, pcY, fnSetter]( float p, ease::type e ) {
		if( fnSetter )
			fnSetter( Point( pcX->At( p, e ), pcY->At( p, e ) ) );
	} ) );
}

Animation os::animate( const Rect& cFrom, const Rect& cTo, std::function<void( const Rect& )> fnSetter )
{
	auto pcLerp = std::make_shared<Lerp4>( cFrom.left, cFrom.top, cFrom.right, cFrom.bottom, cTo.left, cTo.top, cTo.right, cTo.bottom );
	return Animation( value_animation( [pcLerp, fnSetter]( float p, ease::type e ) {
		double v[4];
		pcLerp->At( p, e, v );
		if( fnSetter )
			fnSetter( Rect( float( v[0] ), float( v[1] ), float( v[2] ), float( v[3] ) ) );
	} ) );
}

Animation os::animate( const graphics::Colour& cFrom, const graphics::Colour& cTo, std::function<void( const graphics::Colour& )> fnSetter )
{
	auto pcLerp = std::make_shared<Lerp4>( cFrom.m_nRed, cFrom.m_nGreen, cFrom.m_nBlue, cFrom.m_nAlpha, cTo.m_nRed, cTo.m_nGreen, cTo.m_nBlue, cTo.m_nAlpha );
	return Animation( value_animation( [pcLerp, fnSetter]( float p, ease::type e ) {
		double v[4];
		pcLerp->At( p, e, v );
		if( fnSetter )
			fnSetter( graphics::Colour( v[0], v[1], v[2], v[3] ) );
	} ) );
}

static std::shared_ptr<Animation::Private> composite( Animation::Private::Kind eKind, std::vector<std::shared_ptr<Animation::Private>> cNodes )
{
	auto pcNode = std::make_shared<Animation::Private>();
	pcNode->eKind = eKind;
	Animator::Private* pcClock = NULL;
	bool bAllImmediate = !cNodes.empty();
	bool bForce = false;
	for( size_t i = 0; i < cNodes.size(); ++i )
	{
		auto& pcPart = cNodes[i];
		if( pcPart->pcClock != NULL )
		{
			if( pcClock == NULL )
				pcClock = pcPart->pcClock;
			pcPart->pcClock->Unregister( pcPart.get() );
		}
		if( !pcPart->bImmediate )
			bAllImmediate = false;
		bForce = bForce || pcPart->bForce;
		// A later part of a sequence starts when its turn comes
		if( eKind == Animation::Private::SEQUENCE && i > 0 )
			pcPart->Unprime();
		pcPart->pcParent = pcNode.get();
		for( View* pcOwner : pcPart->cOwners )
			pcNode->AddOwner( pcOwner );
		pcNode->cParts.push_back( pcPart );
	}
	if( pcClock == NULL && !bAllImmediate )
		pcClock = clock_for( NULL );
	pcNode->bForce = bForce;
	pcNode->pcWanted = pcClock;
	if( pcClock == NULL || ( get_motion() == motion::off && !bForce ) )
	{
		pcNode->bImmediate = true;
		pcNode->Settle();
	}
	else
		pcClock->Register( pcNode );
	return pcNode;
}

Animation os::sequence( const std::vector<Animation>& cParts )
{
	std::vector<std::shared_ptr<Animation::Private>> cNodes;
	for( const Animation& a : cParts )
		if( a.m && !a.m->bCancelled )
			cNodes.push_back( a.m );
	return Animation( composite( Animation::Private::SEQUENCE, cNodes ) );
}

Animation os::parallel( const std::vector<Animation>& cParts )
{
	std::vector<std::shared_ptr<Animation::Private>> cNodes;
	for( const Animation& a : cParts )
		if( a.m && !a.m->bCancelled )
			cNodes.push_back( a.m );
	return Animation( composite( Animation::Private::PARALLEL, cNodes ) );
}

Animation os::crossfade( View* pcOld, View* pcNew )
{
	return parallel( { animate( pcOld ).fade_out(), animate( pcNew ).fade_in() } );
}

Animation os::stagger( const std::vector<View*>& cViews, int nStep, std::function<void( Animation& )> fnEach )
{
	std::vector<Animation> cParts;
	for( size_t i = 0; i < cViews.size(); ++i )
	{
		Animation a = animate( cViews[i] );
		a.delay( int( i ) * nStep );
		if( fnEach )
			fnEach( a );
		cParts.push_back( a );
	}
	return parallel( cParts );
}

// ---------------------------------------------------------------------------
// How
// ---------------------------------------------------------------------------

Animation& Animation::over( int nMilliseconds )
{
	if( m )
	{
		m->nOver = std::max( 0, nMilliseconds );
		m->Chained();
	}
	return *this;
}

Animation& Animation::ease( ease::type eEase )
{
	if( m )
	{
		m->eEase = eEase;
		m->bEaseSet = true;
		m->Chained();
	}
	return *this;
}

Animation& Animation::delay( int nMilliseconds )
{
	if( m )
	{
		m->vDelay = std::max( 0, nMilliseconds );
		m->Chained();
	}
	return *this;
}

Animation& Animation::repeat( int nTimes )
{
	if( m )
	{
		m->nRepeat = nTimes == FOREVER ? FOREVER : std::max( 1, nTimes );
		m->Chained();
	}
	return *this;
}

Animation& Animation::yoyo( bool bYoyo )
{
	if( m )
	{
		m->bYoyo = bYoyo;
		m->Chained();
	}
	return *this;
}

Animation& Animation::then( std::function<void()> fnDone )
{
	if( m )
	{
		m->cThen.push_back( fnDone );
		if( m->bDone && !m->bCancelled )
			m->FireThen();
		else
			m->Chained();
	}
	return *this;
}

Animation& Animation::on( Animator* pcAnimator )
{
	if( !m || m->pcParent != NULL || m->bDone || m->bCancelled )
		return *this;
	if( m->pcClock != NULL )
		m->pcClock->Unregister( m.get() );
	if( pcAnimator == NULL )
	{
		m->bImmediate = true;
		m->Chained();
		return *this;
	}
	m->pcWanted = pcAnimator->m;
	if( get_motion() == motion::off && !m->bForce )
	{
		// It ends at the next call in the chain, or the end of the
		// statement: force() can still come next
		m->bImmediate = true;
		return *this;
	}
	m->bImmediate = false;
	m->pcClock = NULL;
	pcAnimator->m->Register( m );
	return *this;
}

Animation& Animation::kind( animation_kind eKind )
{
	if( m )
	{
		for( Track& t : m->cTracks )
		{
			if( t.nKind >= 0 )
				continue;	// A preset has its own
			t.nKind = eKind;
			t.nLookMs = look_duration( eKind );
			t.eEase = look_ease( eKind );
		}
		m->Chained();
	}
	return *this;
}

Animation& Animation::force()
{
	if( !m || m->bDone || m->bCancelled )
		return *this;
	m->bForce = true;
	if( m->bImmediate && m->pcWanted != NULL && m->pcParent == NULL )
	{
		m->bImmediate = false;
		m->pcWanted->Register( m );
	}
	return *this;
}

Animation& Animation::owner( View* pcView )
{
	if( m )
		m->AddOwner( pcView );
	return *this;
}

// ---------------------------------------------------------------------------
// Presets
// ---------------------------------------------------------------------------

namespace
{

// The preset's track, with the look's length and curve for its kind
Track preset( animation_kind eKind )
{
	Track t;
	t.nKind = eKind;
	t.nLookMs = look_duration( eKind );
	t.eEase = look_ease( eKind );
	return t;
}

void set_opacity( View* pcView, float v )
{
	Fadable* pcFade = dynamic_cast<Fadable*>( pcView );
	if( pcFade != NULL )
		pcFade->SetOpacity( v );
}

float get_opacity( View* pcView )
{
	Fadable* pcFade = dynamic_cast<Fadable*>( pcView );
	if( pcFade != NULL )
		return pcFade->GetOpacity();
	return pcView->IsVisible() ? 1.0f : 0.0f;
}

// The frame vScale times its size about its middle
Rect scaled( const Rect& cFrame, float vScale )
{
	const float w = cFrame.Width() * vScale, h = cFrame.Height() * vScale;
	const float cx = ( cFrame.left + cFrame.right ) * 0.5f, cy = ( cFrame.top + cFrame.bottom ) * 0.5f;
	return Rect( floor( cx - w * 0.5f + 0.5f ), floor( cy - h * 0.5f + 0.5f ), floor( cx - w * 0.5f + 0.5f ) + floor( w + 0.5f ), floor( cy - h * 0.5f + 0.5f ) + floor( h + 0.5f ) );
}

Point edge_offset( edge eEdge, const Rect& cFrame, float vDistance )
{
	switch( eEdge )
	{
		case edge::top:		return Point( 0.0f, -( vDistance > 0.0f ? vDistance : cFrame.Height() + 1.0f ) );
		case edge::bottom:	return Point( 0.0f, vDistance > 0.0f ? vDistance : cFrame.Height() + 1.0f );
		case edge::left:	return Point( -( vDistance > 0.0f ? vDistance : cFrame.Width() + 1.0f ), 0.0f );
		default:			return Point( vDistance > 0.0f ? vDistance : cFrame.Width() + 1.0f, 0.0f );
	}
}

// What expand() and collapse() remember: a view's height before it
// collapsed; and count_to()'s last value
std::map<View*, float> g_cExpanded;
std::map<View*, double> g_cCounts;

}	// namespace

#define VIEW_OR_RETURN( pcView ) \
	if( !m || m->pcView == NULL ) \
		return *this; \
	View* pcView = m->pcView

Animation& Animation::fade_to( float vOpacity )
{
	VIEW_OR_RETURN( pcView );
	vOpacity = std::max( 0.0f, std::min( 1.0f, vOpacity ) );
	Track t = preset( ANIM_FADE );
	auto pcFrom = std::make_shared<float>( 1.0f );
	auto pcLerp = std::make_shared<std::optional<Lerp1<float>>>();
	t.fnBegin = [pcView, pcFrom, pcLerp, vOpacity]() {
		*pcFrom = get_opacity( pcView );
		pcLerp->emplace( *pcFrom, vOpacity );
	};
	t.fnApply = [pcView, pcLerp]( float p, ease::type e ) { set_opacity( pcView, ( *pcLerp )->At( p, e ) ); };
	t.fnEnd = [pcView, vOpacity]() {
		if( vOpacity <= 0.0f && dynamic_cast<Fadable*>( pcView ) == NULL && pcView->IsVisible() )
			pcView->Show( false );
	};
	m->Track_( std::move( t ), false );
	m->Chained();
	return *this;
}

Animation& Animation::fade_in()
{
	VIEW_OR_RETURN( pcView );
	Track t = preset( ANIM_FADE );
	t.bEntrance = true;
	auto pcLerp = std::make_shared<Lerp1<float>>( 0.0f, 1.0f );
	auto pcWas = std::make_shared<std::pair<float, bool>>( 1.0f, true );
	t.fnBegin = [pcView, pcWas]() {
		*pcWas = std::make_pair( get_opacity( pcView ), pcView->IsVisible() );
		set_opacity( pcView, 0.0f );
		if( !pcView->IsVisible() )
			pcView->Show( true );
	};
	t.fnApply = [pcView, pcLerp]( float p, ease::type e ) { set_opacity( pcView, pcLerp->At( p, e ) ); };
	t.fnRestore = [pcView, pcWas]() {
		set_opacity( pcView, pcWas->first );
		if( pcView->IsVisible() != pcWas->second )
			pcView->Show( pcWas->second );
	};
	m->Track_( std::move( t ), true );
	m->Chained();
	return *this;
}

Animation& Animation::fade_out()
{
	VIEW_OR_RETURN( pcView );
	Track t = preset( ANIM_FADE );
	auto pcLerp = std::make_shared<std::optional<Lerp1<float>>>();
	t.fnBegin = [pcView, pcLerp]() { pcLerp->emplace( get_opacity( pcView ), 0.0f ); };
	t.fnApply = [pcView, pcLerp]( float p, ease::type e ) { set_opacity( pcView, ( *pcLerp )->At( p, e ) ); };
	t.fnEnd = [pcView]() {
		if( pcView->IsVisible() )
			pcView->Show( false );
		set_opacity( pcView, 1.0f );	// Hidden, ready to show again
	};
	m->Track_( std::move( t ), false );
	m->Chained();
	return *this;
}

Animation& Animation::slide_in( edge eFrom, float vDistance )
{
	VIEW_OR_RETURN( pcView );
	Track t = preset( ANIM_SLIDE );
	t.bEntrance = true;
	const Rect cHome = pcView->GetFrame();
	const Point cOff = edge_offset( eFrom, cHome, vDistance );
	auto pcLerp = std::make_shared<Lerp<float, double>>( std::make_tuple( cHome.left + cOff.x, double( cHome.top + cOff.y ) ), std::make_tuple( cHome.left, double( cHome.top ) ) );
	auto pcWasVisible = std::make_shared<bool>( true );
	t.fnBegin = [pcView, pcWasVisible]() {
		*pcWasVisible = pcView->IsVisible();
		if( !pcView->IsVisible() )
			pcView->Show( true );
	};
	t.fnApply = [pcView, pcLerp]( float p, ease::type e ) {
		auto v = pcLerp->At( p, e );
		pcView->MoveTo( Point( std::get<0>( v ), float( std::get<1>( v ) ) ) );
	};
	t.fnEnd = [pcView, cHome]() { pcView->MoveTo( cHome.LeftTop() ); };
	t.fnRestore = [pcView, cHome, pcWasVisible]() {
		pcView->MoveTo( cHome.LeftTop() );
		if( pcView->IsVisible() != *pcWasVisible )
			pcView->Show( *pcWasVisible );
	};
	m->Track_( std::move( t ), true );
	m->Chained();
	return *this;
}

Animation& Animation::slide_out( edge eTo, float vDistance )
{
	VIEW_OR_RETURN( pcView );
	Track t = preset( ANIM_SLIDE );
	const Rect cHome = pcView->GetFrame();
	const Point cOff = edge_offset( eTo, cHome, vDistance );
	auto pcLerp = std::make_shared<Lerp<float, double>>( std::make_tuple( cHome.left, double( cHome.top ) ), std::make_tuple( cHome.left + cOff.x, double( cHome.top + cOff.y ) ) );
	t.fnApply = [pcView, pcLerp]( float p, ease::type e ) {
		auto v = pcLerp->At( p, e );
		pcView->MoveTo( Point( std::get<0>( v ), float( std::get<1>( v ) ) ) );
	};
	t.fnEnd = [pcView, cHome]() {
		// Gone, and back in its place for the next slide_in()
		if( pcView->IsVisible() )
			pcView->Show( false );
		pcView->MoveTo( cHome.LeftTop() );
	};
	m->Track_( std::move( t ), false );
	m->Chained();
	return *this;
}

Animation& Animation::move_to( const Point& cPosition )
{
	VIEW_OR_RETURN( pcView );
	Track t = preset( ANIM_MOVE );
	auto pcLerp = std::make_shared<std::optional<Lerp<float, double>>>();
	t.fnBegin = [pcView, pcLerp, cPosition]() {
		const Point cFrom = pcView->GetFrame().LeftTop();
		pcLerp->emplace( std::make_tuple( cFrom.x, double( cFrom.y ) ), std::make_tuple( cPosition.x, double( cPosition.y ) ) );
	};
	t.fnApply = [pcView, pcLerp]( float p, ease::type e ) {
		auto v = ( *pcLerp )->At( p, e );
		pcView->MoveTo( Point( floor( std::get<0>( v ) + 0.5f ), float( floor( std::get<1>( v ) + 0.5 ) ) ) );
	};
	m->Track_( std::move( t ), false );
	m->Chained();
	return *this;
}

Animation& Animation::move_by( const Point& cDelta )
{
	if( !m || m->pcView == NULL )
		return *this;
	return move_to( m->pcView->GetFrame().LeftTop() + cDelta );
}

Animation& Animation::resize_to( const Rect& cFrame )
{
	VIEW_OR_RETURN( pcView );
	Track t = preset( ANIM_RESIZE );
	auto pcLerp = std::make_shared<std::optional<Lerp4>>();
	t.fnBegin = [pcView, pcLerp, cFrame]() {
		const Rect c = pcView->GetFrame();
		pcLerp->emplace( c.left, c.top, c.right, c.bottom, cFrame.left, cFrame.top, cFrame.right, cFrame.bottom );
	};
	t.fnApply = [pcView, pcLerp]( float p, ease::type e ) {
		double v[4];
		( *pcLerp )->At( p, e, v );
		pcView->SetFrame( Rect( floor( v[0] + 0.5 ), floor( v[1] + 0.5 ), floor( v[2] + 0.5 ), floor( v[3] + 0.5 ) ) );
	};
	t.fnEnd = [pcView, cFrame]() { pcView->SetFrame( cFrame ); };
	m->Track_( std::move( t ), false );
	m->Chained();
	return *this;
}

Animation& Animation::expand()
{
	VIEW_OR_RETURN( pcView );
	Track t = preset( ANIM_EXPAND );
	t.bEntrance = true;
	const Rect cWas = pcView->GetFrame();
	float vHeight = cWas.Height();
	{
		AutoLocker cLock( &g_cLock );
		auto i = g_cExpanded.find( pcView );
		if( i != g_cExpanded.end() )
		{
			vHeight = i->second;
			g_cExpanded.erase( i );
		}
		else if( !pcView->IsVisible() || cWas.Height() < 1.0f )
			vHeight = pcView->GetPreferredSize( false ).y - 1.0f;
	}
	auto pcLerp = std::make_shared<Lerp1<float>>( 0.0f, vHeight );
	auto pcWasVisible = std::make_shared<bool>( true );
	t.fnBegin = [pcView, pcWasVisible]() {
		*pcWasVisible = pcView->IsVisible();
		if( !pcView->IsVisible() )
			pcView->Show( true );
	};
	t.fnApply = [pcView, pcLerp, cWas]( float p, ease::type e ) {
		const float h = std::max( 0.0f, floor( pcLerp->At( p, e ) + 0.5f ) );
		pcView->SetFrame( Rect( cWas.left, cWas.top, cWas.right, cWas.top + h ) );
	};
	t.fnRestore = [pcView, cWas, pcWasVisible]() {
		pcView->SetFrame( cWas );
		if( pcView->IsVisible() != *pcWasVisible )
			pcView->Show( *pcWasVisible );
	};
	m->Track_( std::move( t ), true );
	m->Chained();
	return *this;
}

Animation& Animation::collapse()
{
	VIEW_OR_RETURN( pcView );
	Track t = preset( ANIM_EXPAND );
	auto pcLerp = std::make_shared<std::optional<Lerp1<float>>>();
	auto pcFrame = std::make_shared<Rect>();
	t.fnBegin = [pcView, pcLerp, pcFrame]() {
		*pcFrame = pcView->GetFrame();
		{
			AutoLocker cLock( &g_cLock );
			g_cExpanded[pcView] = pcFrame->Height();
		}
		pcLerp->emplace( pcFrame->Height(), 0.0f );
	};
	t.fnApply = [pcView, pcLerp, pcFrame]( float p, ease::type e ) {
		const float h = std::max( 0.0f, floor( ( *pcLerp )->At( p, e ) + 0.5f ) );
		pcView->SetFrame( Rect( pcFrame->left, pcFrame->top, pcFrame->right, pcFrame->top + h ) );
	};
	t.fnEnd = [pcView]() {
		if( pcView->IsVisible() )
			pcView->Show( false );
	};
	m->Track_( std::move( t ), false );
	m->Chained();
	return *this;
}

namespace
{

// A preset that moves a view about its frame and puts it back: fnShape
// gives the frame at e (the eased progress) from the frame it had
Track wobble( View* pcView, animation_kind nKind, std::function<Rect( const Rect&, float )> fnShape )
{
	Track t = preset( nKind );
	auto pcHome = std::make_shared<Rect>();
	t.fnBegin = [pcView, pcHome]() { *pcHome = pcView->GetFrame(); };
	t.fnApply = [pcView, pcHome, fnShape]( float p, ease::type e ) {
		pcView->SetFrame( fnShape( *pcHome, ease::apply( e, p ) ) );
	};
	t.fnEnd = [pcView, pcHome]() { pcView->SetFrame( *pcHome ); };
	return t;
}

}	// namespace

Animation& Animation::pulse()
{
	VIEW_OR_RETURN( pcView );
	m->Track_( wobble( pcView, ANIM_PULSE, []( const Rect& c, float e ) {
		return scaled( c, 1.0f + 0.06f * float( sin( PI * e ) ) );
	} ), false );
	m->Chained();
	return *this;
}

Animation& Animation::pop()
{
	VIEW_OR_RETURN( pcView );
	// out_back runs a little past 1 and settles: a pop.  As a scale, from
	// a little smaller up to its size
	m->Track_( wobble( pcView, ANIM_POP, []( const Rect& c, float e ) {
		return scaled( c, 0.85f + 0.15f * e );
	} ), false );
	m->Chained();
	return *this;
}

Animation& Animation::shake()
{
	VIEW_OR_RETURN( pcView );
	m->Track_( wobble( pcView, ANIM_SHAKE, []( const Rect& c, float e ) {
		const float dx = floor( 8.0f * ( 1.0f - e ) * float( sin( e * PI * 6.0 ) ) + 0.5f );
		return Rect( c.left + dx, c.top, c.right + dx, c.bottom );
	} ), false );
	m->Chained();
	return *this;
}

Animation& Animation::bounce()
{
	VIEW_OR_RETURN( pcView );
	m->Track_( wobble( pcView, ANIM_BOUNCE, []( const Rect& c, float e ) {
		const float dy = floor( -14.0f * ( 1.0f - e ) * float( fabs( sin( e * PI * 3.0 ) ) ) + 0.5f );
		return Rect( c.left, c.top + dy, c.right, c.bottom + dy );
	} ), false );
	m->Chained();
	return *this;
}

Animation& Animation::highlight( const graphics::Colour& cTint )
{
	VIEW_OR_RETURN( pcView );
	Track t = preset( ANIM_HIGHLIGHT );
	auto pcWas = std::make_shared<Color32_s>();
	const double r = cTint.m_nRed * 255.0, g = cTint.m_nGreen * 255.0, b = cTint.m_nBlue * 255.0;
	t.fnBegin = [pcView, pcWas]() { *pcWas = pcView->GetBgColor(); };
	t.fnApply = [pcView, pcWas, r, g, b]( float p, ease::type e ) {
		// To the tint and back
		const double k = sin( PI * ease::apply( e, p ) );
		Color32_s s( int( pcWas->red + ( r - pcWas->red ) * k + 0.5 ), int( pcWas->green + ( g - pcWas->green ) * k + 0.5 ),
		             int( pcWas->blue + ( b - pcWas->blue ) * k + 0.5 ), pcWas->alpha );
		pcView->SetBgColor( s );
		pcView->SetEraseColor( s );
		pcView->Invalidate( true );
	};
	t.fnEnd = [pcView, pcWas]() {
		pcView->SetBgColor( *pcWas );
		pcView->SetEraseColor( *pcWas );
		pcView->Invalidate( true );
	};
	m->Track_( std::move( t ), false );
	m->Chained();
	return *this;
}

Animation& Animation::count_to( double vTo, std::function<void( double )> fnSetter )
{
	VIEW_OR_RETURN( pcView );
	Track t = preset( ANIM_COUNT );
	auto pcLerp = std::make_shared<std::optional<Lerp1<double>>>();
	t.fnBegin = [pcView, pcLerp, vTo]() {
		double vFrom = 0.0;
		AutoLocker cLock( &g_cLock );
		auto i = g_cCounts.find( pcView );
		if( i != g_cCounts.end() )
			vFrom = i->second;
		g_cCounts[pcView] = vTo;
		pcLerp->emplace( vFrom, vTo );
	};
	t.fnApply = [pcLerp, fnSetter]( float p, ease::type e ) {
		if( fnSetter )
			fnSetter( ( *pcLerp )->At( p, e ) );
	};
	t.fnEnd = [vTo, fnSetter]() {
		if( fnSetter )
			fnSetter( vTo );
	};
	m->Track_( std::move( t ), false );
	m->Chained();
	return *this;
}

#undef VIEW_OR_RETURN

// ---------------------------------------------------------------------------
// Control
// ---------------------------------------------------------------------------

void Animation::cancel()
{
	if( m )
		m->Cancel();
}

void Animation::finish()
{
	if( m )
		m->Finish();
}

void Animation::pause()
{
	if( !m || m->bPaused || m->bDone || m->bCancelled )
		return;
	m->bPaused = true;
	if( m->pcClock != NULL )
		m->nPausedAt = m->pcClock->bHaveNow ? m->pcClock->nNow : get_system_time();
}

void Animation::resume()
{
	if( !m || !m->bPaused )
		return;
	m->bPaused = false;
	if( m->pcClock != NULL )
	{
		if( m->bStarted )
		{
			const bigtime_t nNow = m->pcClock->pcLooper != NULL ? get_system_time() : m->pcClock->nNow;
			m->nStart += nNow - m->nPausedAt;
		}
		m->pcClock->EnsureTimer();
	}
}

bool Animation::is_running() const
{
	return m && !m->bDone && !m->bCancelled && !m->bImmediate;
}

bool Animation::is_paused() const
{
	return m && m->bPaused;
}

int Animation::get_duration() const
{
	if( !m )
		return 0;
	const double vTotal = m->Total();
	return std::isinf( vTotal ) ? -1 : int( vTotal + 0.5 );
}

