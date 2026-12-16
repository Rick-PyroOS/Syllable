#ifndef __SETTINGS__H__
#define __SETTINGS__H__

#include <storage/nodemonitor.h>
#include <util/message.h>
#include <util/handler.h>
#include <util/settings.h>

/*
 * App settings (~/Settings/assistant/Settings). Lives on the App looper:
 * call get() only from the App thread. When the file changes it reloads its
 * own copy and tells the ProviderThread, which keeps a copy of its own, so
 * no Settings object is ever shared between threads.
 */
class SettingsHandler : public os::Handler
{
public:
	SettingsHandler();
	~SettingsHandler();
	static SettingsHandler* GetInstance() {
		return s_mpcInstance;
	}
	/* Call after the handler has been added to a looper */
	status_t Watch();
public:
	bool ShowCalendarEvents() const;
	void SetShowCalendarEvents(bool bShowCalendarEvents);
	bool ShowSuggestions() const;
	void SetShowSuggestions(bool bShowSuggestions);
	bool ShowFavourites() const;
	void SetShowFavourites(bool bShowFavourites);
	bool ShowCommands() const;
	void SetShowCommands(bool bShowCommands);
	bool ShowFiles() const;
	void SetShowFiles(bool bShowFiles);

	bool ShowApplications() const;
	void SetShowApplications(bool showApplications);

	const std::vector<os::String> &Favourites() const;
	void AddFavourite(const os::String&);
private:
	void HandleMessage(os::Message*);
	void _LoadSettings();
	void _SaveSettings();
	void _WatchFile();
private:
	class Private;
	Private* m;
private:
	os::Settings* m_cSettings;
	os::NodeMonitor* m_pcWatchMonitor;
	os::NodeMonitor* m_pcFileMonitor;
	static SettingsHandler* s_mpcInstance;
};


#endif
