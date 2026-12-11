/* POSIX threads for Syllable - A simple PThreads implementation             */
/*                                                                           */
/* Copyright (C) 2002 Kristian Van Der Vliet (vanders@users.sourceforge.net) */
/*                                                                           */
/* This program is free software; you can redistribute it and/or             */
/* modify it under the terms of the GNU Library General Public License       */
/* as published by the Free Software Foundation; either version 2            */
/* of the License, or (at your option) any later version.                    */
/*                                                                           */
/* This program is distributed in the hope that it will be useful,           */
/* but WITHOUT ANY WARRANTY; without even the implied warranty of            */
/* MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the             */
/* GNU Library General Public License for more details.                      */

#include <pthread.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/time.h>
#include <assert.h>
#include <errno.h>

#include <posix/errno.h>
#include <atheos/atomic.h>
#include <atheos/threads.h>
#include <atheos/kernel.h>

#include "inc/bits.h"

int __pt_mutex_cannot_unlock(pthread_mutex_t *mutex);

/* How waiting works
 *
 * Every waiter has a semaphore of its own, created with a count of 0, and
 * sleeps on it.  pthread_cond_signal() and pthread_cond_broadcast() take
 * waiters off the list and unlock their semaphores, always while holding
 * cond->__lock.  A semaphore keeps the count, so a wakeup given before the
 * waiter has gone to sleep is not lost: its lock_semaphore_x() returns at
 * once.  Nobody waits for another thread to reach some state.
 *
 * (It used to be suspend_thread() and resume_thread().  A resume before the
 * suspend is lost, so the signaller spun on get_thread_info() until the
 * waiter was asleep.  A waiter of lower priority than the signaller never
 * got the CPU to get there, and the signaller, with every thread below its
 * priority, hung.)
 *
 * A timed wait that times out takes cond->__lock and looks for itself on the
 * list.  Still there: it takes itself off and returns ETIMEDOUT.  Gone: a
 * signal took it off and unlocked its semaphore (both under the lock, so that
 * has happened by now), and it counts as woken: it takes that count and
 * returns 0.  Either way no count is left over, and the semaphore is deleted.
 */
typedef struct
{
	__pt_thread_list_t node;	/* first: cond->__head lists these */
	sem_id wakeup;
} __pt_cond_waiter;

static int __pt_do_cond_wait( pthread_cond_t *cond, pthread_mutex_t *mutex, const struct timespec *abstime );

/* Take w off cond's list.  cond->__lock is held and w is on the list. */
static void __pt_cond_unlink( pthread_cond_t *cond, __pt_thread_list_t *w )
{
	if( cond->__head == w )
	{
		cond->__head = w->__next;
		if( cond->__head != NULL )
			cond->__head->__prev = w->__prev;
	}
	else
	{
		w->__prev->__next = w->__next;
		if( w->__next != NULL )
			w->__next->__prev = w->__prev;
		else
			cond->__head->__prev = w->__prev;	/* w was the tail */
	}
	atomic_dec( (atomic_t*)&cond->__count );
}

/* Wake w, already off the list; cond->__lock is held.  The waiter deletes
   the semaphore and frees w once it is awake, so w is not touched after. */
static void __pt_cond_wake( __pt_thread_list_t *w )
{
	unlock_semaphore_x( ( (__pt_cond_waiter*)w )->wakeup, 1, 0 );
}

int pthread_cond_broadcast(pthread_cond_t *cond)
{
	__pt_thread_list_t* w;
	__pt_thread_list_t* next;

	if( cond == NULL )
		return( EINVAL );

	__pt_lock_mutex( cond->__lock );

	/* Wake every thread waiting now.  One that waits after we let go of
	   the lock waits for the next signal. */
	for( w = cond->__head; w != NULL; w = next )
	{
		next = w->__next;	/* w may be freed once woken */
		__pt_cond_wake( w );
	}
	cond->__head = NULL;
	cond->__count = 0;

	__pt_unlock_mutex( cond->__lock );

	return( 0 );
}

int pthread_cond_destroy(pthread_cond_t *cond)
{
	//printf( "pthread_cond_destroy() %x %i\n", (uint)cond, cond->__lock );
	if( cond == NULL )
		return( EINVAL );

	if( ( cond->__count > 0 ) || ( cond->__head != NULL ) )
		return( EBUSY );

	if( cond->__attr != NULL )
	{
		pthread_condattr_destroy( cond->__attr );
	}

	delete_semaphore( cond->__lock );

	return( 0 );
}

int pthread_cond_init(pthread_cond_t *cond, const pthread_condattr_t *attr)
{
	pthread_condattr_t* cond_attr = NULL;
	
	//printf( "pthread_cond_init() %x\n", (uint)cond );

	if( cond == NULL )
		return( EINVAL );

/* If cond was allocated on the heap it might contain random garbage and look
	   like a condvar that has already been initialized. There's at least one
	   program that does this so I've commented out the code below.  - Jan */
	#if 0
	if( ( cond->__owner > 0) && ( ( cond->__count > 0 ) || ( cond->__head != NULL ) ) )
		return( EBUSY );		/* The conditional has (probably) already been initialiased. */
								/* FIXME: This is a little dodgy, as we don't know what      */
								/* values will be held in an uninitialised cond...           */
	#endif
	/* Our own copy of the attributes: callers (GLib's GCond among them)
	   destroy theirs, often a local, straight after pthread_cond_init() */
	cond_attr = &cond->__def_attr;
	if( attr == NULL )
		pthread_condattr_init( cond_attr );
	else
		*cond_attr = *attr;

	cond->__owner = pthread_self();
	cond->__count = 0;				/* Number of threads waiting on this conditional  */
	cond->__attr = cond_attr;		/* Our own copy of the cond attributes            */
	cond->__head = NULL;				/* No threads are yet waiting on this conditional */
	cond->__lock = create_semaphore( "pthread_cond_lock", 1, SEM_WARN_DBL_LOCK );

	
	return( 0 );
}

int pthread_cond_signal(pthread_cond_t *cond)
{
	__pt_thread_list_t* w;

	if( cond == NULL )
		return( EINVAL );

	__pt_lock_mutex( cond->__lock );

	/* We wake up threads in a FIFO manner.  The spec tells us we should wake threads */
	/* according to the scheduling policy, but we don't have one, so this will do.    */
	w = cond->__head;
	if( w != NULL )
	{
		__pt_cond_unlink( cond, w );
		__pt_cond_wake( w );
	}

	__pt_unlock_mutex( cond->__lock );

	return( 0 );
}

int pthread_cond_timedwait(pthread_cond_t *cond, pthread_mutex_t *mutex, const struct timespec *abstime)
{
	if( cond == NULL )
		return( EINVAL );

	if( mutex == NULL )
		return( EINVAL );

	if( abstime == NULL || abstime->tv_nsec < 0 || abstime->tv_nsec >= 1000000000 )
		return( EINVAL );

	return( __pt_do_cond_wait( cond, mutex, abstime ) );
}

/* pthread_cond_timedwait() with a time to wait (reltime) instead of a time of
   day to wait until, as macOS has it.  GLib's GCond waits this way: its
   deadlines are on the monotonic clock, which a wait until a time of day
   can't express (and there is no pthread_condattr_setclock()). */
int pthread_cond_timedwait_relative_np(pthread_cond_t *cond, pthread_mutex_t *mutex, const struct timespec *reltime)
{
	struct timeval now;
	struct timespec abstime;

	if( reltime == NULL || reltime->tv_sec < 0 || reltime->tv_nsec < 0 || reltime->tv_nsec >= 1000000000 )
		return( EINVAL );

	(void)gettimeofday( &now, NULL );
	abstime.tv_sec = now.tv_sec + reltime->tv_sec;
	abstime.tv_nsec = now.tv_usec * 1000 + reltime->tv_nsec;
	if( abstime.tv_nsec >= 1000000000 )
	{
		abstime.tv_sec++;
		abstime.tv_nsec -= 1000000000;
	}
	return( pthread_cond_timedwait( cond, mutex, &abstime ) );
}

int pthread_cond_wait(pthread_cond_t *cond, pthread_mutex_t *mutex)
{
	if( cond == NULL )
		return( EINVAL );

	if( mutex == NULL )
		return( EINVAL );

	return( __pt_do_cond_wait( cond, mutex, NULL ) );
}

/* Wait on cond, until abstime (a time of day) when it isn't NULL */
static int __pt_do_cond_wait( pthread_cond_t *cond, pthread_mutex_t *mutex, const struct timespec *abstime )
{
	__pt_cond_waiter* waiter;
	__pt_thread_list_t* w;
	int ret = 0;

	if( __pt_mutex_cannot_unlock(mutex) )
 		return( EINVAL );

	waiter = malloc( sizeof( __pt_cond_waiter ) );
	if( waiter == NULL )
		return( ENOMEM );		/* We're not supposed to return ENOMEM, but we do */
	waiter->wakeup = create_semaphore( "pthread_cond_wait", 0, 0 );
	if( waiter->wakeup < 0 )
	{
		free( waiter );
		return( EAGAIN );
	}

	w = &waiter->node;
	w->__thread_id = pthread_self();

	__pt_lock_mutex( cond->__lock );

	if( cond->__head != NULL)
	{
		w->__next = NULL;
		assert( cond->__head->__prev->__next == NULL );
		w->__prev = cond->__head->__prev;
		cond->__head->__prev->__next = w;
		cond->__head->__prev = w;
	}
	else
	{
		w->__prev = w;
		w->__next = NULL;
		cond->__head = w;
	}

	atomic_inc( (atomic_t*)&cond->__count );

	__pt_unlock_mutex( cond->__lock );
	pthread_mutex_unlock( mutex );

	for( ;; )
	{
		bigtime_t timeout = INFINITE_TIMEOUT;
		status_t error;

		if( abstime != NULL )
		{
			struct timeval now;
			bigtime_t until = (bigtime_t)abstime->tv_sec * 1000000LL + abstime->tv_nsec / 1000;

			(void)gettimeofday( &now, NULL );
			timeout = until - ( (bigtime_t)now.tv_sec * 1000000LL + now.tv_usec );
			if( timeout < 0 )
				timeout = 0;
		}
		error = lock_semaphore_x( waiter->wakeup, 1, 0, timeout );
		if( error >= 0 )
			break;		/* woken */
		if( error == -EINTR || errno == EINTR )
			continue;	/* a signal handler ran: wait again */

		/* Timed out (or the wait failed): off the list, unless a signal
		   took us off first */
		__pt_lock_mutex( cond->__lock );
		{
			__pt_thread_list_t* p;

			for( p = cond->__head; p != NULL && p != w; p = p->__next )
				;
			if( p == w )
			{
				__pt_cond_unlink( cond, w );
				ret = ETIMEDOUT;
			}
		}
		__pt_unlock_mutex( cond->__lock );
		if( ret == 0 )
		{
			/* Signalled after all: its count is there, take it */
			while( lock_semaphore_x( waiter->wakeup, 1, 0, INFINITE_TIMEOUT ) < 0 && errno == EINTR )
				;
		}
		break;
	}

	delete_semaphore( waiter->wakeup );
	free( waiter );

	pthread_mutex_lock( mutex );

	return( ret );
}

int pthread_condattr_destroy(pthread_condattr_t *attr)
{
	if( attr == NULL )
		return( EINVAL );

	return( 0 );
}

int pthread_condattr_getpshared(const pthread_condattr_t *attr, int *shared)
{
	if( attr == NULL )
		return( EINVAL );

	*shared = attr->__pshared;

	return( 0 );
}

int pthread_condattr_init(pthread_condattr_t *attr)
{
	if( attr == NULL )
		return( EINVAL );

	attr->__pshared = PTHREAD_PROCESS_PRIVATE;

	return( 0 );
}

int pthread_condattr_setpshared(pthread_condattr_t *attr, int shared)
{
	if( attr == NULL )
		return( EINVAL );

	if( ( shared != PTHREAD_PROCESS_PRIVATE ) && ( shared != PTHREAD_PROCESS_SHARED ) )
		return( EINVAL );

	attr->__pshared = shared;

	return( 0 );
}

