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


/* Read/write locks on the library's own mutex and condition variables.
 *
 * pthread_rwlock_t is an int (pthreadtypes.h), so it holds a pointer to a
 * __pt_rwlock made by pthread_rwlock_init(), or on first use for one set up
 * with PTHREAD_RWLOCK_INITIALIZER ({ 0 }).  Waiting writers go before new
 * readers, so a stream of readers can't starve a writer.  Process-shared
 * locks are not supported (as with the mutexes). */

#include <pthread.h>
#include <stdlib.h>
#include <posix/errno.h>
#include <atheos/atomic.h>

#include <debug.h>

typedef struct
{
	pthread_mutex_t lock;		/* guards the fields below */
	pthread_cond_t readers_ok;	/* signalled when readers may go */
	pthread_cond_t writer_ok;	/* signalled when a writer may go */
	int readers;			/* readers holding it */
	int writer;			/* 1 while a writer holds it */
	int writers_waiting;		/* writers waiting for it */
} __pt_rwlock;

static __pt_rwlock* __pt_rwlock_new( void )
{
	__pt_rwlock* l = calloc( 1, sizeof( *l ) );

	if( l == NULL )
		return( NULL );
	pthread_mutex_init( &l->lock, NULL );
	pthread_cond_init( &l->readers_ok, NULL );
	pthread_cond_init( &l->writer_ok, NULL );
	return( l );
}

static void __pt_rwlock_free( __pt_rwlock* l )
{
	pthread_cond_destroy( &l->writer_ok );
	pthread_cond_destroy( &l->readers_ok );
	pthread_mutex_destroy( &l->lock );
	free( l );
}

/* The lock behind *rwlock, made on first use for PTHREAD_RWLOCK_INITIALIZER */
static __pt_rwlock* __pt_rwlock_get( pthread_rwlock_t* rwlock )
{
	__pt_rwlock* l = (__pt_rwlock*)*rwlock;

	if( l == NULL )
	{
		__pt_rwlock* n = __pt_rwlock_new();

		if( n == NULL )
			return( NULL );
		if( atomic_cmp_and_set( rwlock, 0, (int)n ) )
			l = n;
		else
		{
			/* another thread made it first */
			__pt_rwlock_free( n );
			l = (__pt_rwlock*)*rwlock;
		}
	}
	return( l );
}

int pthread_rwlock_destroy(pthread_rwlock_t *rwlock)
{
	__pt_rwlock* l;

	if( rwlock == NULL )
		return( EINVAL );
	l = (__pt_rwlock*)*rwlock;
	if( l == NULL )
		return( 0 );		/* PTHREAD_RWLOCK_INITIALIZER, never used */

	pthread_mutex_lock( &l->lock );
	if( l->writer || l->readers > 0 || l->writers_waiting > 0 )
	{
		pthread_mutex_unlock( &l->lock );
		return( EBUSY );
	}
	pthread_mutex_unlock( &l->lock );

	*rwlock = 0;
	__pt_rwlock_free( l );
	return( 0 );
}

int pthread_rwlock_init(pthread_rwlock_t *rwlock, const pthread_rwlockattr_t *attr)
{
	__pt_rwlock* l;

	if( rwlock == NULL )
		return( EINVAL );
	if( attr != NULL && attr->__pshared == PTHREAD_PROCESS_SHARED )
		return( ENOSYS );

	l = __pt_rwlock_new();
	if( l == NULL )
		return( ENOMEM );
	*rwlock = (int)l;
	return( 0 );
}

int pthread_rwlock_rdlock(pthread_rwlock_t *rwlock)
{
	__pt_rwlock* l;

	if( rwlock == NULL )
		return( EINVAL );
	if( ( l = __pt_rwlock_get( rwlock ) ) == NULL )
		return( ENOMEM );

	pthread_mutex_lock( &l->lock );
	while( l->writer || l->writers_waiting > 0 )
		pthread_cond_wait( &l->readers_ok, &l->lock );
	l->readers++;
	pthread_mutex_unlock( &l->lock );
	return( 0 );
}

int pthread_rwlock_tryrdlock(pthread_rwlock_t *rwlock)
{
	__pt_rwlock* l;
	int nError = 0;

	if( rwlock == NULL )
		return( EINVAL );
	if( ( l = __pt_rwlock_get( rwlock ) ) == NULL )
		return( ENOMEM );

	pthread_mutex_lock( &l->lock );
	if( l->writer || l->writers_waiting > 0 )
		nError = EBUSY;
	else
		l->readers++;
	pthread_mutex_unlock( &l->lock );
	return( nError );
}

int pthread_rwlock_trywrlock(pthread_rwlock_t *rwlock)
{
	__pt_rwlock* l;
	int nError = 0;

	if( rwlock == NULL )
		return( EINVAL );
	if( ( l = __pt_rwlock_get( rwlock ) ) == NULL )
		return( ENOMEM );

	pthread_mutex_lock( &l->lock );
	if( l->writer || l->readers > 0 )
		nError = EBUSY;
	else
		l->writer = 1;
	pthread_mutex_unlock( &l->lock );
	return( nError );
}

int pthread_rwlock_unlock(pthread_rwlock_t *rwlock)
{
	__pt_rwlock* l;

	if( rwlock == NULL || ( l = (__pt_rwlock*)*rwlock ) == NULL )
		return( EINVAL );

	pthread_mutex_lock( &l->lock );
	if( l->writer )
		l->writer = 0;
	else if( l->readers > 0 )
		l->readers--;
	else
	{
		pthread_mutex_unlock( &l->lock );
		return( EPERM );	/* not held */
	}

	/* A waiting writer goes first, once the last reader is out; with no
	   writer waiting, every waiting reader goes */
	if( l->writers_waiting > 0 )
	{
		if( l->readers == 0 )
			pthread_cond_signal( &l->writer_ok );
	}
	else
		pthread_cond_broadcast( &l->readers_ok );
	pthread_mutex_unlock( &l->lock );
	return( 0 );
}

int pthread_rwlock_wrlock(pthread_rwlock_t *rwlock)
{
	__pt_rwlock* l;

	if( rwlock == NULL )
		return( EINVAL );
	if( ( l = __pt_rwlock_get( rwlock ) ) == NULL )
		return( ENOMEM );

	pthread_mutex_lock( &l->lock );
	l->writers_waiting++;
	while( l->writer || l->readers > 0 )
		pthread_cond_wait( &l->writer_ok, &l->lock );
	l->writers_waiting--;
	l->writer = 1;
	pthread_mutex_unlock( &l->lock );
	return( 0 );
}

int pthread_rwlockattr_destroy(pthread_rwlockattr_t *attr)
{
	if( attr == NULL )
		return( EINVAL );
	return( 0 );
}

int pthread_rwlockattr_getpshared(const pthread_rwlockattr_t *attr, int *shared)
{
	if( attr == NULL || shared == NULL )
		return( EINVAL );
	*shared = attr->__pshared;
	return( 0 );
}

int pthread_rwlockattr_init(pthread_rwlockattr_t *attr)
{
	if( attr == NULL )
		return( EINVAL );
	attr->__lockkind = 0;
	attr->__pshared = PTHREAD_PROCESS_PRIVATE;
	return( 0 );
}

int pthread_rwlockattr_setpshared(pthread_rwlockattr_t *attr, int shared)
{
	if( attr == NULL )
		return( EINVAL );
	if( shared == PTHREAD_PROCESS_SHARED )
		return( ENOSYS );	/* as the mutexes: process-private only */
	if( shared != PTHREAD_PROCESS_PRIVATE )
		return( EINVAL );
	attr->__pshared = shared;
	return( 0 );
}
