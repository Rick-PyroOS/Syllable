#include "top_view.h"
#include <util/message.h>
#include <gui/layoutview.h>
#include "messages.h"
#include "./providers/provider.h"
#include "provider_thread.h"
#include <util/application.h>
#include <util/messenger.h>
#include <sys/debug.h>
#include "settings.h"
using namespace assistant;

enum
{
	TIMER_QUERY = 1
};

/* Wait this long after the last keystroke before searching */
static const bigtime_t QUERY_DELAY = 250000;
static const uint MAX_RESULTS = 20;


TopView::TopView( os::Window* parent, const os::Rect& cFrame ) : os::View( cFrame, "assistant_topmost", os::CF_FOLLOW_ALL ), m_nGeneration( 0 )
{
	m_pcParent = parent;
	m_sPreviousEvent = os::KeyEvent{};
	_Layout();
}

void TopView::_Layout()
{
	os::Rect frame = GetBounds();

	m_pcRoot = new os::VLayoutNode( "root" );
	m_pcLayoutView = new os::LayoutView( frame, "", m_pcRoot, os::CF_FOLLOW_ALL );

	os::HLayoutNode* node1 = new os::HLayoutNode( "text_node" );

	m_pcSearchField = new os::TextField( os::Rect(), "text", "", NULL, os::CF_FOLLOW_ALL );
	m_pcSearchField->SetFrameless( true );
	m_pcSearchField->SetIcon( os::TextField::SIDE_LEADING, os::TextField::ICON_SEARCH );
	m_pcSearchField->SetPlaceholder( "Search for apps or commands..." );
	m_pcSearchField->SetFontDescription( "Inter 16" );
	m_pcSearchField->on_cancel( [this]()
		{
			m_pcCommandModel->Clear();
			m_pcSearchField->SetText("",false);
		});
	m_pcSearchField->on_changed( [this]( const os::String& cText )
		{
			printf( "changed: %s\n", cText.c_str() );
			_Query();
		});

	node1->AddChild( m_pcSearchField );


	os::HLayoutNode* node2 = new os::HLayoutNode( "list_node" );

	m_pcCommandModel = new os::VectorItemModel();
	m_pcItemList = new os::ItemList( os::Rect(), "Command List", m_pcCommandModel, os::CF_FOLLOW_ALL );
	_FillSuggestionsAndFavourites();

	m_pcItemList->on_selection_changed( [this]()
		{
		os::ItemIndex n = m_pcItemList->GetSelected();
		if (n >= 0)
			printf("%s\n",m_pcCommandModel->At(n).cTitle.c_str()); } );

	m_pcItemList->on_invoke( [this]( os::ItemIndex n )
		{ printf( "invoked: %s\n", m_pcCommandModel->At( n ).cTitle.c_str() ); } );

	node2->AddChild( m_pcItemList );


	m_pcRoot->AddChild( new os::VLayoutSpacer( "", 2, 2 ) );
	m_pcRoot->AddChild( node1 );
	m_pcRoot->AddChild( new os::VLayoutSpacer( "", 2, 2 ) );
	m_pcRoot->AddChild( node2 );

	m_pcLayoutView->SetRoot( m_pcRoot );
	AddChild( m_pcLayoutView );



	this->on_key_down( [this]( const os::KeyEvent& sEvent )
		{
			if( sEvent.pzString[0] == os::VK_ESCAPE && sEvent.pzString[1] == '\0' )
			{
				sEvent.Accept();
				if (m_sPreviousEvent.pzString[0] == os::VK_ESCAPE){
					m_pcParent->Hide();
				}
				else{
					m_pcParent->PostMessage( new os::Message( M_CHANGED ), this );
				}	
			}


			else if( sEvent.pzString[0] == os::VK_DOWN_ARROW || sEvent.pzString[0] == os::VK_UP_ARROW )
			{
				os::Message cMessage( M_CYCLE );
				cMessage.AddString( "_raw", sEvent.pzRawString );
				cMessage.AddString( "_key", sEvent.pzString );
				cMessage.AddInt32( "_qual", sEvent.nQualifiers );
				m_pcItemList->MakeFocus( true );
			}

			else if( sEvent.pzString[0] == os::VK_ENTER )
			{
				m_pcItemList->KeyDown( sEvent.pzString, sEvent.pzRawString, sEvent.nQualifiers );
			}

			m_sPreviousEvent = sEvent;

		} );
}

void TopView::_FillSuggestionsAndFavourites()
{
	std::vector<os::ItemData> cItems;

	os::ItemData sSection{};
	sSection.eKind = os::ItemData::SECTION;

	SettingsHandler* settingsHandler = SettingsHandler::GetInstance();

	if( settingsHandler->ShowCalendarEvents() )
	{
		sSection.cTitle = "Upcoming Events";
		cItems.push_back( sSection );
		_BuildCalendarEvents();
	}

	if( settingsHandler->ShowSuggestions() )
	{
		sSection.cTitle = "Suggestions";
		cItems.push_back( sSection );
		_BuildSuggestions();
	}


	if( settingsHandler->ShowFavourites() )
	{
		sSection.cTitle = "Favourites";
		cItems.push_back( sSection );
		_BuildFavourites();
	}


	if( settingsHandler->ShowApplications() )
	{
		sSection.cTitle = "Applications";
		cItems.push_back( sSection );
		_BuildApplications();
	}

	m_pcCommandModel->Assign( cItems );
	m_pcItemList->SetModel( m_pcCommandModel );
}

void TopView::_BuildCalendarEvents()
{
}

void TopView::_BuildApplications()
{
}

void TopView::_BuildFavourites()
{
}
void TopView::_BuildSuggestions()
{
}

os::Point TopView::GetPreferredSize( bool max )
{
	return m_pcLayoutView->GetPreferredSize( max );
}




void TopView::HandleMessage( os::Message* pcMessage )
{
	switch( pcMessage->GetCode() )
	{
		case M_ENTER:
		{
			_LaunchSelected();
			break;
		}
		case M_RESULTS:
		{
			_ShowResults( pcMessage );
			break;
		}
		case M_CHANGED:
		{
			int32 events;
			if( pcMessage->FindInt32( "events", &events ) == 0 )
			{
				//				if( events & os::TextView::EI_ESC_PRESSED )
				//				{
				//					m_pcParent->Hide();
				//					return;
				//				}
				//				if( events & os::TextView::EI_ENTER_PRESSED )
				//				{
				//					_LaunchSelected();
				//					return;
				//				}
				//				if( events & os::TextView::EI_CONTENT_CHANGED )
				//				{
				//					/* Debounce: restart the timer on every edit, search when it fires */
				//					GetLooper()->RemoveTimer( this, TIMER_QUERY );
				//					GetLooper()->AddTimer( this, TIMER_QUERY, QUERY_DELAY, true );
				//				}
			}
			break;
		}
		default:
			os::View::HandleMessage( pcMessage );
			break;
	}
}

void TopView::TimerTick( int nID )
{
	if( nID == TIMER_QUERY )
	{
		_Query();
	}
}

/* Ask the provider thread for results. The reply comes back as M_RESULTS. */
void TopView::_Query()
{
		os::String input = m_pcSearchField->GetValue().AsString();
		m_nGeneration++;

		if( input.empty() )
		{
			m_pcCommandModel->Clear();
			return;
		}

		ProviderThread* pcProviders = ProviderThread::GetInstance();
		if( pcProviders == NULL )
		{
			return;
		}

		os::Message cMessage( M_QUERY );
		cMessage.AddString( "input", input );
		cMessage.AddInt32( "generation", m_nGeneration );
		pcProviders->PostMessage( &cMessage, pcProviders, this );
}

void TopView::_ShowResults( os::Message* pcMessage )
{
	int32 nGeneration = -1;
	std::vector<Result>* pcResults = NULL;
	pcMessage->FindInt32( "generation", &nGeneration );
	if( pcMessage->FindPointer( "results", ( void** )&pcResults ) != 0 || pcResults == NULL )
	{
		return;
	}

	/* Drop answers to queries the user has already typed past */
	if( nGeneration == m_nGeneration )
	{
				m_pcItemList->ClearColumns();
				for( auto result : *pcResults )
				{
					os::ItemData data;
					data.cTitle = result.name();
					data.pcIcon = dynamic_cast<os::BitmapImage*>(result.iconPtr().get())->LockBitmap();
					data.cShortcut = "";

					m_pcCommandModel->Add(data);

				}
				if( m_pcItemList->GetColumnCount() > 0 )
				{
					m_pcItemList->Select( 0 );
				}
	}
	delete pcResults;
}

void TopView::_LaunchSelected()
{
	//	int nSelected = m_pcListView->GetLastSelected();
	//	if( nSelected < 0 && m_pcListView->GetRowCount() > 0 )
	//	{
	//		nSelected = 0;
	//	}
	//	if( nSelected < 0 )
	//	{
	//		return;
	//	}
	//
	//	/* Every row in the list is a ListViewDisplayRow */
	//	ListViewDisplayRow* node = static_cast<ListViewDisplayRow*>( m_pcListView->GetRow( nSelected ) );
	//	ProviderThread* pcProviders = ProviderThread::GetInstance();
	//	if( node == NULL || pcProviders == NULL )
	//	{
	//		return;
	//	}
	//
	//	const Result& r = node->GetResult();
	//	os::Message cMessage( M_LAUNCH );
	//	cMessage.AddString( "provider", r.provider() );
	//	cMessage.AddString( "name", r.name() );
	//	cMessage.AddString( "description", r.description() );
	//	for( std::map<os::String, os::String>::const_iterator i = r.metaData().begin(); i != r.metaData().end(); ++i )
	//	{
	//		cMessage.AddString( "meta_key", i->first );
	//		cMessage.AddString( "meta_value", i->second );
	//	}
	//	pcProviders->PostMessage( &cMessage, pcProviders );
	//	m_pcParent->Hide();
}

os::String TopView::GetContent() const
{
	return m_pcSearchField->GetValue().AsString();
}


void TopView::MakeFocus( bool bFocus )
{
	GetWindow()->Lock();
	os::View::MakeFocus( bFocus );
	GetWindow()->SetFocusChild( m_pcSearchField );
	/* Forget any search still in flight */
	GetWindow()->RemoveTimer( this, TIMER_QUERY );
	m_nGeneration++;
	m_pcRoot->Layout();
	GetWindow()->Unlock();
}
