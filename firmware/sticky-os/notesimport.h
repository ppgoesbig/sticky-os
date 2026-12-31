// Fork: a notes backup or a pasted list, read into items for notesImport()
// (notes.cpp). Plain C++, so it is tested on a computer (test/notesimport).
#pragma once
#include <stdint.h>

#include <string>
#include <vector>

struct ImportedNote {
  uint8_t kind = 2;    // as NoteKind: 0 task, 1 shopping, 2 note, 3 measurement, 4 feature request, 5 question
  bool done = false;   // ticked (tasks and shopping only)
  uint32_t added = 0;  // unix seconds; 0: the text didn't say
  int parent = -1;     // the index (in what this returns) of the note it goes under; -1: the list itself
  std::string text;
  std::string said;    // a backup's: the person's own words, after a tab
};

// Reads either kind of text, line by line:
// - a backup: the lines Notes keeps in the flash ("T0 @1794500000:0:12 Call the vet");
// - a list: Markdown like the notes.md download ("# Shopping", "- [ ] Milk (2026-12-08)",
//   subnotes indented under their note), or one item a line.
// Every subnote's parent comes before it in what this returns.
std::vector<ImportedNote> notesImportParse(const char *text);
