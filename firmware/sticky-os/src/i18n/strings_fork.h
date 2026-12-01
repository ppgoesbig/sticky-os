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
S(S_SET_KEY_UP, "Hold UP opens")  // Settings, Sound and power: the app UP held for a second opens
S(S_SET_KEY_DOWN, "Hold DOWN opens")
S(S_KEY_NOTHING, "Nothing")
S(S_TIMER_FOCUS, "Focus")  // Timer: the button that starts a Pomodoro cycle (bold 12pt, ~200 px)
S(S_POMO_FOCUS_N, "Focus %d of %d")  // Timer, under the digits: which focus of the cycle
S(S_POMO_BREAK, "Break")  // Timer, under the digits
S(S_APP_HABITS, "Habits")  // the app's name: under its icon (12pt, ~180 px), the status bar
S(S_HABITS_ADD, "+ Add a habit")
S(S_HABITS_NEW, "A new habit")  // the keyboard's label
S(S_HABITS_NEW_HINT, "Its name, like Walk or Read")  // the empty field
S(S_HABITS_DELETE, "Tap again to delete")
S(S_HABITS_EMPTY, "Add the things you want to do every day, then tap a circle each day you do one. The number is your streak.")
S(S_HABITS_NO_TIME, "Habits needs the date: connect to WiFi once.")
S(S_SET_SLEEP_FACE, "Sleep screen")  // Settings, Sound and power: what the screen shows while the board sleeps
S(S_SLEEP_FACE_AS_IT_WAS, "Leave it as it was")
S(S_SLEEP_FACE_CLOCK, "Clock")
S(S_SLEEP_FACE_CLOCK_HINT, "The time, date and room temperature")
S(S_SET_AMBIENT, "Refresh while asleep")  // Settings: how often the sleeping board redraws its clock
S(S_AMBIENT_EVERY, "Every %d minutes")
S(S_AMBIENT_HINT, "Uses a little battery; no WiFi")
S(S_APP_HASS, "Smart home")  // the Home Assistant app's name: under its icon, the status bar
S(S_HASS_SETUP_TITLE, "Home Assistant")
S(S_HASS_SETUP, "Smart home shows and switches your Home Assistant lights, switches and sensors. It needs your Home Assistant's address, a long-lived access token and the entities to show.")
S(S_HASS_GETTING, "Asking Home Assistant...")
S(S_HASS_CANT, "Can't reach Home Assistant")
S(S_HASS_UNAVAILABLE, "Unavailable")
S(S_UPD_DONT_TURN_OFF, "Don't turn it off")  // the update screen on battery, where "Don't unplug" would make no sense
