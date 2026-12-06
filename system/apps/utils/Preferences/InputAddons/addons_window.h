/*
 *  InputAddons: turn the input server's add-ons on or off.
 *
 *  Lists every file in /system/drivers/servers/inputserver/{devices,methods,
 *  filters} with whether it is enabled and whether it is running, through
 *  os::AddonManager (libinputserver). Ticking "Enabled" (or double-clicking a
 *  row) changes it: with the input server running the add-on is loaded or
 *  unloaded at once, and the choice is saved in
 *  /system/config/inputserver/Settings either way.
 */
#ifndef __F_INPUTADDONS_WINDOW_H__
#define __F_INPUTADDONS_WINDOW_H__

#include <gui/window.h>
#include <gui/listview.h>
#include <gui/button.h>
#include <gui/checkbox.h>
#include <gui/stringview.h>
#include <util/message.h>
#include <util/string.h>
#include <servers/inputserver/addonmanager.h>

class AddonsWindow : public os::Window
{
public:
	AddonsWindow( const os::Rect &cFrame );
	virtual ~AddonsWindow();

	virtual void HandleMessage( os::Message *pcMessage );
	virtual bool OkToQuit();

private:
	void Refresh();
	const os::InputAddonInfo *Selected() const;
	void ShowSelection();
	void UpdateRow( int nRow );
	void RequestEnabled( bool bEnabled );
	void Apply( os::InputAddonType eType, const os::String &cName, bool bEnabled );
	void SetStatus( const os::String &cText );

	os::AddonManager *m_pcManager;

	/* The one the "disable a device?" alert is about */
	os::InputAddonType m_ePendingType;
	os::String m_cPendingName;

	os::ListView *m_pcList;
	os::CheckBox *m_pcEnabled;
	os::Button *m_pcRefresh;
	os::StringView *m_pcPath;
	os::StringView *m_pcStatus;
};

#endif /* __F_INPUTADDONS_WINDOW_H__ */
