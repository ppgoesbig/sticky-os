// Notes and to-dos, kept in the board's flash, changed by voice: hold the top
// button, speak, and the AI turns what it heard into tasks and notes.
#pragma once
#include <Arduino.h>
#include <vector>

// Fork: what an item is. Tasks and shopping have tick boxes; the list shows
// them in this order (open ones first, ticked ones last).
enum NoteKind : uint8_t { NK_TASK, NK_SHOP, NK_NOTE, NK_MEASURE, NK_FEATURE, NK_QUESTION, NK_KINDS };

struct NoteItem {
  bool task, done;  // task: it has a tick box (NK_TASK or NK_SHOP); kept in step with `kind`
  String text;
  uint32_t added;  // unix seconds; 0 for items saved before this was kept
  uint8_t mark = 0;  // NOTE_NEW / NOTE_CHANGED: the last AI answer did this (RAM only, never saved)
  bool feature = false;  // fork: a feature request (NK_FEATURE); kept in step with `kind`
  bool picked = false;   // fork: ticked in the list's Select mode, to delete several at once (RAM only, never saved)
  uint8_t kind = NK_NOTE;  // fork: what it is
  uint16_t id = 0;         // fork: its number while it has subnotes (0: none needed)
  uint16_t parent = 0;     // fork: the id of the note it is a subnote of; 0: on the list itself
  String said;             // fork: the person's own words, when the AI made `text` from them; "": the same, or not known
};
enum : uint8_t { NOTE_NEW = 1, NOTE_CHANGED = 2 };

void notesBegin();                    // loads the saved list
std::vector<NoteItem> &notesItems();
void notesDemo(bool on);  // screenshots: show made-up items (never saved) instead of the real ones  // tasks and notes in the order they were added
void notesToggle(int index);          // tick or untick a task; saved at once
void notesSetKind(int index, uint8_t kind);  // fork: it becomes a task, a note...; unticked; saved
bool notesSetText(int index, const String &text);  // fork: its words, as typed; saved. False: there was nothing in them
void notesDelete(int index);          // saved at once; a note's subnotes go with it
// Fork: subnotes, one level deep. A note on the list can hold subnotes; a
// subnote holds none. notesChildCount: how many `index` holds.
int notesChildCount(int index);
int notesParentOf(int index);  // the index of the note it is under; -1: on the list itself
// A new subnote under `parent` (a note on the list), as typed: no AI. Saved.
// Its index; -1 when it couldn't (the list is full, or `parent` is a subnote).
int notesAddChild(int parent, const String &text, uint8_t kind);
// The picked items (and their subnotes) become subnotes of a new note
// called `title`, on the list. Saved. The new note's index; -1 if none was picked.
int notesGroupPicked(const String &title);
// Fork: Select mode. Every item with `picked` set goes, the list saved once;
// returns how many went. notesClearPicks() unticks them all (RAM only).
int notesDeletePicked();  // the picked items' subnotes go with them
int notesPickedCount(bool withSubnotes = false);  // with their subnotes: how many Delete takes
void notesClearPicks();
// Fork: a backup of the list, every item as the flash keeps it (kind, tick,
// time, subnotes); notesImport() reads it back.
String notesBackup();
// Fork: adds the items in `text` (a backup, or a list like the notes.md
// download, or one item a line) that the list doesn't hold yet. Never removes,
// moves or changes an item, and never makes room: what doesn't fit is counted
// in `full`. Saved; what came in is marked new.
void notesImport(const String &text, int &added, int &same, int &full);

// What the last answer added (NOTE_NEW) or ticked (NOTE_CHANGED) stays
// marked on screen for a while: the Notes screen clears the marks when the
// person leaves it or after notesMarkedAt() is two minutes old. RAM only.
bool notesMarked();        // some item is marked
uint32_t notesMarkedAt();  // millis() of the answer that marked them
void notesClearMarks();
// Testing (the serial "note ai" command): `out` applied as if the AI had
// answered it ("TASK: ...", "NOTE: ...", "DONE: 2", "SAY: ..." lines) about
// the list as it is now. `say` is its SAY line.
void notesApplyAi(const String &out, String &say);
// Fork: the note just finished (notesFinish) was a spoken command, matched on
// the board or sent back by the AI as a TIMER: or OPEN: line: the loop runs it. Taken once.
struct VoiceCmd;
bool notesTakeCommand(VoiceCmd &cmd);

// Records from the microphone while keepGoing() is true (30 s at most).
// The caller frees *pcm. Returns the number of samples, 16 kHz mono; 0 and
// micError() says why when it couldn't record.
size_t micRecord(bool (*keepGoing)(), int16_t **pcm);
// Fork: how long it can still record, for the countdown (fork_voicerec.ino);
// any task may ask. micLeftReset() before a recording: all of it.
uint32_t micLeftMs();
void micLeftReset();
const char *micError();

// An OpenAI key is set (openai.api_key): voice notes, dictation and the AI
// sorting work. Without one, typed notes are sorted by how they start.
bool notesAiConfigured();

// The network part of a voice note, a typed note or dictation runs on its
// own task (its stack in PSRAM), so the screen, the buttons, the timer and
// the USB setup keep going while OpenAI or the relay answers. Every wait is
// bounded (connect 5 s, TLS handshake 8 s, an answer 25 s), and Cancel
// stops waiting at once (the answer, if one comes, is dropped).
enum NotesJob : uint8_t {
  JOB_NOTE,     // speech: to text, then to the AI with the list
  JOB_TYPED,    // typed words: to the AI with the list
  JOB_DICTATE,  // speech to text (the keyboard's microphone); fork: then tidied by a small, quick model
  JOB_RECIPE_VOICE,  // Recipes: speech to text, then the AI writes a recipe (recipes.h)
  JOB_RECIPE_TYPED,  // Recipes: typed words to the AI
  JOB_GAME,          // a game (games.h): its words to the AI, with its own instructions and JSON schema
  JOB_ASK_VOICE,     // fork, Ask: speech to text, then a question to the AI with the chat so far
  JOB_ASK_TYPED,     // fork, Ask: typed words to the AI
  JOB_DECIDE_VOICE,  // fork, 8 Ball: speech to text, then a decision model picks an answer (OpenRouter's Decisions API)
  JOB_DECIDE_TYPED,  // fork, 8 Ball: typed words to the decision model
};
static inline bool notesJobIsRecipe(NotesJob k) { return k == JOB_RECIPE_VOICE || k == JOB_RECIPE_TYPED; }
static inline bool notesJobIsAsk(NotesJob k) { return k == JOB_ASK_VOICE || k == JOB_ASK_TYPED; }
static inline bool notesJobIsDecide(NotesJob k) { return k == JOB_DECIDE_VOICE || k == JOB_DECIDE_TYPED; }
void notesWorkerBegin();  // in setup(), once: the task that does the network part
// Starts one. `pcm` (from micRecord) is handed over: the job frees it.
// False, and `why` for the screen, when the last one is still finishing.
// Fork: `commands` false for a note kept from offline: no spoken command runs late.
// `saidAt` (unix seconds): when it was said, for the items it adds; 0: now.
bool notesStart(NotesJob kind, int16_t *pcm, size_t samples, const String &typed, String &why, bool commands = true,
                uint32_t saidAt = 0);
// A game's request (Quiz, Adventure): the AI answers `input` under
// `instructions` as strict JSON (`schema`, called `name`), waiting `waitMs`
// at most. It comes back as a recipe does: `say` is why it failed ("" when
// it worked), `raw` the AI's text, for the game's own parser on the loop.
bool notesStartGame(const char *name, const String &instructions, const String &schema, const String &input, uint32_t waitMs, String &why);
// Fork, Ask: a question (`pcm` spoken, or `typed`) to `model` over chat
// completions, with `about` (the date, the town) and `history` (the chat so
// far, as JSON messages) built on the loop; `web`: OpenRouter's web search.
// It comes back as a recipe does: `say` is why it failed ("" when it worked),
// `heard` the question, `raw` the answer. TASK: and NOTE: lines in the answer
// are added to the notes list (and taken out of `raw`).
bool notesStartAsk(int16_t *pcm, size_t samples, const String &typed, const String &about, const String &history, const String &model,
                   bool web, String &why);
// Fork, 8 Ball: a decision (OpenRouter's /alpha/decisions, only when ai.base_url is OpenRouter's) by
// `model`: the state is `intro` followed by the words (`pcm` spoken, or `typed`), and `questions` the
// request's questions, as JSON. It comes back as a recipe does: `say` is why it failed ("" when it
// worked), `heard` the words, `raw` the reply for the game's own parser.
bool notesStartDecide(int16_t *pcm, size_t samples, const String &typed, const String &model, const String &intro, const String &questions,
                      String &why);
bool notesDecideReady();  // the AI service is OpenRouter's, straight (no relay): a decision can be asked
NotesJob notesKind();  // the kind of the job on now (or the last one)
bool notesPending();  // a job is on and not cancelled: the screen says "Thinking..."
bool notesBusy();     // the network part is still running (perhaps a cancelled one)
// The loop calls this often: once the job is done it is applied here (the
// list is changed and saved on the loop, never on the job's task) and it
// returns true, with `say` for the screen and, for dictation, `heard`. A
// recipe job changes no list: `say` is why it failed ("" when it worked),
// `heard` what was asked, and `raw` the AI's text for recipeParse().
bool notesFinish(String &say, String &heard, NotesJob &kind, String *raw = nullptr);
// Fork: right after notesFinish(), a voice note whose speech to text failed:
// its recording, for the queue (fork_voiceq.ino). The caller frees *pcm.
// False when its words came, it was cancelled, or it held no words.
bool notesTakeUnheard(int16_t **pcm, size_t *samples);
bool notesHeardNothing();  // fork: the last job's speech to text answered, but there were no words in it
void notesCancel();
uint32_t notesStackFree();

// Testing only (the serial "airelay" command): until the next restart, send
// the AI's requests to https://host:port, without checking its certificate
// and without the OpenAI key, so a fake server on a computer can answer. "" ends it.
void notesTestRelay(const String &host, int port);  // the job task's stack never used so far, in bytes
