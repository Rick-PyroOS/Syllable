/*  libos - os::Action: one thing a window can do
 *  Copyright (C) 2026 The Pyro developers
 *  (from Rick Caudill's dialog::Action in libdialog)
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 */

#include <string.h>
#include <map>

#include <gui/action.h>
#include <gui/window.h>
#include <gui/menu.h>
#include <gui/checkmenu.h>
#include <gui/button.h>
#include <gui/image.h>
#include <gui/vectorimage.h>
#include <util/message.h>
#include <util/handler.h>
#include <util/looper.h>
#include <util/locker.h>
#include <set>

using namespace os;

class Action::Private
{
public:
	Private()
	{
		bEnabled = bVisible = true;
		bCheckable = bChecked = false;
		pcImage = NULL;
		pcMessage = NULL;
		pcTarget = NULL;
		nNextHandler = 1;
	}
	void CopyFrom( const Private& c )
	{
		cCategory = c.cCategory;
		cName = c.cName;
		cLabel = c.cLabel;
		cShortLabel = c.cShortLabel;
		cTip = c.cTip;
		cShortcut = c.cShortcut;
		cIcon = c.cIcon;
		cGroup = c.cGroup;
		bEnabled = c.bEnabled;
		bVisible = c.bVisible;
		bCheckable = c.bCheckable;
		bChecked = c.bChecked;
		delete pcImage;
		pcImage = NULL;
		if( c.pcImage != NULL )
		{
			if( const VectorImage* pcVector = dynamic_cast<const VectorImage*>( c.pcImage ) )
				pcImage = new VectorImage( *pcVector );
			else if( const BitmapImage* pcBitmap = dynamic_cast<const BitmapImage*>( c.pcImage ) )
				pcImage = new BitmapImage( *pcBitmap );
		}
		delete pcMessage;
		pcMessage = c.pcMessage != NULL ? new Message( *c.pcMessage ) : NULL;
		pcTarget = c.pcTarget;
		fnTrigger = c.fnTrigger;
	}

	String cCategory, cName, cLabel, cShortLabel, cTip, cShortcut, cIcon, cGroup;
	bool bEnabled, bVisible, bCheckable, bChecked;
	Image* pcImage;
	Message* pcMessage;
	Handler* pcTarget;
	TriggerHandler fnTrigger;
	std::map<int, ChangeHandler> cHandlers;
	int nNextHandler;
};

namespace {

// Every live action: WM_ACTION messages carry a pointer, checked here
// before it is used, and radio groups are found here
Locker g_cActionsLock( "actions_lock" );
std::set<Action*> g_cActions;

String plain_label( const String& cLabel )
{
	std::string c;
	const char* pz = cLabel.c_str();
	for( ; *pz != '\0'; ++pz )
	{
		if( *pz == '_' && pz[1] == '_' )
		{
			c += '_';
			++pz;
		}
		else if( *pz != '_' )
			c += *pz;
	}
	return( String( c ) );
}

Message* action_message( Action* pcAction )
{
	Message* pcMsg = new Message( WM_ACTION );
	pcMsg->AddPointer( "action", pcAction );
	pcMsg->AddString( "name", pcAction->GetName() );
	return( pcMsg );
}

// A menu item that follows its action
class ActionMenuItem : public MenuItem
{
public:
	ActionMenuItem( Action* pcAction, bool bImage )
		: MenuItem( pcAction->GetPlainLabel(), action_message( pcAction ), pcAction->GetShortcut(), bImage ? pcAction->MakeImage() : NULL )
	{
		m_pcAction = pcAction;
		m_bImage = bImage;
		SetAction( pcAction );
		SetEnable( pcAction->IsEnabled() );
		m_nHandler = pcAction->AddChangeHandler( [this]( Action& a, uint32 nChanged ) { _Changed( a, nChanged ); } );
	}
	~ActionMenuItem()
	{
		if( m_pcAction != NULL )
			m_pcAction->RemoveChangeHandler( m_nHandler );
	}
private:
	void _Changed( Action& a, uint32 nChanged )
	{
		if( nChanged & Action::CHANGED_DESTROYED )
		{
			m_pcAction = NULL;
			SetAction( NULL );
			return;
		}
		if( nChanged & Action::CHANGED_LABEL )
			SetLabel( a.GetPlainLabel() );
		if( nChanged & Action::CHANGED_SHORTCUT )
			SetShortcut( a.GetShortcut() );
		if( ( nChanged & Action::CHANGED_ICON ) && m_bImage )
			SetImage( a.MakeImage(), true );
		if( nChanged & Action::CHANGED_ENABLED )
			SetEnable( a.IsEnabled() );
	}
	Action* m_pcAction;
	int m_nHandler;
	bool m_bImage;
};

// A check item that follows its action
class ActionCheckItem : public CheckMenu
{
public:
	ActionCheckItem( Action* pcAction )
		: CheckMenu( pcAction->GetPlainLabel(), action_message( pcAction ), pcAction->IsChecked() )
	{
		m_pcAction = pcAction;
		SetAction( pcAction );
		SetEnable( pcAction->IsEnabled() );
		m_nHandler = pcAction->AddChangeHandler( [this]( Action& a, uint32 nChanged ) { _Changed( a, nChanged ); } );
	}
	~ActionCheckItem()
	{
		if( m_pcAction != NULL )
			m_pcAction->RemoveChangeHandler( m_nHandler );
	}
	// The action flips itself (Action::Trigger()), and then this
	virtual bool Invoked( Message* pcMessage )
	{
		return( true );
	}
private:
	void _Changed( Action& a, uint32 nChanged )
	{
		if( nChanged & Action::CHANGED_DESTROYED )
		{
			m_pcAction = NULL;
			SetAction( NULL );
			return;
		}
		if( nChanged & Action::CHANGED_LABEL )
			SetLabel( a.GetPlainLabel() );
		if( nChanged & Action::CHANGED_ENABLED )
			SetEnable( a.IsEnabled() );
		if( nChanged & Action::CHANGED_CHECKED )
		{
			SetChecked( a.IsChecked() );
			Draw();
		}
	}
	Action* m_pcAction;
	int m_nHandler;
};

// A toolbar button that follows its action
class ActionButton : public Button
{
public:
	ActionButton( Action* pcAction, bool bImage, bool bShortLabel )
		: Button( Rect(), pcAction->GetName(), "", action_message( pcAction ) )
	{
		m_pcAction = pcAction;
		m_bImage = bImage;
		m_bShortLabel = bShortLabel;
		SetStyle( STYLE_FLAT );
		SetIconPosition( ICON_TOP );
		if( pcAction->IsCheckable() )
		{
			SetInputMode( InputModeToggle );
			SetValue( pcAction->IsChecked(), false );
		}
		_Changed( *pcAction, Action::CHANGED_LABEL | Action::CHANGED_TIP | Action::CHANGED_ICON | Action::CHANGED_ENABLED );
		m_nHandler = pcAction->AddChangeHandler( [this]( Action& a, uint32 nChanged ) { _Changed( a, nChanged ); } );
	}
	~ActionButton()
	{
		if( m_pcAction != NULL )
			m_pcAction->RemoveChangeHandler( m_nHandler );
	}
private:
	void _Changed( Action& a, uint32 nChanged )
	{
		if( nChanged & Action::CHANGED_DESTROYED )
		{
			m_pcAction = NULL;
			return;
		}
		if( nChanged & Action::CHANGED_LABEL )
			SetLabel( m_bShortLabel && a.GetShortLabel() != "" ? a.GetShortLabel() : a.GetPlainLabel() );
		if( nChanged & ( Action::CHANGED_TIP | Action::CHANGED_SHORTCUT ) )
		{
			String cTip = a.GetTip() != "" ? a.GetTip() : a.GetPlainLabel();
			if( a.GetShortcut() != "" )
				cTip += String( " (" ) + a.GetShortcut() + ")";
			SetToolTip( cTip );
		}
		if( ( nChanged & Action::CHANGED_ICON ) && m_bImage )
			SetIcon( a.MakeImage() );
		if( nChanged & Action::CHANGED_ENABLED )
			SetEnable( a.IsEnabled() );
		if( ( nChanged & Action::CHANGED_CHECKED ) && a.IsCheckable() )
			SetValue( a.IsChecked(), false );
	}
	Action* m_pcAction;
	int m_nHandler;
	bool m_bImage;
	bool m_bShortLabel;
};

}

Action::Action( const String& cCategory, const String& cName, const String& cLabel, int nCode,
				const String& cTip, const String& cShortcut, const String& cShortLabel, Image* pcImage )
{
	m = new Private;
	g_cActionsLock.Lock();
	g_cActions.insert( this );
	g_cActionsLock.Unlock();
	m->cCategory = cCategory;
	m->cName = cName;
	m->cLabel = cLabel;
	m->cTip = cTip;
	m->cShortcut = cShortcut;
	m->cShortLabel = cShortLabel;
	m->pcImage = pcImage;
	if( nCode != 0 )
		m->pcMessage = new Message( nCode );
}

Action::Action( const String& cCategory, const String& cName, int nCode )
{
	m = new Private;
	g_cActionsLock.Lock();
	g_cActions.insert( this );
	g_cActionsLock.Unlock();
	m->cCategory = cCategory;
	m->cName = cName;
	m->cLabel = cName;
	if( nCode != 0 )
		m->pcMessage = new Message( nCode );
}

Action::Action( const String& cCategory, const String& cName, const String& cLabel, Message* pcMessage )
{
	m = new Private;
	g_cActionsLock.Lock();
	g_cActions.insert( this );
	g_cActionsLock.Unlock();
	m->cCategory = cCategory;
	m->cName = cName;
	m->cLabel = cLabel;
	m->pcMessage = pcMessage;
}

Action::Action( const Action& cOther )
{
	m = new Private;
	g_cActionsLock.Lock();
	g_cActions.insert( this );
	g_cActionsLock.Unlock();
	m->CopyFrom( *cOther.m );
}

Action& Action::operator=( const Action& cOther )
{
	if( this != &cOther )
	{
		m->CopyFrom( *cOther.m );
		_Changed( CHANGED_LABEL | CHANGED_TIP | CHANGED_SHORTCUT | CHANGED_ICON | CHANGED_ENABLED |
				  CHANGED_VISIBLE | CHANGED_CHECKED | CHANGED_OTHER );
	}
	return( *this );
}

Action::~Action()
{
	g_cActionsLock.Lock();
	g_cActions.erase( this );
	g_cActionsLock.Unlock();
	_Changed( CHANGED_DESTROYED );
	delete m->pcImage;
	delete m->pcMessage;
	delete m;
}

void Action::_Changed( uint32 nChanged )
{
	// A handler may remove itself (or another): walk a copy of the ids
	std::vector<int> cIds;
	for( std::map<int, ChangeHandler>::iterator i = m->cHandlers.begin(); i != m->cHandlers.end(); ++i )
		cIds.push_back( i->first );
	for( size_t i = 0; i < cIds.size(); ++i )
	{
		std::map<int, ChangeHandler>::iterator j = m->cHandlers.find( cIds[i] );
		if( j != m->cHandlers.end() )
		{
			ChangeHandler fn = j->second;
			fn( *this, nChanged );
		}
	}
}

#define ACTION_SETTER( Type, Field, Setter, Getter, Flag ) \
	Type Action::Getter() const { return( m->Field ); } \
	Action& Action::Setter( const Type& v ) \
	{ \
		if( !( m->Field == v ) ) { m->Field = v; _Changed( Flag ); } \
		return( *this ); \
	}

ACTION_SETTER( String, cCategory, SetCategory, GetCategory, CHANGED_OTHER )
ACTION_SETTER( String, cName, SetName, GetName, CHANGED_OTHER )
ACTION_SETTER( String, cLabel, SetLabel, GetLabel, CHANGED_LABEL )
ACTION_SETTER( String, cShortLabel, SetShortLabel, GetShortLabel, CHANGED_LABEL )
ACTION_SETTER( String, cTip, SetTip, GetTip, CHANGED_TIP )
ACTION_SETTER( String, cShortcut, SetShortcut, GetShortcut, CHANGED_SHORTCUT )
ACTION_SETTER( String, cIcon, SetIcon, GetIcon, CHANGED_ICON )
ACTION_SETTER( String, cGroup, SetRadioGroup, GetRadioGroup, CHANGED_OTHER )

String Action::GetPlainLabel() const
{
	return( plain_label( m->cLabel ) );
}

Image* Action::GetImage() const
{
	return( m->pcImage );
}

Action& Action::SetImage( Image* pcImage )
{
	if( pcImage != m->pcImage )
	{
		delete m->pcImage;
		m->pcImage = pcImage;
		_Changed( CHANGED_ICON );
	}
	return( *this );
}

Image* Action::MakeImage() const
{
	if( m->cIcon != "" )
	{
		if( strchr( m->cIcon.c_str(), '/' ) != NULL )
			return( VectorImage::Load( m->cIcon ) );
		// A theme icon the theme hasn't drawn would leave a gap
		VectorImage* pcIcon = VectorImage::FromTheme( m->cIcon );
		if( !pcIcon->IsValid() )
		{
			delete pcIcon;
			return( NULL );
		}
		return( pcIcon );
	}
	if( const VectorImage* pcVector = dynamic_cast<const VectorImage*>( m->pcImage ) )
		return( new VectorImage( *pcVector ) );
	if( const BitmapImage* pcBitmap = dynamic_cast<const BitmapImage*>( m->pcImage ) )
		return( new BitmapImage( *pcBitmap ) );
	return( NULL );
}

bool Action::IsEnabled() const
{
	return( m->bEnabled );
}

Action& Action::SetEnable( bool bEnabled )
{
	if( bEnabled != m->bEnabled )
	{
		m->bEnabled = bEnabled;
		_Changed( CHANGED_ENABLED );
	}
	return( *this );
}

bool Action::IsVisible() const
{
	return( m->bVisible );
}

Action& Action::SetVisible( bool bVisible )
{
	if( bVisible != m->bVisible )
	{
		m->bVisible = bVisible;
		_Changed( CHANGED_VISIBLE );
	}
	return( *this );
}

bool Action::IsCheckable() const
{
	return( m->bCheckable );
}

Action& Action::SetCheckable( bool bCheckable )
{
	if( bCheckable != m->bCheckable )
	{
		m->bCheckable = bCheckable;
		_Changed( CHANGED_OTHER );
	}
	return( *this );
}

bool Action::IsChecked() const
{
	return( m->bChecked );
}

Action& Action::SetChecked( bool bChecked )
{
	if( bChecked != m->bChecked )
	{
		m->bChecked = bChecked;
		_Changed( CHANGED_CHECKED );
	}
	return( *this );
}

Action& Action::SetMutuallyExclusive( bool bExclusive )
{
	if( bExclusive )
		SetCheckable( true );
	return( SetRadioGroup( bExclusive ? m->cCategory : String( "" ) ) );
}

bool Action::IsMutuallyExclusive() const
{
	return( m->cGroup != "" );
}

int Action::GetCode() const
{
	return( m->pcMessage != NULL ? m->pcMessage->GetCode() : 0 );
}

Action& Action::SetCode( int nCode )
{
	return( SetMessage( nCode != 0 ? new Message( nCode ) : NULL ) );
}

Message* Action::GetMessage() const
{
	return( m->pcMessage );
}

Action& Action::SetMessage( Message* pcMessage )
{
	if( pcMessage != m->pcMessage )
	{
		delete m->pcMessage;
		m->pcMessage = pcMessage;
		_Changed( CHANGED_OTHER );
	}
	return( *this );
}

Handler* Action::GetTarget() const
{
	return( m->pcTarget );
}

Action& Action::SetTarget( Handler* pcTarget )
{
	m->pcTarget = pcTarget;
	return( *this );
}

Action& Action::SetHandler( TriggerHandler fnHandler )
{
	m->fnTrigger = fnHandler;
	return( *this );
}

void Action::Trigger( Handler* pcDefaultTarget )
{
	if( !m->bEnabled )
		return;
	if( m->bCheckable && m->cGroup != "" )
	{
		// A radio item: the others in its group go off
		SetChecked( true );
		std::vector<Action*> cOthers;
		g_cActionsLock.Lock();
		for( std::set<Action*>::iterator i = g_cActions.begin(); i != g_cActions.end(); ++i )
			if( *i != this && ( *i )->m->bCheckable && ( *i )->m->cGroup == m->cGroup )
				cOthers.push_back( *i );
		g_cActionsLock.Unlock();
		for( size_t i = 0; i < cOthers.size(); ++i )
			cOthers[i]->SetChecked( false );
	}
	else if( m->bCheckable )
		SetChecked( !m->bChecked );
	if( m->fnTrigger )
		m->fnTrigger( *this );
	if( m->pcMessage != NULL )
	{
		Handler* pcTarget = m->pcTarget != NULL ? m->pcTarget : pcDefaultTarget;
		Looper* pcLooper = pcTarget != NULL ? pcTarget->GetLooper() : NULL;
		if( pcLooper != NULL )
		{
			Message cMsg( *m->pcMessage );
			cMsg.AddString( "action", m->cName );
			if( m->bCheckable )
				cMsg.AddBool( "checked", m->bChecked );
			pcLooper->PostMessage( &cMsg, pcTarget );
		}
	}
}

int Action::AddChangeHandler( ChangeHandler fnHandler )
{
	int nId = m->nNextHandler++;
	m->cHandlers[nId] = fnHandler;
	return( nId );
}

void Action::RemoveChangeHandler( int nId )
{
	m->cHandlers.erase( nId );
}

MenuItem* Action::AsMenuItem( bool bShowImage )
{
	if( m->bCheckable )
		return( new ActionCheckItem( this ) );
	return( new ActionMenuItem( this, bShowImage ) );
}

Button* Action::AsButton( bool bShowImage, bool bShortLabel )
{
	return( new ActionButton( this, bShowImage, bShortLabel ) );
}

Action* Action::FromMessage( const Message* pcMessage )
{
	void* pAction = NULL;
	if( pcMessage == NULL || pcMessage->GetCode() != WM_ACTION || pcMessage->FindPointer( "action", &pAction ) != 0 )
		return( NULL );
	AutoLocker cLock( &g_cActionsLock );
	if( g_cActions.find( ( Action* )pAction ) == g_cActions.end() )
		return( NULL );
	return( ( Action* )pAction );
}
