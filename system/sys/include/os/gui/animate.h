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

#ifndef __F_GUI_ANIMATE_H__
#define __F_GUI_ANIMATE_H__

#include <atheos/types.h>
#include <gui/point.h>
#include <gui/rect.h>

#include <functional>
#include <initializer_list>
#include <memory>
#include <vector>

namespace graphics
{
class Colour;
}

namespace os
{

class View;
class Looper;

/** The easing curves, from the Penner set as tweeny has them.
 * \ingroup gui
 *	in_ starts slowly, out_ ends slowly, in_out_ does both.  back
 *	overshoots a little, elastic springs, bounce bounces; step jumps to
 *	the end at the end. */
namespace ease
{
enum type : int
{
	linear,
	in_quad, out_quad, in_out_quad,
	in_cubic, out_cubic, in_out_cubic,
	in_quart, out_quart, in_out_quart,
	in_quint, out_quint, in_out_quint,
	in_sine, out_sine, in_out_sine,
	in_expo, out_expo, in_out_expo,
	in_circ, out_circ, in_out_circ,
	in_back, out_back, in_out_back,
	in_elastic, out_elastic, in_out_elastic,
	in_bounce, out_bounce, in_out_bounce,
	step,
	count
};
/** The curve at t (0 to 1): 0 at 0 and 1 at 1, between (or a little
 *  past, for back and elastic) in between. */
float apply( type eEase, float t );
}

/** The kinds of motion: the presets', and the controls' that move on
 *  their own.  The control look gives each its length and curve
 *  (ControlLook::GetAnimationDuration() and GetAnimationEase()), and the
 *  motion setting (get_motion()) says which still move. */
enum animation_kind
{
	ANIM_FADE,		///< fade_in(), fade_out(), fade_to(), crossfade()
	ANIM_SLIDE,		///< slide_in(), slide_out()
	ANIM_MOVE,		///< move_to(), move_by()
	ANIM_RESIZE,	///< resize_to()
	ANIM_EXPAND,	///< expand(), collapse()
	ANIM_PULSE,		///< pulse()
	ANIM_SHAKE,		///< shake()
	ANIM_BOUNCE,	///< bounce()
	ANIM_POP,		///< pop()
	ANIM_HIGHLIGHT,	///< highlight()
	ANIM_COUNT,		///< count_to()
	ANIM_TOGGLE,	///< A switch's thumb, from one end to the other
	ANIM_HOVER_IN,	///< A control lighting up as the pointer comes onto it (os::StateFader)
	ANIM_HOVER_OUT,	///< ...and going back as it leaves: a little slower
	ANIM_PRESS,		///< A control going back up when let go (pressing is at once)
	ANIM_FOCUS,		///< The focus ring coming in (it goes at once)
	ANIM_CHECK,		///< A check box or radio button turning on or off
	ANIM_ENABLE,	///< A control coming alive (disabling is at once)
	ANIM_KINDS
};

/** How much moves, for everyone: the appserver keeps it (the "motion"
 *  setting, AppserverConfig::SetMotion()), and each application reads it
 *  when it first animates and again when the appearance settings change.
 * \par
 *	full: everything animates.  reduced: only fades, and short ones (at
 *	most REDUCED_FADE ms); everything else jumps to its end.  The state
 *	changes of controls (ANIM_HOVER_IN to ANIM_ENABLE) count as fades.  off: nothing
 *	animates: every animation gets its end values as it is made and its
 *	then() runs there and then, and no timer ever starts. */
enum class motion { full, reduced, off };
/** The motion setting this application follows */
motion get_motion();
/** Follow eMotion in this application, whatever the setting says (tests,
 *  and a program that knows better).  set_motion_from_settings() goes
 *  back to the setting */
void set_motion( motion eMotion );
void set_motion_from_settings();
/** get_motion() != motion::off */
inline bool animations_enabled() { return get_motion() != motion::off; }
/** The longest fade with motion::reduced, in milliseconds */
const int REDUCED_FADE = 120;

/** Which side a view slides in from or out to: os::from::top,
 *  os::to::right */
enum class edge { top, bottom, left, right };
namespace from
{
constexpr edge top = edge::top, bottom = edge::bottom, left = edge::left, right = edge::right;
}
namespace to
{
constexpr edge top = edge::top, bottom = edge::bottom, left = edge::left, right = edge::right;
}

/** A view that can be drawn see-through, for fade_in(), fade_out() and
 *  fade_to().  The appserver has no opacity for views, so a view that
 *  can fade says how: a toast or the OSD through its window's shape mask.
 *  A view without it fades by showing or hiding at once. */
class Fadable
{
public:
	virtual ~Fadable() {}
	virtual void SetOpacity( float vOpacity ) = 0;	///< 0 clear to 1 solid
	virtual float GetOpacity() const = 0;
};

class Animation;

/** The clock animations run on.
 * \ingroup gui
 * \par Description:
 *	Each Looper (each window) has one, ForLooper(), stepped by one timer
 *	of the looper at about 60 Hz while anything runs on it, and by none
 *	when nothing does.  Everything happens on the looper's thread with it
 *	locked: the setters, the presets and the then() callbacks.
 * \par
 *	An Animator of your own runs only when you call Advance(): for tests
 *	(a simulated clock), and for code with its own tick.  Give it to an
 *	animation with Animation::on().
 *****************************************************************************/
class Animator
{
public:
	/** A clock of your own: Advance() steps it */
	Animator();
	/** Cancels what is still running on it, calling no setter */
	~Animator();

	/** The looper's animator, made on first use */
	static Animator* ForLooper( Looper* pcLooper );

	/** Step every animation on this clock to nNow (microseconds; any
	 *  base, as long as it only goes forward).  An animation's time starts
	 *  at the first Advance() after it is made. */
	void Advance( bigtime_t nNow );
	/** True while something is running (or waiting out a delay) */
	bool IsBusy() const;
	/** How many animations are running on it, for tests */
	int GetCount() const;

	static const bigtime_t TICK;	///< A looper's animator's timer period, in microseconds

	class Private;
private:
	friend class Animation;
	friend struct AnimatorAccess;
	Animator( Looper* pcLooper );
	Animator( const Animator& );
	Animator& operator=( const Animator& );
	Private* m;
};

/** An animation, and the handle to it: os::animate() makes one.
 * \ingroup gui
 * \par Description:
 *	Made running: chain what it should do and how, in one statement, and it
 *	starts on the next tick of its looper's Animator.
 * \code
 *	os::animate( pcPanel ).slide_in( os::from::top ).fade_in();
 *	os::animate( pcField ).shake();
 *	os::animate( 0.0f, 1.0f, [this]( float v ) { m_vLevel = v; Invalidate(); } )
 *		.over( 300 ).ease( os::ease::out_cubic ).then( [this] { Done(); } );
 *	os::sequence( { os::animate( a ).fade_out(), os::animate( b ).fade_in() } );
 * \endcode
 * \par Presets
 *	fade_in() to count_to() are the usual motions, ready made: each takes
 *	its length and curve from the control look
 *	(ControlLook::GetAnimationDuration() and GetAnimationEase()), so a
 *	theme can tune them, and over(), ease(), delay() and then() still
 *	change them.  Several presets on one animation run together.  A
 *	length of 0 from the look makes a preset jump to its end.
 * \par Motion
 *	The motion setting (get_motion()) can turn animation down or off.
 *	Off, an animation is over as it is made: its setters get the end
 *	values once and then() runs, at the end of the statement that made
 *	it, so code behaves the same either way.  Reduced, fades still run
 *	(shorter) and the rest jump.  A value animation counts as a fade if
 *	kind( ANIM_FADE ) says so; force() animates whatever the setting.
 * \par Lifetime
 *	The handle is shared: copies are the same animation, and dropping
 *	them all doesn't stop it.  An animation of a view (animate( pcView ),
 *	or owner()) is cancelled when the view is deleted or taken out of its
 *	window, so nothing runs on a dead view.  Values captured by a setter
 *	are the caller's to keep alive; owner() ties them to a view.
 * \par
 *	Without a looper to run on (a view not in a window, a thread that
 *	isn't a looper) an animation finishes at once, as with motion off:
 *	its end values are set and then() runs, by the end of the statement.
 *	on() gives it a clock of its own: call it first in the chain.
 *****************************************************************************/
class Animation
{
public:
	static const int FOREVER = -1;	///< repeat() for ever

	/** An empty handle: is_running() is false */
	Animation();

	// How
	/** The length of one run, in milliseconds */
	Animation& over( int nMilliseconds );
	Animation& ease( ease::type eEase );
	/** Wait first, in milliseconds */
	Animation& delay( int nMilliseconds );
	/** Play it nTimes in all (FOREVER for ever) */
	Animation& repeat( int nTimes );
	/** Every other run goes back again */
	Animation& yoyo( bool bYoyo = true );
	/** Called when it ends: not when cancelled; at once by finish() */
	Animation& then( std::function<void()> fnDone );
	/** Run on this clock instead of the looper's: first in the chain */
	Animation& on( Animator* pcAnimator );
	/** What kind of motion a value animation is: its length and curve
	 *  come from the look (still changed by over() and ease()), and the
	 *  motion setting treats it as that kind */
	Animation& kind( animation_kind eKind );
	/** Animate even with the motion setting reduced or off: first in the
	 *  chain (after on()), for motion that means something */
	Animation& force();
	/** Cancel it with this view too */
	Animation& owner( View* pcView );

	// Presets, for animate( pcView )
	Animation& fade_in();
	Animation& fade_out();
	Animation& fade_to( float vOpacity );
	/** From vDistance (0: the view's own size) off its place, to it */
	Animation& slide_in( edge eFrom, float vDistance = 0.0f );
	/** From its place, vDistance (0: its own size) away */
	Animation& slide_out( edge eTo, float vDistance = 0.0f );
	Animation& move_to( const Point& cPosition );
	Animation& move_by( const Point& cDelta );
	/** The frame to cFrame, in the parent's coordinates */
	Animation& resize_to( const Rect& cFrame );
	/** From no height to its height before collapse() (else its preferred
	 *  height), for panels that open */
	Animation& expand();
	/** To no height */
	Animation& collapse();
	/** A gentle swell and back, to draw the eye */
	Animation& pulse();
	/** Side to side, settling: for a field with a mistake in it */
	Animation& shake();
	/** Up and down, settling */
	Animation& bounce();
	/** A little larger, then back: something new or chosen */
	Animation& pop();
	/** The background to cTint and back */
	Animation& highlight( const graphics::Colour& cTint );
	/** A number from the last count_to() (or 0) to vTo, given to
	 *  fnSetter as it goes: for gauges and labels */
	Animation& count_to( double vTo, std::function<void( double )> fnSetter );

	// Control
	/** Stop where it is; then() isn't called */
	void cancel();
	/** Jump to the end and call then() */
	void finish();
	void pause();
	void resume();
	bool is_running() const;
	bool is_paused() const;
	/** The length in all, in milliseconds, with the delay and the
	 *  repeats (-1 for ever) */
	int get_duration() const;

	class Private;
private:
	friend Animation animate( View* );
	friend Animation animate( float, float, std::function<void( float )> );
	friend Animation animate( double, double, std::function<void( double )> );
	friend Animation animate( const Point&, const Point&, std::function<void( const Point& )> );
	friend Animation animate( const Rect&, const Rect&, std::function<void( const Rect& )> );
	friend Animation animate( const graphics::Colour&, const graphics::Colour&, std::function<void( const graphics::Colour& )> );
	friend Animation sequence( const std::vector<Animation>& );
	friend Animation parallel( const std::vector<Animation>& );
	friend class Animator;
	explicit Animation( std::shared_ptr<Private> pcPrivate );
	std::shared_ptr<Private> m;
};

/** Animate a view: chain presets onto it */
Animation animate( View* pcView );
/** Animate a value from vFrom to vTo, given to fnSetter as it goes */
Animation animate( float vFrom, float vTo, std::function<void( float )> fnSetter );
Animation animate( double vFrom, double vTo, std::function<void( double )> fnSetter );
Animation animate( const Point& cFrom, const Point& cTo, std::function<void( const Point& )> fnSetter );
Animation animate( const Rect& cFrom, const Rect& cTo, std::function<void( const Rect& )> fnSetter );
Animation animate( const graphics::Colour& cFrom, const graphics::Colour& cTo, std::function<void( const graphics::Colour& )> fnSetter );

/** One after another.  The animations given stop running on their own
 *  and run as parts of this one */
Animation sequence( const std::vector<Animation>& cParts );
inline Animation sequence( std::initializer_list<Animation> cParts ) { return sequence( std::vector<Animation>( cParts ) ); }
/** All at once; it ends with the longest */
Animation parallel( const std::vector<Animation>& cParts );
inline Animation parallel( std::initializer_list<Animation> cParts ) { return parallel( std::vector<Animation>( cParts ) ); }
/** pcOld fades out as pcNew fades in, for page and tab switches */
Animation crossfade( View* pcOld, View* pcNew );
/** fnEach( animate( view ) ) for each view, each nStep milliseconds after
 *  the one before */
Animation stagger( const std::vector<View*>& cViews, int nStep, std::function<void( Animation& )> fnEach );

}	// namespace os

namespace os_priv
{
/** View's destructor and its detach call this: the view's animations end */
void animations_view_gone( os::View* pcView );
/** Looper's destructor calls this: its Animator goes */
void animations_looper_gone( os::Looper* pcLooper );
/** The appearance settings changed: the motion setting is read again */
void animations_settings_changed();
}

#endif	// __F_GUI_ANIMATE_H__
