// Host test for the fork's notes import reader (firmware/sticky-os/notesimport.cpp).
#include <stdio.h>
#include <string.h>

#include "../../sticky-os/notesimport.h"

static int checks, failed;
#define CHECK(cond)                                                     \
  do {                                                                  \
    checks++;                                                           \
    if (!(cond)) failed++, printf("FAILED line %d: %s\n", __LINE__, #cond); \
  } while (0)

int main() {
  // A backup, as the flash keeps the list: a subnote listed before its note.
  auto b = notesImportParse("T0 @1794500000 Call the vet\n"
                            "S1 @1794500100:0:7 Oat milk\n"
                            "N0 @1794500200:7:0 Groceries\n"
                            "M0 @0 Shelf 80 x 30 x 40 cm\n"
                            "F0 @1794500300 A dark mode\n"
                            "S0 @1794500400:0:99 Bread\n");
  CHECK(b.size() == 6);
  CHECK(b[0].kind == 0 && !b[0].done && b[0].added == 1794500000u && b[0].text == "Call the vet" && b[0].parent == -1);
  CHECK(b[1].kind == 2 && b[1].text == "Groceries" && b[1].parent == -1);
  CHECK(b[2].kind == 3 && b[2].added == 0);
  CHECK(b[3].kind == 4);
  CHECK(b[4].text == "Bread" && b[4].parent == -1);  // its note (99) isn't there: on the list itself
  CHECK(b[5].text == "Oat milk" && b[5].kind == 1 && b[5].done && b[5].parent == 1);

  // The person's own words, after a tab.
  auto w = notesImportParse("T0 @1794500000 Call the dentist Tue 29 Dec\tum I need to call the dentist tomorrow\nN0 @0 Plain\n");
  CHECK(w.size() == 2 && w[0].text == "Call the dentist Tue 29 Dec" && w[0].said == "um I need to call the dentist tomorrow");
  CHECK(w[1].text == "Plain" && w[1].said.empty());

  // The notes.md download.
  auto m = notesImportParse("# Tasks\r\n\r\n- [ ] Call the vet (2026-12-08)\r\n- [x] Pay rent\r\n\r\n"
                            "# Shopping\n\n- [ ] Milk\n\n"
                            "# Notes\n\n- Garage (2026-11-30)\n  - [ ] Fix the door\n  - Code is 4411\n"
                            "# Measurements\n\n- Shelf 80 x 30 x 40 cm\n");
  CHECK(m.size() == 7);
  CHECK(m[0].kind == 0 && !m[0].done && m[0].text == "Call the vet");
  CHECK(m[0].added == 1796731200u);  // 2026-12-08 12:00 UTC
  CHECK(m[1].kind == 0 && m[1].done && m[1].text == "Pay rent");
  CHECK(m[2].kind == 1 && m[2].text == "Milk");
  CHECK(m[3].kind == 2 && m[3].text == "Garage" && m[3].parent == -1);
  CHECK(m[4].kind == 3 && m[4].text == "Shelf 80 x 30 x 40 cm");
  CHECK(m[5].kind == 0 && m[5].text == "Fix the door" && m[5].parent == 3);
  CHECK(m[6].kind == 2 && m[6].text == "Code is 4411" && m[6].parent == 3);

  // Questions, from a backup and from a list.
  auto q = notesImportParse("Q0 @1794500000 Why is the sky blue?\n# Questions\n\n- Which paint for the shed (2026-12-30)\n");
  CHECK(q.size() == 2 && q[0].kind == 5 && q[0].text == "Why is the sky blue?" && q[1].kind == 5 && q[1].text == "Which paint for the shed");

  // A plain list, pasted: one note a line; bullets and numbers go.
  auto p = notesImportParse("\xEF\xBB\xBFwater the plants\n* call mum\n2. back up the laptop\n\n   \n");
  CHECK(p.size() == 3);
  CHECK(p[0].text == "water the plants" && p[0].kind == 2);
  CHECK(p[1].text == "call mum" && p[2].text == "back up the laptop");
  CHECK(p[0].parent == -1 && p[2].parent == -1);

  // Under a shopping heading with no tick boxes: still shopping.
  auto s = notesImportParse("## Shopping list\n- eggs\n- [x] flour\n");
  CHECK(s.size() == 2 && s[0].kind == 1 && !s[0].done && s[1].kind == 1 && s[1].done);

  // Odd lines: not a backup line, so read as notes.
  auto o = notesImportParse("T0 call\nX1 @12 nope\n# \n- [ ]\n- (2026-12-08)\nNothing yet.\n- [x] a note under a plain heading\n");
  CHECK(o.size() == 3);
  CHECK(o[0].text == "T0 call" && o[0].kind == 2);
  CHECK(o[1].text == "X1 @12 nope");
  CHECK(o[2].kind == 0 && o[2].done);  // a ticked box makes it a task

  // An indented line with nothing above it is on the list itself.
  auto i = notesImportParse("  - orphan\n");
  CHECK(i.size() == 1 && i[0].parent == -1);

  CHECK(notesImportParse("").empty() && notesImportParse(nullptr).empty());

  printf("notes import: %d checks, %d failed\n", checks, failed);
  return failed ? 1 : 0;
}
