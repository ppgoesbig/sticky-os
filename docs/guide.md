# Using Sticky OS

The full guide to the board: setting it up, the home screen, every app and
game, and every setting. For installing, see the [README](../README.md).

## Setting up your board

Everything personal is a setting kept on the board (in its flash, NVS):
the WiFi networks, the OpenAI key, the MQTT broker, the time zone, where the
weather is for. Three ways to change them:

- **The setup app**, <https://sticky-os.space.fast/setup/>, in Chrome or
  Edge on a computer:
  - **over the USB cable:** plug the board in, open the page, choose USB.
    Opening the port restarts the board; the page waits for it.
  - **over Bluetooth** (also Chrome on Android): on the board,
    **Settings > Connect to the setup app**. The board restarts into
    Bluetooth setup mode and shows its name (`Sticky-` and four characters)
    and a 6-digit code; choose Bluetooth on the page, pick the board, type
    the code. Saving restarts the board normally; so does OK or *Leave setup
    mode*, and 10 minutes without a request. (Bluetooth needs RAM that WiFi
    and TLS hold, so it only runs in this mode.)

  The page's **Photos** section sends photos to the board (see
  [Photos](#photos)).

  Passwords and keys can be written, never read back. Saving writes all the
  changes at once and restarts the board; settings that fail to get it
  online in three starts are rolled back to the last ones that did, and the
  board says so on its screen until you tap it. A start only counts when
  one of the new or the old settings' networks is in range, so taking the
  board somewhere none of them reach doesn't throw your new settings away.
  A CA certificate (`mqtt.ca`) is checked when it's saved: one that doesn't
  decode is refused.
- **On the board, Settings > WiFi:** the saved networks in the order they're
  tried, the one in use marked. Tap one to *Connect now* or *Forget* it (tap
  Forget twice). *Add network* scans: networks show with their signal and a
  lock when they need a password; tap one, type the password on the
  on-screen keyboard (*Show* reveals it; `?123` and `=\<` have every symbol),
  and the board tries it. Once it's connected it's saved, in the same list
  the setup app edits; if it isn't, the board says why (wrong password, not
  in range) and goes back to its saved networks.
- **The first start** with no WiFi saved shows a welcome screen with the
  setup app's address and a QR code of it, *Set up WiFi* (Settings > WiFi)
  and *Start*, which goes home: the apps work without WiFi too (Clock and
  Weather say where to set WiFi up while none is saved).

An app whose service isn't set up (Weather without a town, Calendar,
Claude) says what it needs and shows the setup app's address and its QR
code.

## When a service doesn't answer

Nothing the board fetches is required: without WiFi, your broker, your relay
or OpenAI it keeps working and says what's wrong, in plain words, where you
look for the data:

- **Weather and Claude** keep the last numbers and show when they were
  fetched; once they're older than twice their interval (an hour for the
  weather, 10 minutes for Claude) the time reads *Not updated since 14:32*,
  with the reason (*The broker refused the login.*, *Can't reach the
  broker.*). The forecast's days follow their dates, so after midnight
  yesterday drops off instead of being called *Today*.
- **Calendar** keeps the events it had from each calendar, with *Not
  updated: Work: Calendar link rejected (404) - check the address.* (or
  *Couldn't reach calendar.google.com.*, *...didn't answer in time.*,
  *Calendar feed too big*, *That link isn't a calendar*, *InfluxDB rejected
  the token.*) at the foot. One calendar failing doesn't hide the others.
- **Notes:** while a voice or typed note is with the AI a large card over
  the list says *Thinking...* (a speech bubble with three dots) and *tap to
  cancel*, and the board stays usable (buttons, other apps, the timer, the
  setup app). A tap anywhere in Notes or OK cancels; the card goes when the
  answer is in. When
  it fails the strip says why: *AI key rejected*, *The AI account is out of
  credit*, *The relay is down*, *Can't reach the relay*; without the AI a
  note is still kept, sorted by how it starts.
- **Telemetry:** Settings > About shows when it was last sent, or why not.

Every wait is bounded (connect 5 s, TLS handshake 8 s, an answer 10 to 25 s).
A service that keeps failing is tried again after 1, 2, 4... up to 30
minutes (OK in its app tries at once); WiFi that isn't there after 30 s,
then 1, 2, 4 and every 5 minutes.

## The settings

| Setting | What | Default |
|---|---|---|
| `device.language` | The board's language: `en`, `es`, `pt`, `fr`, `de`, `it`, `ru`, `tr`, `pl` or `ro` (see [Languages](#languages)). Also Settings → Language on the board | `en` |
| `wifi.networks` | Up to 8 networks, tried in order. Secret: only the names are ever listed | none |
| `device.name` | A name for the board (Bluetooth shows it starting with "Sticky") | `Sticky-<id>` |
| `device.timezone` | A POSIX TZ string; the app picks it from a city. Not set: the clock follows the weather's place (the UTC offset open-meteo gives for it, so summer time changes within the hour), and UTC until the first forecast | the weather's |
| `device.timezone_auto` | Set the time zone from where the board is, so the clock is right after a trip. On WiFi, once a day (once an hour on a phone's hotspot, and at once on another network), the board sends the WiFi networks it sees to beaconDB and the place that gives to Open-Meteo, which knows the zone; without an answer it asks ip-api.com where its internet address is. An address of a phone network or a VPN can be in another region, so that alone never changes the clock: Settings → Display → Time zone offers it for a tap. Also a switch there, over a list to pick a zone from by hand (which turns this off) | on |
| `weather.locate` | Find the town from the board's internet address (ip-api.com, once per start) | on |
| `weather.place`, `weather.lat`, `weather.lon` | The town shown, and where the forecast is for (used until the lookup answers, or always when it's off) | none |
| `openai.api_key` | Secret. Voice notes, dictation and sorting notes with AI. Without it, typed notes are sorted by how they start | none |
| `openai.relay_host`, `openai.relay_port` | A relay on your own network that passes OpenAI requests on (see [A relay](#a-relay)); empty: straight to `api.openai.com` | none, 8460 |
| `voice.stt_local` | Ask the relay to use its own speech-to-text engine. Only builds that know your relay's header send the request (see [A relay](#a-relay)); release builds leave it to the relay | off |
| `notes.stt_model` | The speech-to-text model. With OpenRouter (`ai.base_url`), the stock model is replaced by Microsoft's `microsoft/mai-transcribe-2.5`; any other model you set is kept | `gpt-4o-mini-transcribe` |
| `notes.ai_model` | The model that turns words into tasks and notes, and writes recipes | `gpt-5-mini` |
| `mqtt.host`, `mqtt.port`, `mqtt.tls` | Your MQTT broker (Claude usage, telemetry) | none, 8883, on |
| `mqtt.ca` | Your own CA certificate (PEM), for your broker, relay and InfluxDB; empty: the public CAs | none |
| `mqtt.user`, `mqtt.password` | The broker login (the password is secret) | none |
| `claude.topic` | The topic prefix you publish the Claude usage numbers under | none |
| `subway.stations` | The Subway app's stations, one or two, separated by `;`: a name (`Bedford Av`, the first station that matches) or a stop id (`L08`). Also set on the board: tap the name in the Transit app, then a station under *Near you* | none |
| `bus.key` | Your MTA Bus Time API key (free, from register.developer.obanyc.com), for the Transit app's buses. Secret | none |
| `bus.stops` | The Transit app's bus stops, one or two, separated by `;`: the stop code from its sign (`401906`). Easier on the board: tap the name in the app, then a stop under *Near you* | none |
| `today.url` | Today Timer's screens server, for the Today app | `https://today.<this fork's owner>.workers.dev` |
| `today.token` | The board's link to Today Timer. Made on the board: open Today and type its code into Today Timer. Clear it to link again. Secret | none |
| `calendar.ics` | Up to 3 calendar links (a calendar's secret iCal address, `https://` or `webcal://`), one a line, each with an optional label first (`Work https://...`). Secret: the setup app only ever sees the labels. Read every 30 minutes (see [Calendar links](#calendar-links)) | none |
| `influx.url`, `influx.org`, `influx.bucket`, `influx.token` | An InfluxDB bucket the Calendar also reads, merged with the links (the token is secret; read-only is enough) | none, none, `sensors`, none |
| `telemetry.enabled` | Send readings (memory, battery, climate...) to your broker, `sensor/<id>/...` | off |
| `update.auto` | Install a new release by itself (see [Updates](../README.md#updates)). Releases aren't signed yet, so it starts off | off |
| `update.url` | The release feed, for a fork: a `releases/latest` JSON like GitHub's. Empty: GitHub. Must be https (plain `http://` only in a test build, see [development](development.md)) | none |
| `quotes.online` | Quote of the Day from ZenQuotes (zenquotes.io); off: only the board's own list, and the board never asks ZenQuotes. Also a switch in Settings | on |
| `games.ai` | Quiz and Adventure ask the AI (`notes.ai_model`, with the OpenAI key) for a quiz on any theme and each scene of a story; off: only their built-in questions and story, and nothing is sent. Also a switch in Settings (*AI in games*) | on |

The board's own preferences (rotation, sound, temperature unit, sleep,
hidden apps and games) stay in the board's Settings. *Erase settings* in the setup app
(factory reset) erases them too, with the Bluetooth bonds; the notes,
tasks and photos stay.

## Languages

English, Español, Português, Français, Deutsch, Italiano, Русский, Türkçe,
Polski, Română. Choose one in the setup app (the first step on its
overview, *Language*, before WiFi) or on the board: **Settings → Language**,
a list of the ten by their own names; the choice takes effect at once (no
restart) and is the same setting the setup app edits (`device.language`).

What changes:

- every word on the screens, in every app, the status bar, quick settings,
  Settings and About, the Listening and Thinking cards, the games' screens,
  the welcome and update screens, and the plain-words errors;
- dates: day and month names in that language and in its order ("Vineri,
  13 noiembrie 2026", "13. November 2026"), the Calendar's week-strip
  initials, the weather's days; times stay 24-hour; temperatures and the
  battery voltage get a decimal comma where the language uses one;
- the keyboard: see below;
- the AI: Notes, Recipes, Quiz and Adventure ask the model to answer in the
  board's language (the words that steer the board, `TASK:` and the JSON
  keys, stay English), and speech to text is told which language to expect.

Text that comes from elsewhere shows with its own letters: calendar
events, notes, recipes, quotes and AI answers in any Latin or Cyrillic
language. Characters the fonts don't have (Chinese, Arabic, emoji) become
an ASCII look-alike or are left out.

Still English in this version: the setup app's own pages, the built-in quiz
questions and adventure story, the offline quotes and the Recipes example.

## Calendar links

`calendar.ics` holds up to three calendars' secret iCal addresses (the
setup app's **Calendar** section explains where Google Calendar, iCloud and
Outlook show them). The board reads each one itself, every 30 minutes and
when you press OK in the Calendar, over https checked against the public
CAs, straight from the calendar service: nothing goes through anyone else.

- It reads the feed as it arrives and keeps only what falls in the window
  (yesterday to 30 days ahead), so a calendar with years of history (a
  Google feed can be several MB) is fine; a feed over 8 MB, or one that
  takes more than 2 minutes to arrive, is refused.
- Repeating events are worked out on the board: daily, weekly, monthly and
  yearly, every few days or weeks, a number of times or until a date, on
  given weekdays ("the 2nd Tuesday", "the last Friday", "the last
  weekday"), given days of the month or months, with dates left out and
  single instances moved or cancelled. Times follow the calendar's own
  time zone (the feed's VTIMEZONE, or the zone's name), so a 9:00 meeting
  stays at 9:00 across a change to or from summer time. Events with
  *Cancelled* status don't show.
- Not read: repeats by week number or day of the year, or by the hour
  (these show their first time only), and "this and all future" changes.
- When the server says the feed hasn't changed (ETag, Last-Modified), the
  board keeps what it has. A calendar that fails keeps its last events and
  is tried again after 1, 2, 4... up to 30 minutes.
- With InfluxDB set up too, both are merged; the same event in two
  calendars shows once. At most 200 events, the soonest first. Tap an
  event to see which calendar it's from (its label).

## A relay

`openai.relay_host` points the AI's requests (voice notes, dictation,
recipes, the games) at an HTTPS server on your own network instead of
`api.openai.com`. It must take the same paths and answer as OpenAI does:
`/v1/audio/transcriptions` (speech to text) and `/v1/responses` (the
model). The board sends the request as it would to OpenAI, with the OpenAI
key in the `Authorization` header, and checks the relay's certificate
against your own CA (`mqtt.ca`) when one is set, else the public CAs. A relay
can log, cache, or send speech to a speech-to-text engine of its own.

`voice.stt_local` asks the relay to use its own speech-to-text engine. How
it asks is the relay's business: a build made with `RELAY_STT_HEADER`,
`RELAY_STT_LOCAL` and `RELAY_STT_CLOUD` defined in the git-ignored
`private_seed.h` sends that header on every request through the relay, with
one value or the other. Release builds send no such header, and the relay
decides.

## Home screen

Turned on (or restarted), the board shows the Sticky OS logo and
*Starting...* for a couple of seconds, then the home screen; waking from
sleep goes straight back to where it was. The home screen is much like a
simplified Android phone's:

- **A widget** at the top: the time in big digits, the date, the weather
  outside, and the next calendar event, all on the left (landscape puts the
  time on its own, the rest beside it). There's no status bar over home, only
  the battery and Wi-Fi in the top right corner. Tap the time for Timer, the
  weather for Weather, the event for Calendar.
- **An icon for every app** below it, in a grid (five across in landscape,
  three in portrait). Some icons are live: the clock's hands show the time,
  the calendar shows today's date, the weather icon shows the sky now, and the
  Claude gauge points at this week's usage. A black badge shows open tasks on
  Notes and minutes left on Timer. Quote is a speech bubble, Recipes a
  chef's hat, Games a folder showing four of its games small. Tapped, Games
  opens its own grid of games (see Games below).
- **More apps than fit** (three rows show, landscape or portrait): drag up and the
  apps follow your finger; flick and they carry on, slow down and stop on a whole
  row. The faster the flick, the further they go; a touch stops them. (The e-paper
  shows this as a few steps, not a film.) Settings > Display > Home scrolling sets
  how far they move: Gentle, Normal or Fast. A scroll bar on the right and an arrow at the bottom
  show there is more.
- **Buttons:** UP / DOWN move a ring from icon to icon (scrolling as needed),
  OK opens the ringed app.
- **Which apps show** is chosen in Settings, Home screen. Settings itself
  always shows.

**Quick settings:** swipe down from the status bar, on any screen. Tiles:
rotation (turns with the board, or locked the way it is now), sound, WiFi
(tap to connect again), clean screen (a full refresh to clear ghosting) and
all settings, each with its icon. A filled tile is on. (To sleep: hold UP and
DOWN for 2 s, or press OK with Settings > OK button on "Press to sleep".) Swipe up or press OK to close.

**Going home** from an app: tap the status bar (a house shows at its left),
swipe up from the bottom edge, or press UP and DOWN together briefly. In
full screen (Photos and Quote, see below) there is no status bar to tap;
the swipe up from the bottom edge and UP + DOWN still go home.

## The apps

A status bar tops every screen: the time and the app's name on the left;
microSD card, Bluetooth, WiFi strength, USB power and battery on the right.
Bluetooth is on only in setup mode; otherwise its icon shows crossed out. A running
timer adds an hourglass and its minutes left when there is room.

| App | What it shows | Where the data comes from |
|---|---|---|
| Clock (sleep screen) | No app since v1.16 of this fork: the sleep screen is the clock. As big as the screen allows, no status bar, the date and the room's temperature under it; a small battery only when it's low. Redrawn every minute while asleep (a quick partial refresh, about a second awake, no WiFi), and a full refresh once an hour to clear ghosts. From 10 PM to 6 AM a night sky with stars and the moon instead, not redrawn until 6. Settings > Sound and power > Refresh while asleep | Internet time, kept in the board's clock chip; the board's SHT40 |
| Weather | Now, and five days. Tap a day (or now, for today) for its hours, under the day's *High* and *Low* (beside the day in landscape, on a line of their own in portrait): in landscape a chart, the temperature as a line with its value every three hours, the chance of rain as bars under it (filled when rain is expected), the sky, the hour and the wind beneath; in portrait a row for each hour (sky, temperature, chance and amount of rain, wind), a page at a time. Swipe sideways (or the arrows) for the next or previous day; Back, OK, or a swipe down returns | api.open-meteo.com for the town found from the internet address, or the one in the settings (the coordinates are sent with each request). A day's hours are fetched when you open them and kept until the board restarts (fetched again after 3 hours) |
| Calendar | Read only, made to be read from across the room. A black card on top: the event on now (until when, time left, what's next today), or what's next ("Free until 14:00", "in 25 min"; "Nothing else today" and tomorrow's first event in the evening). Under it the week, Monday first, today in a black circle and a dot under days with events still to come. Then the agenda: a heading for each day with that day's forecast high / low (five days), a row for each event (start time and title; a bar marks one that's on now), and "Nothing else today" at the end of today. Events are added on the phone | Your calendars' secret iCal links (`calendar.ics`, up to three: Google, iCloud, Outlook...; see [Calendar links](#calendar-links)), and measurement `calendar` in your InfluxDB bucket if you set one up (see `influx.h` for what writes it); the forecast from Weather |
| Notes | Tasks and shopping with tick boxes, notes, measurements (a ruler, or a small box or cylinder when the sizes are clear) and feature requests (a bulb), sorted by kind: open tasks, shopping still to buy, notes, measurements, feature requests, then the ticked ones. Chips over the list show one kind (*All*, *To do*, *Shopping*, ...; the filter goes when you leave Notes). A note can hold subnotes, one level deep: its row shows how many. The round *Select* button (a small ticked list, left of the keyboard) picks several at once: tap items to tick them, *All* / *None* (the items shown), then *Delete N* (tap twice; a note's subnotes go with it), *Group* (name a new note, and the picked items go under it) or *Done*; leaving Notes ends it | Kept in the board's flash; changed by voice or by typing on the on-screen keyboard. *Settings > Files over WiFi* downloads a *Notes backup* and, under *Add to Notes*, takes one back, or a list (a file or pasted): it adds what Notes doesn't have yet and never deletes |
| Timer | It opens on a keypad at 0:00: type a length as hours and minutes (*4* *5* is 45 minutes, *1* *3* *0* an hour and a half), then *Start*. Under the digits are shortcuts for 5 and 10 minutes and *Focus* (25 minutes of work and a 5 minute break, four times, the last break 15 minutes). Then a countdown in large digits, with +1 and +5 minutes and Stop | The board. It rings even with button sounds off, and opens itself when the time is up. The board doesn't sleep while it runs |
| Photos | Two albums, one after the other: the board's own photos, then the microSD card's JPEGs, in four greys, a new one every 10 minutes. The status bar says which album and where in it ("Board photos 2 / 5"). With none, it says how to add some. Double-tap the photo for full screen: the photo edge to edge, no status bar; double-tap again to bring it back | Photos sent from the setup app, kept in the board's flash (up to 100); the card's `photos` folder (baseline JPEG; progressive ones are refused) |
| Quote | Quote of the Day in large serif italic, the author under it; a long quote wraps and gets smaller type. It changes at local midnight. *New quote* (or OK) shows another. Double-tap the quote for full screen: only the words, larger (up to 40 pt, still smaller for a long one), and the author, with ZenQuotes' credit in small type at the foot when it's theirs; double-tap again to bring back the heading and the button | Today's quote from ZenQuotes (`zenquotes.io/api/today`, free, no key), fetched once a day and kept in the board's flash (`/quote.txt`), so it shows offline too; *New quote* asks `/api/random`. Its quotes show ZenQuotes' attribution, as its free API asks. Without WiFi, with `quotes.online` off, or when ZenQuotes asks for a pause (it allows 5 requests in 30 s; the board waits 7 s between them), a quote comes from the board's own list of 54 public-domain quotes, and a quiet line under it says so |
| Recipes | Say what you'd like to cook ("a quick vegetarian pasta for two") or type it, and the AI writes a recipe: the title, the time and how many it serves, the ingredients with tick boxes (tap one while you cook; the ticks last until another recipe is opened), the numbered steps, tips. A page at a time: large type (18 pt) with the board sideways, 12 pt held upright. Saved recipes are a list, newest first; *Delete* (tap twice) | Speech to text as for Notes (OpenAI or your relay), then the model in `notes.ai_model` answers as strict JSON (OpenAI structured outputs). The board reads it defensively (code fences and words around it, trailing commas, numbers as text, ingredients as plain strings, all capped, and anything the fonts lack folded to a look-alike) and keeps up to 30 in its flash (`/recipes/`; the 31st replaces the oldest). Failures say why: *AI key rejected: it's expired or wrong*, *The AI's recipe came back garbled. Try again.* |
| Books | An e-reader for the books on the microSD card: a library, then each book's cover and pages in a serif typeface, full screen, a page at a time (see [Books](#books)) | The card's `books` folder (EPUB, MOBI and AZW3 without DRM, FB2, PDF, plain text, Markdown, HTML); the board keeps where you are in each, and your bookmarks, on the card |
| Transit | The next NYC subway trains at your station, both ways (Northbound and Southbound), each with its line's bullet (a diamond for an express), where it ends and the minutes until it comes (*Now* under a minute); the minutes count down by themselves. With a Bus Time key, the next buses at a bus stop too: route, where it's headed, minutes (or *2 stops away*, *At terminal*). Tap the name for *Near you*: the four stations and four bus stops nearest the board with the walk to each; tap one to show it (it replaces the one on screen, or is added: up to two stations and two stops). *Type a name* finds a station by name; *Locate again* looks again. With more than one, swipe up or down for the next. OK fetches now | Trains: the MTA's GTFS-realtime feeds (`api-endpoint.mta.info`, public, no key), each feed the station's lines are in. Buses: MTA Bus Time's SIRI and OneBusAway APIs (`bustime-classic.mta.info`, `bus.key`). Each every minute while the app is on screen; nothing is fetched while it isn't. Where the board is: the WiFi networks it sees, sent to beaconDB (`api.beacondb.net`, an open location database; networks named `…_nomap` are left out), else `weather.lat`/`weather.lon`, else the internet address (ip-api.com); asked only when you open *Near you*, kept 6 hours. The station list is built in, with each station's place, from the MTA's static GTFS (`firmware/tools/subway/stations.py`) |
| Today | What's on now in Today Timer (a day planned in blocks, on a Mac or a phone): the minutes left in large digits (*min over* once it runs over, *min to go* before it starts), the block's name and when it ends, how far ahead or behind the day is, what's next, and the day as a bar: what's done hatched, the block on now filling up, a mark at now. *Done*, tapped twice, finishes the block on every device; a tap anywhere else, or OK, reads it again. The first time it shows four letters: type them into Today Timer (open its timeline, then the screen button) and the board is linked; unlinked there, it shows new ones. The minutes change with the board's own clock, so they go on without WiFi. On battery the board still sleeps after the time set in Settings: on USB power it stays on | Today Timer's screens server (`today.url`), every minute while the app is on screen; nothing is fetched while it isn't. The board sends its link (`today.token`), and which block is done when you press *Done* |
| Games | A folder of thirteen games (see Games below): 2048, Memory, Maths Quest, Daily (Daily maths, a Sudoku and a Nonogram of the day), Quiz, Adventure, X and O, Tutor, Solitaire, Mines, Four in a Row, Chess, 8 Ball | The board; Quiz and Adventure also the model in `notes.ai_model` when there's a key, WiFi and `games.ai` is on. Progress in the board's flash (`/games.txt`, `/games-practice.txt`, today's sudoku and nonogram in `/daily.txt`) |
| Claude | This week's Claude Code usage, all models and Fable alone, with reset times | Retained numbers under `claude.topic` on your MQTT broker: `…/seven_day/percent`, `…/seven_day/resets_at_unix`, `…/weekly_scoped/percent`, `…/age_seconds` |
| Settings | Laid out like Android's: headings (Display, Sound and power, Connections, Apps, System), an icon, title and summary on each row. Tap a row with `>` for a page of choices (rotation, temperature, sleep on battery, which apps the home screen shows); tap a switch to turn it on or off; WiFi has the saved networks and adds new ones; *Connect to the setup app* starts Bluetooth setup | Kept in the board's flash |
| About | First, the project: the Sticky OS logo, that it's free, open-source firmware not made by or affiliated with Seeed Studio, and where it lives: the website (sticky-os.space.fast, with a QR code to scan), the source code (github.com/Sticky-OS/sticky-os) and the videos (youtube.com/@stickyosapp). Then, a page at a time: firmware, chip, memory, network, screen, touch, battery, sensors, card, uptime, in large type with each value under its label | The board itself; OK also prints it on the serial port |

Controls inside an app:

- **UP / DOWN**, or a swipe left / right: previous or next app (hidden apps
  are skipped). Not in Games: there they move a ring through the games and
  buttons, and a game keeps its swipes.
- **Tap the status bar:** home (in full screen there is none: swipe up from the bottom edge, or UP and DOWN together).
- **The lock** (Settings > Lock): a 6-digit PIN, asked for only after 12 hours
  untouched (or 1, 4 or 24), or when the board starts from off. It encrypts your
  notes, chats, recordings, habits, passwords and keys ([what it covers, and
  what it doesn't](../SECURITY.md)). Back up your notes first (Settings > Files over
  WiFi): with the PIN forgotten, they're gone.
  - *Trusted WiFi:* open a saved network in Settings > WiFi and turn on
    *Trusted*. While the board is on it the countdown keeps starting again. Asleep,
    the board looks for it once when the PIN is due, and only locks if it isn't there
    (a hidden network isn't found this way).
  - Used every day away from a trusted WiFi, it asks every 3 days.
  - After 5 wrong PINs it makes you wait: 30 seconds, then up to an hour.
  - The first time, it stores a secret in the chip, for good. It asks before it does.
  - Connecting the setup app over USB restarts the board, so it asks for the
    PIN: type it within about 20 seconds, or connect over Bluetooth instead
    (Settings > Connect to the setup app).
  - Turn the lock off before going back to a version without it, or that version
    won't see your notes and passwords.
- **Settings and About** are longer than the screen: swipe up for the next
  page, down for the one before (the foot of the screen says "2 / 3"). OK
  also turns the page; on a page of choices in Settings, OK goes back.
- **OK**, a tap, or a swipe up: the app's action (next photo, next page, or fetch again and redraw).
- **Photos:** OK, a tap or a swipe up for the next photo, a swipe down for
  the one before. A tap waits about a third of a second before it acts, in
  case a second tap follows.
- **Full screen (Photos and Quote):** double-tap the photo or the quote (two
  taps close together, in about the same place; not on a button) and the app
  takes the whole screen: no status bar, no buttons. Double-tap again to
  bring them back. Each app remembers it, across other apps and restarts. In
  full screen OK, the swipes and UP / DOWN work as before; home is a swipe up
  from the bottom edge, or UP and DOWN together. A photo sent from the setup
  app before full screen came, or to an older firmware, has no full-screen
  copy: it shows as before, centred, with a little more white above and
  below. A microSD photo is drawn for the whole screen. Until full screen
  has been used once, Quote's foot says *Double-tap the quote for full
  screen.*
- **Turn the board:** the picture follows (landscape or portrait, either way
  up). Settings can fix it to one. The motion sensor's axes are set in
  `settings.h`.
- **In Notes, tap the microphone, speak, and tap it again** (or hold OK and
  speak, then let go): a voice note. While it records, a black banner in
  the status bar's place shows a microphone, *Listening...* and *tap to
  stop* (or *let go of OK to stop*); then *Thinking...* while the AI works.
  The page under it stays readable: a note or a question said with OK held
  from another screen leaves that screen up, with what came of a note in the
  banner for a few seconds (tap it for Notes), and Ask opens once its answer
  is there. A tap on *Thinking...* cancels. The same banner shows for every recording: Recipes'
  *Say a dish* and the keyboard's microphone (in Notes, Recipes and the
  games; its Thinking banner says *Turning speech into text*). The recording goes to OpenAI (or your
  relay, `openai.relay_host`) for speech to text, then the words go to the
  model in `notes.ai_model` with the current list and when you said it (so
  "tomorrow" becomes a date). Each item gets a short title, and *Your words*
  under it when it's open (not one with subnotes or a measurement's diagram). It can add tasks and notes, tick, untick and
  remove items, and answer questions about the list. If the AI can't be
  reached, what was said is kept as a note. What the answer added gets a
  black *NEW* pill at the end of its row (and beside *Task* / *Note* when the
  item is open); a task it ticked or opened again gets an outlined *DONE* or
  *OPEN* pill. The pills go when you leave Notes or after two minutes, and
  the next answer replaces them (they are never saved).
- **While it records,** ten dots on the banner run out over the 30 seconds a
  recording can last; near the end it says how many are left.
- **The keyboard's microphone** (dictation): with OpenRouter, a small, quick
  model then takes out the "um"s and fixes the punctuation. When it doesn't
  answer in 5 seconds, or changes what was said, the words stay as heard.
- **A voice note said with no WiFi, or whose speech to text fails,** is kept on the board (12 at most) and
  listed over the notes until it can be transcribed: its waveform, when it
  was said, its length, and *To transcribe*. They go out by themselves,
  oldest first, once the board is online; tapping one tries right away. What
  comes out of one is dated when it was said, and never runs a spoken command.
- **Weather:** tap a day for its hours (see the table). In portrait, swipe
  up / down for later and earlier hours.
- **Quote:** *New quote*, OK or a swipe up for another (in full screen, OK or
  a swipe up); opening the app shows the day's quote again.
- **Recipes:** *Say a dish* (tap, speak, tap again; or hold OK in the list,
  speak, let go) or *Type it* (the keyboard, its microphone dictates). While
  the AI writes, the *Thinking...* banner says *Writing a recipe · tap to
  cancel*: a tap anywhere on the list (or OK) cancels. A recipe opens when it's ready and is saved. In a recipe:
  tap an ingredient to tick it, swipe up / down (or OK) for the pages, Back
  (or a swipe down on the first page) for the list. A recipe left open stays
  open when you go to another app and come back.
- **Calendar:** swipe up / down for the agenda's pages ("1 / 17" at the foot);
  tap an event (or the card) to see all of it: title, day, time, place and,
  with labelled links, which calendar; Back, a swipe up or down, or OK
  closes it. Tap a day in the week strip to jump to its page. OK goes back
  to today and reads the calendars again. Swipe left / right still changes app.
  Portrait stacks the card, the week and the agenda; landscape puts the card
  and the week on the left and the agenda on the right.
- **The on-screen keyboard** (Notes, Recipes, the games and WiFi passwords): QWERTY (QWERTZ in German) with shift (one
  letter; tap it twice for caps lock; a sentence starts with a capital). In a
  language with accented letters a key left of `.` (labelled with the first
  two, e.g. `ăâ`) opens a page of them: ă â î ș ț „ ” in Romanian, ä ö ü ß
  in German, ç ğ ı ö ş ü in Turkish (where shift makes i İ), and so on;
  `abc` goes back. In Russian the letters are the ЙЦУКЕН layout (with ъ and
  ё) and a globe key switches to the Latin letters and back; a password
  starts on the Latin ones. `?123`
  for digits and `@ # & - + ( ) / : ? ! ' " ; % *`, then `=\<` for
  `[ ] { } < > ^ ~ | \ $ _ =` and the backquote, backspace, space and
  Done (OK does the same). For a password it shows dots (*Show* reveals
  them), adds no capitals by itself and has no microphone. The microphone key dictates into the field: tap it,
  speak, tap anywhere to stop; if speech to text isn't set up or fails, the
  line above the keys says why. Cancel leaves without saving. The screen
  redraws once you pause (about a third of a second), so quick typing isn't
  lost while the panel refreshes, and keys tapped during a refresh
  are typed right after it. In English, a tap near the edge of a key goes to
  the letter more likely to come next; the middle of a key always types that
  key, and passwords are never guessed at.
- **Type a note:** in Notes, tap the keyboard button left of the
  microphone. What you type goes to the AI exactly as a voice note's words do
  (without the AI it is sorted into a task, shopping or a note by how it starts).
- **Notes list:** tap a tick box to tick or untick a task; tap the words to
  open the item full screen (a `>` marks the ones cut short, and the notes
  that hold subnotes). Swipe up or down to turn the list's pages. Tap a chip
  over the list to see one kind only.
- **One item open:** the whole text, as large as fits (large bold type when
  it's short), with when it was added (a subnote: the note it's under).
  Buttons: Back, Done / Not done (tasks and shopping) or *Add subnote* (the
  rest), *Change type* (Task, Shopping, Note, Measurement, Feature request in
  turn), Delete (tap twice; a note with subnotes says *Delete all N?*).
  A note that holds subnotes shows its words as a title and the subnotes under
  it: tap one's tick box, or its words to open it; swipe up or down for more
  of them; its own tick box at the top ticks a task. *Add subnote* types one
  straight in, no AI, as the same kind as the last one added.
  A measurement that gives a box's sizes ("shelf 80 x 30 x 40 cm") or a
  cylinder's ("pipe 12 cm across, 50 cm long") gets a drawing with each size
  beside its edge, and its volume (litres, or in³ / ft³ for inches); two sizes
  get a rectangle. Its row shows a small box or cylinder.
  Swipe left or right, or UP / DOWN, for the previous or next item; swipe down
  or OK to go back (a subnote goes back to its note).
- **Hold UP and DOWN for 2 seconds:** deep sleep. OK wakes it. The screen
  stays as it was (a quote, a photo, your list), with a small moon in the
  status bar, or in the top corner in full screen, to say the board is asleep
  and the screen isn't updating.

## Games

**Games** on the home screen is a folder: it opens its own grid of games,
all twelve on one page (three across upright, six sideways), each with a
line of how you're doing (your best, your level, the daily streak, your
wins). Tap one; *Back* returns to the grid (top left upright; sideways at the top of the panel beside the board, where 2048 calls it *Games*; in Chess it is in the *Menu*), the status bar
goes home. UP / DOWN move a ring from game to game (and, inside a game,
from button to button), OK presses it; sideways swipes stay in the game
rather than changing app. A game left half-played (2048, X and O, a quiz,
a story, Solitaire, Mines, Four in a Row, Chess) is where you left it when
you come back; today's Sudoku and Nonogram are kept even when the board restarts or sleeps. Settings > Home screen
hides Games, or any game in it.

| Game | How it plays |
|---|---|
| 2048 | Swipe on the board to slide every tile (UP and DOWN slide them up and down; left and right need a swipe); two the same merge. Tiles get bolder as they grow, white on black from 128. *New game*; your best score is kept |
| Memory | Easy (12 cards) or Hard (20). Tap two cards; a pair stays up, a miss stays up until your next tap (e-paper doesn't flash them back for free). Fewest moves wins; the best for each is kept |
| Maths Quest | Ten levels, from adding within 100 through the order of operations and fractions to *Champion*, which mixes every kind, hard: eight questions and a boss each, three hearts, streaks and quick answers score more, up to three stars, and the next level opens. A wrong answer is struck through and gets a hint, never the answer. Questions you miss wait in *Practice* until you get them right first time |
| Daily | A screen of puzzles of the day, each with its own streak of days in a row: *Daily maths*, *Sudoku* and *Nonogram*. They come from the date, so every board has the same ones that day; they need the board to know the date (WiFi once) |
| Daily maths | Five mixed questions, the same all day, and a streak of days in a row. *Back* returns to the Daily screen |
| Sudoku | The puzzle of the day, made on the board from the date, at three levels: *Easy* (36 to 40 numbers given, and finding singles always solves it: a square with one number left, or a number with one place left in its row, column or box), *Medium* (30 to 34 given, at times needing a pair) and *Hard* (26 to 29, more to think through). Every puzzle has exactly one solution. The levels card shows each level's time and best, with a tick on those solved today. Tap a square (it's ringed, its row, column and box lightly hatched), then a number; the same number again takes it out. *Pencil* puts numbers in small, as notes (a number placed takes its notes off its row, column and box); *Erase* clears a square, *Undo* takes back a step. Given numbers are bold and can't change; nothing you put in is refused or marked until you ask. *Hint* strikes through your numbers that are wrong (they stay struck through until you change them); when none are wrong, it rings a square to do next and says why (only one number fits there, or it's the only place in its row, column or box for a number), and *Hint* again fills it in. A puzzle solved with hints keeps the streak and says how many it took, but sets no best time. The clock counts while the puzzle is on screen (a gap between taps counts 10 minutes at most). Solved: the time, the hints used, a new best, the streak (days in a row with a sudoku solved, any level) and *Come back tomorrow*. Today's grids, notes and times are kept through a restart or sleep, and a new day starts afresh. 51 px squares upright, the numbers below; 46 px sideways, the numbers beside |
| Nonogram | A picture puzzle of the day (also called picross), made on the board from the date, in two sizes: *Easy: 8 x 8* and *Normal: 10 x 10*. The numbers left of each row and above each column are the runs of filled squares in that line, in order, with at least one empty square between runs. Every puzzle has exactly one solution, and it can be worked out a line at a time, without guessing. The sizes card shows each size's time and best, with a tick on those solved today. The *Fill* / *Cross* switch says what a tap does (OK swaps them): fill a square, or cross it out as known to be empty; the same tap again clears it. A clue is struck through once its line matches it. The clock counts as Sudoku's. Solved: the time, a new best, the streak (days in a row with a nonogram solved, either size) and *Come back tomorrow*. Today's grids and times are kept through a restart or sleep, and a new day starts afresh. About 39 px squares at 10 x 10 upright (48 at 8 x 8), about 32 px sideways, the switch beside |
| Quiz | Pick a theme (Science, Space, Nature, Geography, History, Words and numbers) or type your own: the AI writes eight questions on it, four answers each and a fact to read after. Without the AI (no key, no WiFi, the key rejected, or *AI in games* off) the board's own 48 questions play instead, and the screen says why. *A mix* is always the board's own |
| Adventure | Pick a world (pirates, space, a castle...) or type your own idea, and the AI tells a story a scene at a time; you choose what happens next from two or three ways, and it ends happily after about eight scenes. *The Lighthouse Key* is a story built into the board, with its own turns and ending, for when there's no AI |
| X and O | You're X against the board, at Easy, Medium, Hard or Best (it can't be beaten, only drawn). Who starts takes turns; your wins, draws and losses are kept |
| Tutor | A school tutor: class, then subject, then lessons. Now 7th grade maths, geometry: all of Unit 4 (the quadrilateral: 4.1 to 4.8) and 7.2, the Pythagorean theorem (the numbers follow the Romanian textbook). Each lesson has a summary, three worked examples and 6 to 8 exercises with four answers (three in 7.2's converse exercises); a wrong one says why, *Hints* gives two clues that never give the answer away, and after a wrong answer *Solution* shows the whole solution. The exercises are made from numbers each time and checked a second way before they're shown. A lesson's best score (right first time) is kept; once there is one, *Clear progress* clears it (the first tap asks *Sure? Tap again*). **Languages:** the lessons and exercises are in Romanian and English. With the board in Romanian, Tutor is in Romanian; in English, or any other language, its lessons and exercises are in English (never half one language and half another), and its buttons follow the board's language where they're translated. Change the language with an exercise open and the same exercise, with the same numbers and the same right answer, comes back in the new language |
| Solitaire | Klondike. Tap a card and it goes to its foundation, or to the only column it fits; if it could go to more than one place it's picked up (drawn black) and your next tap says where. Tap the stock to turn a card: one at a time (*Draw 1*) or three (*Draw 3*, harder), chosen on the *New game* card. *Undo* takes back a move at a time. Once every card in the columns is face up, the game plays itself out. When no move can get anywhere, the screen says *No moves left*: Undo, or start a new game. Your wins (of games played) and the fewest moves in a win are kept |
| Mines | Find the mines without digging one up. Three sizes, chosen on the *New game* card with the best time for each: Small (8 x 10, 10 mines), Medium (9 x 12, 16) and Large (10 x 13, 20). The *Dig* / *Flag* switch says what a tap does (OK swaps them): dig a square, or flag it as a mine (tap again to take the flag off). The first square you dig is always safe and opens a patch. Tap a number that already has its flags around it to open the squares left around it. A counter shows the mines still to flag, a clock the time. The quickest win at each size is kept |
| Four in a Row | Against the board, at Easy, Medium or Hard. Tap a column to drop a disc: yours are rings, the board's are solid, and the disc played last has a dot. Four in a line (across, down or slanting) wins and is struck through. Who starts takes turns, a game each; your wins, draws and losses are kept |
| Chess | You play White against the board, at Easy, Medium or Hard. The board fills the screen (no status bar). Tap a piece: its moves show as dots, its captures as corners; tap where it goes (or the piece again to put it back). A pawn that reaches the last row asks what to become. The board shows *Thinking...*, then its move (on Hard it takes up to about 1.3 seconds). *Menu* opens a panel with *Back*, the levels, your wins, draws and losses, *Undo* (your last move and the board's reply) and *Resign* (tap twice), or *New game* before your first move and once a game is over; the button reads *Close* while the panel is open, and the panel also closes when you move. A game ends in checkmate, stalemate, or a draw (the same position three times, fifty moves with no capture or pawn move, or too few pieces to checkmate). Home is a swipe up from the bottom edge, or UP and DOWN together |
| 8 Ball | Ask a yes-or-no question, by the round microphone button (tap again to stop) or typed (*Type*; the keyboard's microphone dictates too), and one of ten answers shows in the ball: five lean yes, two can't say, three lean no. A decision model picks it, LiquidAI's *d1.3-ultra* on OpenRouter's Decisions API (`/api/alpha/decisions`, with the same key), when `ai.base_url` is OpenRouter's, there's a key and WiFi, and `games.ai` is on. Otherwise, or when that call fails, the board picks at random, like the toy; the line under the question says which, and why. *Ask again* asks the same question once more. The last question and answer stay until a restart; nothing is saved |

Memory, a Maths Quest round and Tutor also pick up where you left them. A game
left half-played is kept in memory, not in flash: a restart (or sleep on
battery) starts it afresh, and only the progress below is saved.

While the AI writes a quiz or a scene the screen says so, with *Cancel*
(OK cancels too); every wait is bounded (45 s for a quiz, 30 s for a scene).
When it fails, the screen says why in plain words (*AI key rejected: it's
expired or wrong*, *No WiFi*, *the quiz came back garbled*) and offers the
built-in questions or story. The AI's reply is strict JSON (OpenAI
structured outputs), read defensively as a recipe is: capped, folded to
the letters the fonts have, and a question without four answers is left out.

The progress is kept in the board's flash and written by the loop only:
`/games.txt` (best scores, levels, stars, the daily streaks, the X and O,
Four in a Row and Chess tallies, Solitaire's wins and fewest moves, Mines'
wins and best times, Sudoku's best time at each level, the Nonogram's at each size), `/games-practice.txt`
(up to 30 maths questions to practise) and `/daily.txt` (today's sudoku
grids at each level: the numbers, the pencil marks and the time; today's
nonogram grids at each size: the filled and crossed squares and the time; a
grid for another day is dropped).
Demo mode shows made-up progress and saves nothing.

`/games.txt` also holds Memory's fewest moves at each size, each Maths
Quest level's best score, the quiz rounds played and the best of 8, the
stories finished, Tutor's best for each lesson, the level chosen in X and O,
Four in a Row and Chess, the last Mines size and Mines' losses, the
Solitaire deals played and 2048's biggest tile.

The rules of Solitaire, Mines, Four in a Row and Chess come from
[CrossPlay](https://github.com/ma-r-s/crossplay) by Mario Ruiz (MIT); the
chess pieces are the "celtic" set by Maurizio Monge (MIT).

## Books

**Books** reads the books on the microSD card. Put them in a folder named
`books` at the card's top (sub-folders are fine, two levels deep: an author's
folder, then a title's, as Calibre lays them out); with no such folder, the
books at the card's top are listed. The board reads:

- **EPUB** (2 and 3), the usual format of free and bought e-books;
- **MOBI, AZW and AZW3** (Kindle) books **without DRM**;
- **FB2**, **plain text** (`.txt`, `.md`) and **HTML**;
- **PDF**, as its text, reflowed to the screen: the pages aren't shown as
  pictures (they would be too small to read). Most text PDFs read well;
  a scanned PDF has no text to show, and a page with columns, tables or
  formulas may come out in the wrong order.

Copy-protected books (DRM: most bought from Amazon, Kobo, Google or Apple)
can't be read, and the board says so. Free books without DRM: Project
Gutenberg (gutenberg.org) and Standard Ebooks (standardebooks.org).

**The library.** At the top, a line with your reading time and how many
days in a row you've read (tap it for the statistics), then a black card
with the book you were reading and how far you are: tap it to go straight
on. Under it the books in three parts: *Reading* (the last read first),
*New*, and *Finished*, each with its author and format, and how far you are
in the ones you're reading. Swipe up / down for more pages of the list.
UP / DOWN move a ring from book to book, OK opens the ringed one. The first
time the app looks at a card it reads each book's title as it goes (the
foot says *Reading the card: 3 of 12*); after that the list comes at once.

**A book's page.** Tap a book in the list to see its page: its cover, title,
author, format and size; *Start reading* (or *Continue reading*, *Read
again*); how far you are and in which chapter; how long you've read it, the
pages you've read, when you started and, once the board knows your pace,
the time left to the end. Then *About this book*, the book's own description,
when it has one (many EPUBs from publishers and Standard Ebooks do, Project
Gutenberg's usually don't), and *Chapters*: every chapter with where it
starts, the one you're in marked; tap one to open the book there. The
chapters show once the book has been opened once. Swipe up for the rest of
the page; *Back* returns to the list.

**Statistics.** Today's reading, this week's, the days in a row you've read
(at least a minute a day) and your longest run, books finished, the time and
pages in all, and a bar for each of the last 7 days. Time counts while a
book is open and its pages turn; a page left for more than 5 minutes counts
as one minute. They are kept on the card and need the clock (WiFi) for the
days.

**Opening a book** the first time, the board gets it ready (*Getting the
book ready*, with a bar): it turns the book into its own text once and
keeps that on the card, so the next time it opens at once. A novel takes
a few seconds; tap *Cancel* to stop.

**Reading.** A book opens on its cover (its own picture in four greys, or
the title set in type), then its pages, full screen: the chapter, the time
and the battery at the top, and at the foot how many pages are left in the
chapter (or, once the board knows how fast you read, the minutes left in
it) and how far you are in the book.

- **Turn a page:** tap the right side of the page, swipe left, or press
  DOWN. **Back a page:** tap the left side, swipe right, or press UP.
- **The menu:** tap the middle of the page, press OK, or swipe down. It
  shows the status bar, the title, the chapter, *Page 34 of about 312*, and
  a progress bar with a mark for each chapter: tap the bar to jump there.
  Under it four buttons: *Library*, *Contents* (the chapters; tap one to go
  to it, the one you're in has a dot), *Bookmarks*, and *Text*. Tap the
  page, or press OK, to close the menu.
- **Text:** seven text sizes (the smallest about 6 pt in print, the
  largest 12.5 pt), line spacing (tight, normal, loose), margins (narrow,
  normal, wide) and *Justify text* (an even right edge) on or off. The page
  changes as you choose and keeps your place; the choices are kept for
  every book.
- **Bookmarks:** tap the top right corner of a page to add one (a ribbon
  shows there) or remove it. *Bookmarks* in the menu lists them with the
  chapter and the first words; tap one to go there, the X removes it.
- **Your place** is kept on the card for every book, whatever text size or
  way up the board is; the app reopens on the page you left, even after a
  restart or sleep. A book read to the end moves to *Finished*.
- **Going home:** swipe up from the bottom edge, press UP and DOWN together,
  or open the menu and tap the status bar.

What the board keeps on the card is in a hidden folder, `.sticky/books`:
the books ready to read, their covers and your places and bookmarks. You can
delete it; the books are got ready again when opened (your places and
bookmarks go with it). When the card fills, the board makes room by
removing the ready copies of finished books first.

## Photos

The setup app's **Photos** page (over the cable, or Bluetooth in setup
mode) sends photos to the board; the Photos app shows them before any on a
microSD card. Pick photos (or drop them on the page), and for each:

- **Crop:** a frame with the shape of the board's screen sits on the
  picture; drag it, zoom with the slider (or the mouse wheel). The arrow
  keys move it too.
- **Made for the board held** landscape or portrait. Held the other way,
  the board shows the same crop whole, smaller, with white above and below
  (the page makes that copy too, so the board never scales anything).
- **Full screen:** the page also makes a copy for the whole screen (800 x
  480, or 480 x 800 for portrait), for when you double-tap the photo on the
  board: the frame you chose, grown around its middle to the screen's
  shape, so a little more shows above and below. With *Show the whole
  picture* it is the whole picture again, fitted to the screen. Held the
  other way in full screen, the board shows the other-way copy, centred.
- **Show the whole picture** instead: no crop, white bars where it doesn't
  fill the screen.
- **Brightness and contrast.** The preview beside it is the board's screen,
  in its four greys, dithered (Floyd-Steinberg) exactly as it will be shown.
- **Send to the board**, with progress; *Stop* drops what the board has of
  it. Then the next photo you picked.

Under it, the photos on the board with their thumbnails, how much of its
storage they use, and **Delete** (tap twice). The board holds up to 100
photos; each is about 220 KB with its full-screen copy, so its 19.9 MB
hold about 90 (a board on older firmware is sent the photo without it,
about 120 KB). A factory reset keeps them.

Why this way: the board has no time or memory to spare for decoding and
scaling a phone's 12-megapixel JPEG, and dithering looks best done once,
from the full picture, at the exact size it's shown. So the browser does it
and the board only copies bytes to the screen (a photo is on screen about
1.7 s after the swipe, the four-grey refresh itself).

Not done yet: waking on a timer to refresh while asleep, the board's
clock chip (time comes from WiFi), and photo rotation from EXIF.

