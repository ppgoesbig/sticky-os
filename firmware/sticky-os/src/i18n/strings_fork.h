// This fork: strings for what the fork adds. English only for now: T() shows
// English where a language has no row. Kept apart from strings.h so upstream
// merges stay easy.
S(S_SET_CLEAN, "Screen cleaning")  // Settings, Display: how often a full refresh clears ghosts
S(S_CLEAN_OFTEN, "Often")
S(S_CLEAN_NORMAL, "Normal")
S(S_CLEAN_RARELY, "Rarely")
S(S_CLEAN_OFTEN_HINT, "Crisper, more flashing")
S(S_CLEAN_RARELY_HINT, "Less flashing, more ghosts")
S(S_ABOUT_FORK, "Fork")  // About: the label before this fork's GitHub name
S(S_SET_SCROLL, "Home scrolling")  // Settings, Display: how far home's apps move for a finger's movement
S(S_SCROLL_GENTLE, "Gentle")
S(S_SCROLL_NORMAL, "Normal")
S(S_SCROLL_FAST, "Fast")
S(S_SCROLL_GENTLE_HINT, "Moves less than your finger")
S(S_SCROLL_NORMAL_HINT, "Moves with your finger")
S(S_SCROLL_FAST_HINT, "Moves further than your finger")
S(S_SET_KEY_UP, "Hold UP opens")  // Settings, Sound and power: the app UP held for a second opens
S(S_SET_KEY_DOWN, "Hold DOWN opens")
S(S_KEY_NOTHING, "Nothing")
S(S_TIMER_FOCUS, "Focus")  // Timer: the button that starts a Pomodoro cycle (bold 12pt, ~200 px)
S(S_POMO_FOCUS_N, "Focus %d of %d")  // Timer, under the digits: which focus of the cycle
S(S_POMO_BREAK, "Break")  // Timer, under the digits
S(S_APP_HABITS, "Habits")  // the app's name: under its icon (12pt, ~180 px), the status bar
S(S_HABITS_ADD, "+ Add a habit")
S(S_HABITS_NEW, "New habit")  // the keyboard's label
S(S_HABITS_NEW_HINT, "Name it, like Walk or Read")  // the empty field
S(S_HABITS_DELETE, "Tap again to delete")
S(S_HABITS_EMPTY, "Add the things you want to do every day, then tap a circle each day you do one. The number is your streak.")
S(S_HABITS_NO_TIME, "Habits needs the date: connect to WiFi once.")
S(S_SET_SLEEP_FACE, "Sleep screen")  // Settings, Sound and power: what the screen shows while the board sleeps
S(S_SLEEP_FACE_AS_IT_WAS, "Leave it as it was")
S(S_SLEEP_FACE_CLOCK, "Clock")
S(S_SLEEP_FACE_CLOCK_HINT, "A big clock, the date and room temperature")
S(S_SET_AMBIENT, "Refresh while asleep")  // Settings: how often the sleeping board redraws its clock
S(S_AMBIENT_EVERY, "Every %d minutes")
S(S_AMBIENT_HINT, "Uses a little battery; no WiFi")
S(S_SLEEP_ROOM, "%s°%s indoors · %.0f%%")  // v1.16 sleep screen: "21.5°C indoors · 40%", 18pt
S(S_AMBIENT_MINUTE, "Every minute")  // v1.16: Refresh while asleep's choice
S(S_AMBIENT_NIGHT_HINT, "Night sky from 10 PM to 6 AM, no updates")
S(S_APP_HASS, "Smart home")  // the Home Assistant app's name: under its icon, the status bar
S(S_HASS_SETUP_TITLE, "Home Assistant")
S(S_HASS_SETUP, "Smart home shows and switches your Home Assistant lights, switches and sensors. It needs your Home Assistant's address, a long-lived access token and the entities to show.")
S(S_HASS_GETTING, "Asking Home Assistant...")
S(S_HASS_CANT, "Can't reach Home Assistant")
S(S_HASS_UNAVAILABLE, "Unavailable")
S(S_SET_CLOCK12, "12-hour time")  // Settings, Display: a switch
S(S_CLOCK12_ON, "2:30 PM")         // its value, on
S(S_CLOCK12_OFF, "14:30")          // its value, off
S(S_SET_BATTERY_PCT, "Battery percentage")  // Settings, Display: the number beside the battery in the status bar
S(S_SET_OK_BUTTON, "OK button")    // Settings, Sound and power: what the top button does
S(S_OK_SLEEP_ASK, "Press to sleep, hold to ask the AI")
S(S_OK_SLEEP_ASK_HINT, "Like a phone's side button")
S(S_OK_UPSTREAM, "Press for the app, hold for a voice note")
S(S_TAP_RETRY, "Tap to try again")  // in place of "Press OK to try again" when OK puts the board to sleep
S(S_Q_CLOSE_SWIPE, "Swipe up to close")
S(S_HOURS_BACK_TAP, "Tap the day again to go back")
S(S_TIMER_ENDS, "> %H:%M")  // Timer, under the bar: when it rings, "> 2:30 PM"
S(S_APP_ASK, "Ask")  // the AI chat app's name: under its icon (12pt, ~180 px), the status bar
S(S_ASK_EMPTY, "Ask anything")  // Ask with no chat yet, bold 24pt
S(S_ASK_EMPTY_HINT, "Hold OK and speak, or tap the keyboard")
S(S_ASK_TYPE, "Type a question")  // the keyboard's label
S(S_ASK_TYPE_HINT, "Ask anything")  // the empty field
S(S_ASK_MODEL, "AI model")  // Ask: the page that picks the model, bold 18pt
S(S_ASK_M_HAIKU, "Quick and cheap")  // under a model's name
S(S_ASK_M_EMBER11, "Free and smarter; Muse Ember backs it up")
S(S_ASK_M_EMBER, "The cheapest paid one; quick and fairly smart")
S(S_ASK_M_TERRA, "The quickest to answer")
S(S_ASK_M_NEON, "Quick, and smart for the price")
S(S_ASK_M_SOL, "The smartest for the price; slower")
S(S_ASK_M_SONNET, "Anthropic's big model; slower, costs more")
S(S_ASK_MODEL_NOTES, "Same as Notes")  // a choice: the model the notes use, its name under it
S(S_ASK_MODEL_FIXED, "Ask uses the same model as Notes. With OpenRouter as the AI service (in the setup app), you can pick one here.")
S(S_ASK_WEB, "Web search")  // a switch on the model page
S(S_ASK_WEB_HINT, "News, prices, scores, hours")
S(S_ASK_CHATS, "Chats")  // Ask: the saved chats, bold 18pt
S(S_ASK_NEW_CHAT, "New chat")
S(S_ASK_NO_CHATS, "No chats yet. Each chat is saved here after its first answer.")
S(S_ASK_N_QUESTIONS, "%ld question|%ld questions")  // plural forms: a chat's size
S(S_ASK_CLEAR, "Delete all chats")
S(S_ASK_CLEAR_SURE, "Tap again to delete all chats")
S(S_ASK_CANT_OPEN, "Couldn't open that chat.")
S(S_ASK_TURN_N, "%d of %d")  // Ask: which question of the chat is on screen, 12pt
S(S_ASK_TURN_REPLY, "%d of %d, re %d")  // the same, for a reply to an earlier question (its number last)
S(S_ASK_REPLY_HINT, "Asking now replies to question %d")  // over the strip, an earlier question on screen, 12pt
S(S_NOTE_FEATURE, "Feature request")  // Notes: what the open item is, bold 12pt
S(S_N_NOTES_SAVED_FEATURE, " Saved it as a feature request.")  // follows S_N_NOTES_NO_KEY and the like (mind the space in front)
S(S_NOTE_SELECT_HINT, "Tap items to select them")  // Notes, Select mode: the bottom line before any is picked
S(S_NOTE_N_SELECTED, "%ld selected|%ld selected")  // plural forms: how many are picked
S(S_NOTE_SEL_ALL, "All")  // Notes, Select mode: a button, bold 12pt, picks every item
S(S_NOTE_SEL_NONE, "None")  // the same button once all are picked
S(S_NOTE_DELETE_N, "Delete %d")  // a button: deletes the picked items
S(S_NOTE_DELETE_N_SURE, "Delete %d?")  // the same button, armed: tap again
S(S_NOTE_N_DELETED, "Deleted %ld item.|Deleted %ld items.")  // plural forms: the bottom line after
S(S_N_NOTES_ADDED_SHOP, " Added it to shopping.")  // follows S_N_NOTES_NO_KEY and the like (mind the space in front)
S(S_NOTE_SHOP, "Shopping")  // Notes: what the open item is, bold 12pt
S(S_NOTE_SHOP_DONE, "Shopping, bought")
S(S_NOTE_MEASURE, "Measurement")
S(S_NOTE_VOLUME, "Volume: %s")  // under a measurement's diagram; %s is like "432 L" or "35 in³"
S(S_NOTE_CHIP_ALL, "All")  // Notes: the filter buttons over the list, bold 12pt: every kind
S(S_NOTE_CHIP_TASK, "To do")  // only tasks
S(S_NOTE_CHIP_SHOP, "Shopping")
S(S_NOTE_CHIP_NOTE, "Notes")
S(S_NOTE_CHIP_MEASURE, "Measurements")
S(S_NOTE_CHIP_FEATURE, "Features")  // feature requests
S(S_NOTE_CHIP_SHOP_S, "Shop")  // the same, short, when the full ones don't fit (portrait)
S(S_NOTE_CHIP_MEASURE_S, "Sizes")
S(S_NOTE_CHIP_FEATURE_S, "Ideas")
S(S_NOTE_CHANGE_TYPE, "Change type")  // a button (a quarter of the width): Task, Shopping, Note, Measurement, Feature request in turn
S(S_NOTE_ADD_SUB, "Add subnote")  // a button (a quarter of the width): types a subnote under this note
S(S_NOTE_SUB_TYPE, "Add a subnote")  // above the keyboard, bold 12pt
S(S_NOTE_SUB_HINT, "Goes under this note")  // the empty field
S(S_NOTE_GROUP, "Group")  // Select mode: a button: the picked items go under a new note
S(S_NOTE_GROUP_TYPE, "Name the group")  // above the keyboard, bold 12pt
S(S_NOTE_GROUP_HINT, "Shopping list, for example")  // the empty field
S(S_NOTE_IN, "In: %s")  // a subnote, open: the note it's under, 12pt
S(S_NOTE_N_SUBS, "%ld subnote|%ld subnotes")  // plural forms: on a note's row and over its subnotes
S(S_NOTE_DELETE_ALL_N, "Delete all %d?")  // the Delete button, armed, on a note with subnotes: it and they
S(S_SET_BATTERY, "Battery")  // Settings, Sound and power: the battery's page, its graph and numbers
S(S_BATT_LINK, "%d%%, tap for history")  // under Battery on the main page
S(S_BATT_LINK_USB, "%d%%, on USB power")
S(S_BATT_NO_GAUGE, "Battery gauge not responding")
S(S_BATT_LAST_DAY, "Last 24 hours")  // the graph's title, bold 12pt
S(S_BATT_LAST_WEEK, "Last 7 days")
S(S_BATT_TAP_WEEK, "tap for 7 days")  // right of the title, 9pt
S(S_BATT_TAP_DAY, "tap for 24 hours")
S(S_BATT_H_AGO, "%d h ago")  // under the graph's left end, 9pt
S(S_BATT_D_AGO, "%d days ago")
S(S_BATT_NOW_X, "now")  // under the graph's right end
S(S_BATT_USB, "on USB power")  // beside a black bar: the graph's key
S(S_BATT_NONE, "No readings yet: one every 10 minutes")
S(S_BATT_NOW, "Now")
S(S_BATT_NOW_OUT, "%d%%, %s V, %d mA going out")
S(S_BATT_NOW_IN, "%d%%, charging at %d mA")
S(S_BATT_NOW_FULL, "%d%%, on USB power")
S(S_BATT_LEFT, "Time left")
S(S_BATT_LEFT_V, "About %d h %02d min, the battery's own estimate")
S(S_BATT_AWAKE, "Awake, on battery")  // over the graph's time: percent an hour while the board is on
S(S_BATT_ASLEEP, "Asleep")
S(S_BATT_RATE_MA, "%s%% an hour, %d mA on average")
S(S_BATT_RATE, "%s%% an hour")
S(S_BATT_NOT_ENOUGH, "Not enough readings yet")
S(S_BATT_HEALTH, "Battery health")
S(S_BATT_HEALTH_V, "%d%%, %d charge cycles, holds %d mAh")
S(S_SET_FILES, "Files over WiFi")  // Settings, Connections: a web page on the board, for books in and notes out
S(S_SET_FILES_HINT, "Add books, download notes")
S(S_FILES_OPEN, "On a computer or phone on the same WiFi, open this address, or scan the code:")
S(S_FILES_PIN, "PIN")  // before the 4 digits the web page asks for
S(S_FILES_ON, "It stays on while this page is open.")
S(S_FILES_STARTING, "Starting...")
S(S_FILES_NO_WIFI, "Connect to WiFi first: Settings, WiFi.")
S(S_FILES_GOT, "Got %s. It's in Books.")  // a book that arrived
S(S_FILES_SENT, "Sent %s.")  // a file the browser downloaded
S(S_FILES_NOTES_ADDED, "Added %ld item to Notes.|Added %ld items to Notes.")  // plural forms: a list sent from the browser
S(S_SET_DISPLAY_PAGE, "Display")  // Settings: a section's name, bold 12pt in a box ~260 px wide, and its page's title
S(S_SET_POWER, "Sleep and power")
S(S_SET_BUTTONS, "Buttons")
S(S_SET_AI, "AI")
S(S_SET_APPS_PAGE, "Apps")
S(S_SET_SETUP_APP, "Setup app")
S(S_SET_SETUP_APP_HINT, "Over USB or Bluetooth")
S(S_SET_ABOUT, "About")
S(S_SET_ASK_MODEL, "Ask model")  // Settings > AI: opens Ask's model page
S(S_WIFI_ON_SUM, "%s, connected")  // under WiFi: the network's name
S(S_SLEEP_AFTER_SHORT, "Sleeps after %d min")  // under Sleep and power, 9pt, ~260 px
S(S_SLEEP_NEVER_SHORT, "Never sleeps by itself")
S(S_BUTTONS_SLEEP_ASK, "OK: sleep, hold to ask")  // under Buttons, 9pt, ~260 px
S(S_BUTTONS_APP, "OK: the app, hold for a note")
S(S_VQ_SAVED, "No WiFi: saved. It goes into Notes once the board is online.")  // Notes' strip, after a voice note said offline
S(S_VQ_QUEUED, "Saved: it goes in after the note on its way now.")
S(S_VQ_FULL, "No WiFi, and no room to keep the recording.")
S(S_VQ_WAITING, "%ld voice note waits for WiFi|%ld voice notes wait for WiFi")  // plural forms: Notes' strip
S(S_NOTE_SAID, "Your words")  // an open note: over what was said, under its title, bold 9pt
S(S_REC_LEFT, "%ld second left|%ld seconds left")  // plural forms: on the Listening banner, near the end
S(S_VOICE_CANCEL, "tap here to cancel")  // on the Thinking banner over another app, 12pt
S(S_VQ_KEPT, " The recording is kept, to try again.")  // follows why the speech to text failed (mind the space in front)
S(S_VQ_NOT_KEPT, " There was no room to keep the recording.")
S(S_VQ_WHEN, "%a %e %b, %H:%M")  // a date format: when a stored recording was said, in Notes' list
S(S_VQ_NO_TIME, "No date")  // the same, when the board didn't know the time
S(S_VQ_TO_DO, "To transcribe")  // a stored recording's mark, bold 9pt, ~130 px
S(S_VQ_SENDING, "Transcribing")
S(S_VQ_NOW, "Transcribing the stored recordings, oldest first.")  // Notes' strip, after a tap on one
S(S_ABOUT_LAST_CRASH, "Last crash")  // About: the task and addresses of the last crash, from the core dump
S(S_APP_SUBWAY, "Transit")  // v1.16: the NYC subway app's name, in Bus's place (v1.17: Transit, with buses): under its icon (12pt, ~180 px), the status bar
S(S_SUB_NORTH, "Northbound")  // a heading over one direction's trains, bold 12pt, ~330 px
S(S_SUB_SOUTH, "Southbound")
S(S_SUB_NOW, "Now")  // a train under a minute away, bold 18pt
S(S_SUB_MIN, "%ld min")  // minutes until a train, bold 18pt
S(S_SUB_NONE, "No trains due")  // a direction with none in the feed, 12pt
S(S_SUB_GETTING, "Getting train times...")  // bold 12pt, before the first reply
S(S_SUB_CANT, "Can't get train times")  // bold 12pt
S(S_SUB_FOOT, "Live from the MTA  ·  tap the name to change stations")  // 9pt, along the bottom
S(S_SUB_FOOT_TWO, "Swipe for your other stops  ·  tap the name to change")  // 9pt, with two stations
S(S_SUB_PICK_TITLE, "Pick your station")  // bold 18pt
S(S_SUB_PICK, "Transit shows the next trains and buses near you, live from the MTA. Tap here to see the stations and stops around you.")  // the card with no station
S(S_SUB_FIND, "Find a station")  // the keyboard's label
S(S_SUB_FIND_HINT, "Its name, like Bedford Av")  // the empty field
S(S_SUB_FOUND_NONE, "No station by that name. Tap to try again.")  // 12pt
S(S_SUB_SEARCH_AGAIN, "Search again")  // a button under the results, bold 12pt
S(S_SUB_NEAR_BTN, "Find stops near me")  // v1.17: the button on the card with no station, bold 12pt
S(S_NEAR_TITLE, "Near you")  // bold 18pt, over the nearest stations and bus stops
S(S_NEAR_SUBWAY, "Subway")  // bold 12pt, the stations' heading
S(S_NEAR_BUS, "Bus")  // bold 12pt, the bus stops' heading
S(S_NEAR_LOCATING, "Finding where you are...")  // 9pt, in place of the lists
S(S_NEAR_CANT, "Can't tell where you are: %s")  // 9pt; %s why
S(S_NEAR_WIFI, "By WiFi, within about %d m. Tap one to add it.")  // 9pt
S(S_NEAR_SET, "By your weather location. Tap one to add it.")  // 9pt
S(S_NEAR_ADDRESS, "By internet address (rough). Tap one to add it.")  // 9pt
S(S_NEAR_WALK, "%d min")  // walking minutes to a stop, 9pt
S(S_NEAR_BUS_KEY, "Buses need a free MTA Bus Time key (setup app)")  // 9pt, in place of the bus stops
S(S_NEAR_BUS_GETTING, "Finding bus stops...")  // 9pt
S(S_NEAR_BUS_NONE, "No bus stops close by")  // 9pt
S(S_NEAR_TYPE, "Type a name")  // a button, bold 12pt
S(S_NEAR_AGAIN, "Locate again")  // a button, bold 12pt
S(S_TBUS_GETTING, "Getting bus times...")  // bold 12pt, before the first reply
S(S_TBUS_CANT, "Can't get bus times")  // bold 12pt
S(S_TBUS_NONE, "No buses due")  // bold 12pt
S(S_TBUS_FOOT, "Live from MTA Bus Time  ·  tap the name to change")  // 9pt, along the bottom
S(S_TBUS_DIR_N, "Northbound")  // which way a stop's buses go, 12pt
S(S_TBUS_DIR_S, "Southbound")
S(S_TBUS_DIR_E, "Eastbound")
S(S_TBUS_DIR_W, "Westbound")
S(S_TBUS_DIR_NE, "Northeast")
S(S_TBUS_DIR_NW, "Northwest")
S(S_TBUS_DIR_SE, "Southeast")
S(S_TBUS_DIR_SW, "Southwest")
S(S_ABOUT_LAST_RESTART, "Last restart")  // About: why the board last started other than from sleep, and when
S(S_RST_BROWNOUT, "power dip (brownout)")  // About's Last restart: the reason, then " at 10:23"
S(S_RST_WATCHDOG, "watchdog")
S(S_RST_CRASH, "crash")
S(S_RST_RESTART, "software restart")
S(S_RST_POWER_ON, "power on")
S(S_RST_OTHER, "reason %ld")
S(S_RST_AT, " at %H:%M, %b %e")  // after the reason: when (a time format)
S(S_SET_OK_PRESS, "Press OK")  // v1.16.1, Settings > Buttons: what a press of the top button does
S(S_SET_OK_HOLD, "Hold OK")  // and holding it
S(S_KA_SLEEP, "Sleep")  // a button's choices (Settings > Buttons), bold 12pt, ~330 px
S(S_KA_ACTION, "App action")
S(S_KA_ACTION_HINT, "Next page, refresh or confirm")
S(S_KA_HOME, "Home screen")
S(S_KA_ASK, "Ask the AI")
S(S_KA_ASK_HINT, "Hold it and ask a question")
S(S_KA_NOTE, "Voice note")
S(S_KA_NOTE_HINT, "Hold it and say a note")
S(S_KA_OPEN, "Open an app")  // a header over the apps
S(S_BUTTONS_SUM, "OK: %s, hold: %s")  // under Buttons, 9pt, ~260 px
S(S_TIMER_PAD_HINT, "hours : minutes")  // under the typed length, 12pt
S(S_TIMER_START, "Start")  // the keypad's start key, bold 12pt, ~90 px
S(S_TIMER_DEL, "Del")  // the keypad's delete key, bold 12pt, ~90 px
S(S_VOICE_APP_HIDDEN, "%s is hidden. Show it in Settings > Apps.")  // Notes, after "open <app>" said for a hidden app
S(S_VOICE_TOO_LATE, "Heard too late to run: \"%s\"")  // Notes' strip: a command said with no WiFi, heard once online
S(S_APP_TODAY, "Today")  // the Today Timer app's name: under its icon (12pt, ~180 px), the status bar
S(S_TODAY_CODE, "Type this code into Today Timer")  // under four big letters, 18pt
S(S_TODAY_CODE_HOW, "On your phone or Mac, open the timeline and tap the screen button")  // 12pt, two lines at most
S(S_TODAY_GETTING_CODE, "Getting a code...")
S(S_TODAY_GETTING, "Getting your day...")
S(S_TODAY_CANT, "Can't reach Today Timer")  // bold 18pt or 24pt; why is under it
S(S_TODAY_NONE, "No plan for today yet")
S(S_TODAY_NONE_HOW, "Plan the day in Today Timer and it shows here.")
S(S_TODAY_COMPLETE, "Day complete")
S(S_TODAY_MIN_LEFT, "min left")    // under the minutes, 18pt, ~300 px
S(S_TODAY_MIN_OVER, "min over")
S(S_TODAY_MIN_TO_GO, "min to go")  // until the first block, or the next fixed one, starts
S(S_TODAY_UNTIL, "until %s")       // under the block's name: "until 11:30 AM"
S(S_TODAY_WAS_DUE, "was due %s")
S(S_TODAY_STARTS, "starts %s")
S(S_TODAY_PAUSED, "paused")
S(S_TODAY_AHEAD, "%dm ahead")      // of the day as it was planned
S(S_TODAY_BEHIND, "%dm behind")
S(S_TODAY_NEXT, "Next")
S(S_TODAY_LAST, "Last one today")
S(S_TODAY_DONE, "Done")            // the button, bold 12pt, ~190 px
S(S_TODAY_DONE_SURE, "Tap to confirm")
S(S_TODAY_FINISHING, "Finishing...")
S(S_SET_TIMEZONE, "Time zone")  // Settings > Display: a row and its page
S(S_ZONE_AUTO, "Set automatically")  // its switch
S(S_ZONE_AUTO_ON, "Follows where the board is")
S(S_ZONE_AUTO_OFF, "Stays on the one you pick")
S(S_ZONE_CHECK, "Check now")
S(S_ZONE_CHECK_HINT, "Finds the zone from the WiFi around you")
S(S_ZONE_FOUND, "Set to %s")  // under Check now, after a lookup: "Set to Central (Chicago)"
S(S_ZONE_UNSURE, "Might be %s")  // a phone network's or a VPN's answer
S(S_ZONE_NOT_FOUND, "Couldn't find the zone. Pick it below.")
S(S_ZONE_NO_WIFI, "No WiFi. Pick the zone below.")
S(S_ZONE_TAKE, "Use %s?")  // the offered zone, bold 12pt: "Use Central (Chicago)?"
S(S_ZONE_TAKE_HINT, "It's %s there. Tap to switch.")  // "It's 9:12 PM there."
S(S_ZONE_NOW, "Now")  // a zone that isn't on the list: its rule and time
S(S_ZONE_PICK, "Or pick one")  // a header over the list
S(S_SET_LOCK, "Lock")  // Settings: a row and its page
S(S_LOCK_IS_OFF, "Off")
S(S_LOCK_WHAT, "A 6-digit PIN that Sticky asks for only after 12 hours untouched, or when it starts from off. Your notes, chats, recordings, habits, passwords and keys are encrypted with it. Forget the PIN and they are gone, so back up your notes first (Files over WiFi).")
S(S_LOCK_SET, "Set a PIN")
S(S_LOCK_SET_HINT, "Turns the lock on")
S(S_LOCK_AFTER, "Ask for the PIN")
S(S_LOCK_AFTER_V, "After %d h untouched")  // 9pt, ~270 px
S(S_LOCK_CAP, "It also asks after %d days in use without the PIN or a trusted WiFi.")
S(S_LOCK_TRUSTED, "Trusted WiFi")
S(S_LOCK_TRUSTED_N, "%d, each restarts the countdown")  // 9pt, ~270 px
S(S_LOCK_TRUSTED_NONE, "Open a network to trust it")
S(S_LOCK_PARTLY, "Not all encrypted yet")
S(S_LOCK_PARTLY_HINT, "Tap to restart and try again")
S(S_LOCK_NOW, "Lock now")
S(S_LOCK_CHANGE, "Change PIN")
S(S_LOCK_OFF, "Turn off")
S(S_LOCK_OFF_HINT, "Decrypts your data again")
S(S_LOCK_TRUST, "Trusted")  // a network's page: a switch
S(S_LOCK_TRUST_HINT, "Joining it restarts the lock's countdown")
S(S_LOCK_TRUST_OPEN, "Only a network with a password can be trusted")
S(S_LOCK_NET_TRUSTED, ", trusted")  // after a network's "Saved" in the list
S(S_LOCK_ENTER, "Enter your PIN")  // over the keypad, bold 18pt, ~430 px
S(S_LOCK_NEW, "Choose a PIN")
S(S_LOCK_AGAIN, "Type it once more")
S(S_LOCK_FORGOT_KEY, "Forgot?")  // a key, bold 9pt, ~80 px
S(S_LOCK_CHECKING, "Checking...")
S(S_LOCK_WRONG, "Wrong PIN")
S(S_LOCK_WAIT, "Too many tries. Wait %d min.")
S(S_LOCK_WAIT_SOON, "Too many tries. Wait a moment.")
S(S_LOCK_WEAK, "Too easy to guess. Pick another.")
S(S_LOCK_DIFFERENT, "They didn't match. Start again.")
S(S_LOCK_CANT, "Couldn't set it: %s")
S(S_LOCK_BROKEN, "The chip didn't answer. Try again.")
S(S_LOCK_CHIP, "One permanent step")
S(S_LOCK_CHIP_BODY, "Sticky will store a secret key inside its chip, so your data can only be opened on this board. This can't be undone, even if you turn the lock off later. It doesn't get in the way of anything: updates and your own builds still install as before.")
S(S_LOCK_CHIP_YES, "Continue")
S(S_LOCK_FORGOT, "Forgot your PIN?")
S(S_LOCK_FORGOT_BODY, "Without it, your private data can't be opened. You can erase it and start again: notes, chats, recordings, habits, and all settings with their passwords and keys. Photos, recipes and the SD card stay.")
S(S_LOCK_ERASE, "Erase")
S(S_LOCK_ERASE_SURE, "Tap again to erase")
S(S_LOCK_ERASING, "Erasing...")
S(S_LOCK_LOCKED, "Locked")
S(S_LOCK_ASLEEP, "Press OK, then enter your PIN")
S(S_LOCK_TURNING_ON, "Encrypting your data")
S(S_LOCK_TURNING_OFF, "Turning the lock off")
S(S_LOCK_MOMENT, "This takes a moment")
