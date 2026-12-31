/*	============ */
/*	Include files */
/*	============ */
#include "dxstdafx.h"

#include "StuntCarRacer.h"
#include "Track.h"
#include "menu.h"
#ifdef USE_SDL2
#include "core/replay.h"
#define	RECORDED	(ReplayMode != REPLAY_OFF)	// recording, or playing a recording
#else
#define	RECORDED	(false)
#endif
#ifdef USE_GPU
#include "render/gpu/bbc_frame.h"
#else
#define	FrameControlsShown()	(false)
#define	FrameCloseControls()
#endif

extern GameModeType GameMode;
extern bool bPaused, bSuperLeague;
extern long TrackID;

typedef struct
	{
	const WCHAR *text;
	void (*choose)(void);
	} MENU_ROW;

static void ShowSettings (void)
	{
	OpenMenuPage(MENU_SETTINGS);
	}

static const MENU_ROW MainRows[] = {
	{L"Practice", ShowTrackMenu},
	{L"Settings", ShowSettings},
#ifndef __EMSCRIPTEN__		// a web page can't be quit
	{L"Quit", QuitGame}
#endif
};

// With a recording: it would need to know the settings, and which of them this build has
static const MENU_ROW RecordedMainRows[] = {
	{L"Practice", ShowTrackMenu},
	{L"Quit", QuitGame}
};

static const MENU_ROW PreviewRows[] = {
	{L"Start race", StartRace},
	{L"Back", ShowTrackMenu}
};

static const MENU_ROW PausedRows[] = {
	{L"Continue", ContinueRace},
	{L"Turn the car round", TurnCarRound},
	{L"Start again", RestartRace},
	{L"Choose a track", ShowTrackMenu}
};

static const MENU_ROW GameOverRows[] = {
	{L"Race again", RestartRace},
	{L"Choose a track", ShowTrackMenu},
	{L"Main menu", ShowMainMenu}
};

#define	NUM_ROWS(rows)	((long)(sizeof(rows) / sizeof(rows[0])))

// Rows of the main menu
#define	SETTINGS_ROW	(1)
#define	QUIT_ROW		(RECORDED ? 1 : 2)

// Rows of the track menu
#define	LEAGUE_ROW		(0)
#define	FIRST_TRACK_ROW	(1)
#define	TRACKS_BACK_ROW	(FIRST_TRACK_ROW + NUM_TRACKS)

// Rows of the settings page, where the ones that this build can't use are left out
static const struct
	{
	const WCHAR *text;
	SettingType setting;
	} SettingRows[] = {
	{L"Picture", SETTING_PICTURE},
	{L"Smooth drawing", SETTING_SMOOTH},
	{L"Damage wrecks the car", SETTING_WRECK},
	{L"Crane", SETTING_CRANE},
	{L"Faster falls", SETTING_FAST_FALLS},
	{L"Scenery", SETTING_SCENERY},
	{L"Sounds", SETTING_SOUNDS},				// only one of these three is used at a time
	{L"Sounds", SETTING_HIRES_PICTURE_SOUNDS},
	{L"Sounds", SETTING_CLASSIC_PICTURE_SOUNDS},
	{L"Sound volume", SETTING_VOLUME}
};

static MenuPageType trackMenuPage = MENU_MAIN;
static long bar = 0;

// The setting in a row of the settings page, or NUM_SETTINGS for the Back row
static SettingType GetRowSetting (long row, const WCHAR **text)
	{
	for (long i = 0; i < NUM_ROWS(SettingRows); i++)
		{
		if (!IsSettingUsed(SettingRows[i].setting))
			continue;
		if (row-- == 0)
			{
			*text = SettingRows[i].text;
			return SettingRows[i].setting;
			}
		}
	*text = L"Back";
	return NUM_SETTINGS;
	}

// The hi-res picture has fewer settings. When the picture changes, the bar stays on the same row
static void KeepSettingsBar (bool opened)
	{
	static long previousRows = 0;
	static const WCHAR *previousText = L"";
	const WCHAR *text;
	long rows = 0;

	while (GetRowSetting(rows, &text) != NUM_SETTINGS) ++rows;
	if (!opened && (rows != previousRows))
		for (bar = 0; (bar < rows) && (GetRowSetting(bar, &text) != NUM_SETTINGS) && wcscmp(text, previousText); ++bar);
	previousRows = rows;
	GetRowSetting(bar, &previousText);
	}

/*	======================================================================================= */
/*	Function:		GetMenuPage																*/
/*																							*/
/*	Description:	Which page is open. Called for every picture, also while driving, so	*/
/*					that it sees every page open and puts the bar in its first place		*/
/*	======================================================================================= */

MenuPageType GetMenuPage (void)
	{
	MenuPageType page = GetMenuPageUnderControls();
	return FrameControlsShown() ? MENU_CONTROLS : page;
	}

MenuPageType GetMenuPageUnderControls (void)
	{
	static MenuPageType previousPage = MENU_NONE;
	static long previousTrackID = NO_TRACK;
	MenuPageType page = MENU_NONE;

	switch (GameMode)
		{
		case TRACK_MENU:		page = trackMenuPage; break;
		case TRACK_PREVIEW:		page = MENU_PREVIEW; break;
		case GAME_IN_PROGRESS:	page = bPaused ? MENU_PAUSED : MENU_NONE; break;
		case GAME_OVER:			page = MENU_GAME_OVER; break;
		}

	// The track menu opens at the track, and the number keys move the bar too
	if (page != previousPage)
		bar = ((page == MENU_MAIN) && (previousPage == MENU_SETTINGS)) ? SETTINGS_ROW : 0;
	if ((page == MENU_TRACKS) && ((page != previousPage) || (TrackID != previousTrackID)))
		bar = (TrackID == NO_TRACK) ? LEAGUE_ROW : FIRST_TRACK_ROW + TrackID;
	if (page == MENU_SETTINGS)
		KeepSettingsBar(page != previousPage);

	previousPage = page;
	previousTrackID = TrackID;
	return page;
	}

void OpenMenuPage (MenuPageType page)
	{
	FrameCloseControls();
	GetMenuPage();		// see the page that is open now
	trackMenuPage = page;
	GetMenuPage();
	}

// Returns NULL for the pages whose rows are not fixed
static const MENU_ROW *GetPageRows (long *number)
	{
	const WCHAR *text;

	switch (GetMenuPage())
		{
		case MENU_MAIN:
			if (RECORDED)
				{
				*number = NUM_ROWS(RecordedMainRows);
				return RecordedMainRows;
				}
			*number = NUM_ROWS(MainRows);
			return MainRows;
		case MENU_PREVIEW:		*number = NUM_ROWS(PreviewRows);	return PreviewRows;
		case MENU_PAUSED:		*number = NUM_ROWS(PausedRows);		return PausedRows;
		case MENU_GAME_OVER:	*number = NUM_ROWS(GameOverRows);	return GameOverRows;
		case MENU_TRACKS:		*number = TRACKS_BACK_ROW + 1;		return NULL;
		case MENU_SETTINGS:
			for (*number = 0; GetRowSetting(*number, &text) != NUM_SETTINGS; ++*number);
			++*number;		// Back
			return NULL;
		default:				*number = 0;						return NULL;
		}
	}

/*	======================================================================================= */
/*	Function:		GetMenuBar, GetMenuRows, GetMenuRowParts, GetMenuText, GetMenuValue		*/
/*																							*/
/*	Description:	What to draw															*/
/*	======================================================================================= */

long GetMenuBar (void)
	{
	GetMenuPage();
	return bar;
	}

long GetMenuRows (void)
	{
	long number;
	GetPageRows(&number);
	return number;
	}

void GetMenuRowParts (long row, MenuRowParts *parts)
	{
	long number;
	const MENU_ROW *rows = GetPageRows(&number);
	const WCHAR *name = L"Back";
	SettingType setting = NUM_SETTINGS;

	parts->key[0] = parts->value[0] = 0;
	if (rows)
		name = rows[row].text;
	else if (GetMenuPage() == MENU_SETTINGS)
		setting = GetRowSetting(row, &name);
	else if (row == LEAGUE_ROW)
		{
		name = L"League";
		StringCchPrintf( parts->key, MAX_MENU_KEY, L"L" );
		StringCchPrintf( parts->value, MAX_MENU_VALUE, L"%ls", bSuperLeague ? L"Super" : L"Standard" );
		}
	else if (row < TRACKS_BACK_ROW)
		{
		name = GetTrackName(row - FIRST_TRACK_ROW);
		StringCchPrintf( parts->key, MAX_MENU_KEY, L"%ld", row - FIRST_TRACK_ROW + 1 );
		}
	StringCchPrintf( parts->name, MAX_MENU_NAME, L"%ls", name );

	if (setting == NUM_SETTINGS)
		return;
	const long value = GetGameSetting(setting);
	if ((setting == SETTING_PICTURE) || (setting == SETTING_SOUNDS) ||
		(setting == SETTING_HIRES_PICTURE_SOUNDS) || (setting == SETTING_CLASSIC_PICTURE_SOUNDS))
		StringCchPrintf( parts->value, MAX_MENU_VALUE, L"%ls", value ? L"Hi-res" : L"Classic" );
	else if (GetSettingMaximum(setting) == 1)
		StringCchPrintf( parts->value, MAX_MENU_VALUE, L"%ls", value ? L"On" : L"Off" );
	else
		StringCchPrintf( parts->value, MAX_MENU_VALUE, L"%ld", value );
	}

void GetMenuText (long row, WCHAR *text)
	{
	MenuRowParts parts;
	GetMenuRowParts(row, &parts);

	if (GetMenuPage() != MENU_TRACKS)
		StringCchPrintf( text, MAX_MENU_TEXT, L"%ls", parts.name );
	else if (parts.value[0])
		StringCchPrintf( text, MAX_MENU_TEXT, L"%ls  < %ls >", parts.name, parts.value );
	else if (parts.key[0])
		StringCchPrintf( text, MAX_MENU_TEXT, L"'%ls' -  %ls", parts.key, parts.name );
	else
		StringCchPrintf( text, MAX_MENU_TEXT, L"%ls", parts.name );
	}

bool GetMenuValue (long row, WCHAR *text)
	{
	MenuRowParts parts;
	GetMenuRowParts(row, &parts);

	if ((GetMenuPage() != MENU_SETTINGS) || !parts.value[0])
		return false;
	StringCchPrintf( text, MAX_MENU_TEXT, L"< %ls >", parts.value );
	return true;
	}

/*	======================================================================================= */
/*	Function:		MenuAction																*/
/*																							*/
/*	Description:	Move the bar, or do what the row says									*/
/*	======================================================================================= */

static void TrackMenuAction (MenuActionType action)
	{
	switch (action)
		{
		case MENU_LEFT:
		case MENU_RIGHT:
			if (bar == LEAGUE_ROW) SwitchLeague();
			break;

		case MENU_CHOOSE:
			if (bar == LEAGUE_ROW) SwitchLeague();
			else if (bar == TRACKS_BACK_ROW) ShowMainMenu();
			else ShowTrackPreview();
			break;

		case MENU_BACK:
			ShowMainMenu();
			break;

		default:
			// Show the track that the bar is on now
			if ((bar >= FIRST_TRACK_ROW) && (bar < TRACKS_BACK_ROW) && (bar - FIRST_TRACK_ROW != TrackID))
				SelectTrack(bar - FIRST_TRACK_ROW);
			break;
		}
	}

static void SettingsAction (MenuActionType action)
	{
	const WCHAR *text;
	const SettingType setting = GetRowSetting(bar, &text);

	if ((action == MENU_BACK) || ((action == MENU_CHOOSE) && (setting == NUM_SETTINGS)))
		{
		ShowMainMenu();
		return;
		}
	if ((setting == NUM_SETTINGS) || (action == MENU_UP) || (action == MENU_DOWN))
		return;

	const long minimum = GetSettingMinimum(setting), maximum = GetSettingMaximum(setting);
	long value = GetGameSetting(setting) + ((action == MENU_LEFT) ? -1 : 1);

	// Left and right stop at the ends, except that On and Off just change. Choosing goes round
	if ((maximum - minimum == 1) || (action == MENU_CHOOSE))
		value = (value > maximum) ? minimum : (value < minimum) ? maximum : value;
	if ((value >= minimum) && (value <= maximum))
		ChangeGameSetting(setting, value);
	}

bool MenuAction (MenuActionType action)
	{
	long number;
	const MENU_ROW *rows = GetPageRows(&number);
	MenuPageType page = GetMenuPage();

	if (page == MENU_NONE)
		return false;
	if (page == MENU_CONTROLS)		// it covers the menu, which must not change unseen
		{
		if ((action == MENU_CHOOSE) || (action == MENU_BACK)) FrameCloseControls();
		return true;
		}

	if ((action == MENU_UP) && (bar > 0)) --bar;
	if ((action == MENU_DOWN) && (bar < number - 1)) ++bar;

	if (page == MENU_TRACKS)
		TrackMenuAction(action);
	else if (page == MENU_SETTINGS)
		SettingsAction(action);
	else if (action == MENU_CHOOSE)
		rows[bar].choose();
	else if (action == MENU_BACK)
		{
		// On the main menu only the way to Quit, so that one press too many doesn't end the game
		if (page == MENU_MAIN) { if (number > QUIT_ROW) bar = QUIT_ROW; }
		else if (page == MENU_PAUSED) ContinueRace();
		else ShowTrackMenu();
		}
	return true;
	}

/*	======================================================================================= */
/*	Function:		MenuKeyDown, MenuKeyUp, MenuKeysReleased								*/
/*																							*/
/*	Description:	The menu keys on the keyboard											*/
/*	======================================================================================= */

#define	MAX_HELD_KEYS	(8)

static struct
	{
	UINT key;		// 0 = free
	bool used;		// by a menu
	} HeldKeys[MAX_HELD_KEYS];

bool MenuKeyDown (UINT key, MenuActionType action)
	{
	long i, free = -1;

	for (i = 0; i < MAX_HELD_KEYS; i++)
		{
		if (HeldKeys[i].key == key)
			return HeldKeys[i].used;	// the key is repeating
		if (HeldKeys[i].key == 0)
			free = i;
		}

	bool used;
	if ((action == MENU_BACK) && (GetMenuPage() == MENU_NONE))
		{
		PauseRace();
		used = true;
		}
	else if ((action == MENU_BACK) && (GetMenuPage() == MENU_MAIN) && (bar == QUIT_ROW))
		{
		QuitGame();
		used = true;
		}
	else
		used = MenuAction(action);

	if (free >= 0)
		{
		HeldKeys[free].key = key;
		HeldKeys[free].used = used;
		}
	return used;
	}

void MenuKeyUp (UINT key)
	{
	for (long i = 0; i < MAX_HELD_KEYS; i++)
		if (HeldKeys[i].key == key) HeldKeys[i].key = 0;
	}

void MenuKeysReleased (void)
	{
	for (long i = 0; i < MAX_HELD_KEYS; i++)
		HeldKeys[i].key = 0;
	}
