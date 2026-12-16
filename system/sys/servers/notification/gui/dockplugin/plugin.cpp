#include <atheos/types.h>
#include <appserver/dockplugin.h>


const os::String PLUGIN_NAME="notification";


class NotificationPluginView : public os::View{
public:
    NotificationPluginView(os::DockPlugin*, os::Looper* pcApp ) : os::View(os::Rect(),"notification_plugin_view"){
    }


};




class NotificationPlugin : public os::DockPlugin
{
public:
    NotificationPlugin()
    {
        m_pcView = NULL;
    }
    ~NotificationPlugin()
    {
    }
    status_t Initialize()
    {
        m_pcView = new NotificationPluginView( this, GetApp() );
        AddView( m_pcView );
        return( 0 );
    }
    void Delete()
    {
        RemoveView( m_pcView );
    }
    os::String GetIdentifier()
    {
        return( PLUGIN_NAME );
    }
private:
    NotificationPluginView* m_pcView;
};



extern "C"
{
DockPlugin* init_dock_plugin( os::Path cPluginFile, os::Looper* pcDock )
{
    return( new NotificationPlugin() );
}
}
