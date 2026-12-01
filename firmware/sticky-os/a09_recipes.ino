// Part of sticky-os.ino, split out by the fork to keep files readable: The Recipes app.
// Arduino joins the sketch's .ino files in name order after sticky-os.ino, so the
// a01_ ... a11_ prefixes keep the original order (and everything declared above).

// ---------------------------------------------------------------- recipes

// Say (or type) what you'd like to cook; the AI writes a recipe (recipes.h),
// it is saved and opens in large type. The saved ones are a list; one open
// is pages: the title with the time and how many it serves, the
// ingredients with tick boxes (for while you cook; kept until another is
// opened), the numbered steps and the tips.
static Recipe recipeShown;          // the one open
static uint64_t recipeTicks;        // its ingredients ticked, one bit each
static int recipePage, recipeListPage, recipePages = 1;
static bool recipeDeleteArmed;
static bool recipeListening;        // the microphone is on for a request
static String recipeSay;  // the last outcome; empty: the hint (S_RECIPE_HINT)
static std::vector<std::pair<int16_t, int16_t>> recipeTickHit;  // shown ingredient rows: top, and the ingredient's number (bottom is the next)
static std::vector<int16_t> recipeTickBottom;
static int recipeRowHitTop, recipeRowsShown;  // the saved list's rows on screen

static bool recipeThinking() { return recipeJob && notesPending(); }

// ---- the Listening / Thinking card

// A big microphone, about 70 x 100 around cx, cy: the app icons' 3 px strokes.
static void bigMicGlyph(int cx, int cy) {
  canvas->fillRoundRect(cx - 18, cy - 48, 36, 62, 18, INK);  // the capsule
  for (int k = 0; k < 4; k++) {
    canvas->drawCircleHelper(cx, cy - 4, 32 - k, 4 | 8, INK);  // the cradle, lower half
    canvas->drawFastVLine(cx - 32 + k, cy - 18, 15, INK);
    canvas->drawFastVLine(cx + 32 - k, cy - 18, 15, INK);
  }
  canvas->fillRect(cx - 2, cy + 28, 5, 14, INK);  // the stand
  canvas->fillRoundRect(cx - 22, cy + 40, 45, 5, 2, INK);
}

// A speech bubble with three dots: thinking.
static void thinkGlyph(int cx, int cy) {
  for (int k = 0; k < 4; k++) canvas->drawRoundRect(cx - 56 + k, cy - 38 + k, 112 - 2 * k, 70 - 2 * k, 22 - k, INK);
  for (int k = 0; k < 4; k++) {  // the tail, bottom left
    canvas->drawLine(cx - 30 + k, cy + 30, cx - 40 + k, cy + 46, INK);
    canvas->drawLine(cx - 40 + k, cy + 46, cx - 12 + k, cy + 30, INK);
  }
  canvas->drawFastHLine(cx - 28, cy + 29, 16, PAPER);  // open the bubble into the tail
  canvas->drawFastHLine(cx - 28, cy + 30, 16, PAPER);
  canvas->drawFastHLine(cx - 28, cy + 31, 16, PAPER);
  for (int i = -1; i <= 1; i++) canvas->fillCircle(cx + i * 30, cy - 3, 9, INK);
}

// What the card shows now: 0 nothing, 1 Listening, 2 Thinking; `hint` its small line ("a|b": a dot between).
static int voiceCardState(const char *&hint) {
  if (voiceCardDemo) {
    hint = T(voiceCardDemo == 1 ? S_LISTEN_HINT : S_TAP_TO_CANCEL);
    return voiceCardDemo;
  }
  if (listenHint) return hint = listenHint, 1;
  if (screen != SCREEN_APP || setupMode || updScreen || !notesPending()) return 0;
  bool typing = (app == APP_NOTES && notesTyping) || (app == APP_HABITS && habitsTyping) || (app == APP_RECIPES && recipeMode == RM_TYPING) || app == APP_GAMES ||
                (app == APP_ASK && askTyping);
  if (notesKind() == JOB_DICTATE) return typing ? (hint = T(S_TURNING_SPEECH), 2) : 0;
  if (app == APP_NOTES && noteJobPending() && !notesTyping && noteOpen < 0) return hint = T(S_TAP_TO_CANCEL), 2;
  if (app == APP_ASK && notesJobIsAsk(notesKind()) && !askTyping) return hint = T(S_TAP_TO_CANCEL), 2;  // fork
  if (app == APP_RECIPES && recipeMode == RM_LIST && recipeThinking()) return hint = T(S_WRITING_RECIPE_HINT), 2;
  return 0;
}

static void drawVoiceCard() {
  const char *hint = "";
  int state = voiceCardState(hint);
  if (!state) return;
  int cw = min(W - 60, 460), ch = 290;
  int cx = W / 2, x = cx - cw / 2, y = BODY_Y + (H - BODY_Y - ch) / 2;
  canvas->fillRoundRect(x + 8, y + 8, cw, ch, 28, INK);  // a shadow: the card sits on top
  canvas->fillRoundRect(x, y, cw, ch, 28, PAPER);
  for (int k = 0; k < 3; k++) canvas->drawRoundRect(x + k, y + k, cw - 2 * k, ch - 2 * k, 28 - k, INK);
  if (state == 1) bigMicGlyph(cx, y + 92);
  else thinkGlyph(cx, y + 86);
  canvas->setTextColor(INK);
  textCentre(cx, y + 200, &FreeSansBold24pt7b, fitted(&FreeSansBold24pt7b, T(state == 1 ? S_LISTENING : S_THINKING), cw - 30).c_str());
  // The small line; "a|b" is drawn "a  .  b" with a round dot (the fonts are 7-bit: no middle dot).
  String h = hint;
  int bar = h.indexOf('|');
  int by = y + 248;
  if (bar < 0) {
    textCentre(cx, by, &FreeSans12pt7b, h.c_str());
  } else {
    String a = h.substring(0, bar), b = h.substring(bar + 1);
    int wa = textW(&FreeSans12pt7b, a.c_str()), wb = textW(&FreeSans12pt7b, b.c_str()), gap = 26;
    int left = cx - (wa + gap + wb) / 2;
    text(left, by, &FreeSans12pt7b, a.c_str());
    canvas->fillCircle(left + wa + gap / 2, by - 7, 3, INK);
    text(left + wa + gap, by, &FreeSans12pt7b, b.c_str());
  }
}

// Little pictures for the recipe pages, about s across.
static void clockGlyph(int cx, int cy, int s) {
  ring(cx, cy, s / 2, 2);
  thickLine(cx, cy, cx, cy - s / 2 + 5, 2);
  thickLine(cx, cy, cx + s / 4, cy, 2);
}
static void personGlyph(int cx, int cy, int s) {
  canvas->fillCircle(cx, cy - s / 4, s / 5, INK);
  canvas->fillRoundRect(cx - s * 35 / 100, cy + s / 20, s * 7 / 10, s * 45 / 100, s / 5, INK);
}
static void bowlGlyph(int cx, int cy, int s) {  // ingredients
  int r = s / 2;
  canvas->fillCircle(cx, cy - r / 5, r, INK);
  canvas->fillRect(cx - r - 1, cy - r - r / 5 - 1, 2 * r + 2, r + 1, PAPER);
  canvas->fillCircle(cx, cy - r / 5, r - 3, PAPER);
  canvas->fillRect(cx - r, cy - r / 5 - 2, 2 * r + 1, 3, INK);
  canvas->fillCircle(cx - r / 3, cy - r / 2, 3, INK);  // things in it
  canvas->fillCircle(cx + r / 4, cy - r / 2 - 2, 4, INK);
}
static void stepsGlyph(int cx, int cy, int s) {  // a numbered list
  for (int i = 0; i < 3; i++) {
    int y = cy - s / 3 + i * s / 3;
    canvas->fillCircle(cx - s / 3, y, 3, INK);
    canvas->fillRect(cx - s / 3 + 7, y - 1, s * 2 / 3 - 4, 3, INK);
  }
}
static void bulbGlyph(int cx, int cy, int s) {  // tips
  int r = s * 3 / 10;
  canvas->fillCircle(cx, cy - s / 8, r, INK);
  canvas->fillCircle(cx, cy - s / 8, r - 3, PAPER);
  canvas->fillRect(cx - r / 2, cy + r - s / 8, r + 1, s / 4, INK);
  canvas->fillRect(cx - r / 2 + 2, cy + r - s / 8 + 4, r - 3, 2, PAPER);
}
// A chef's hat: the app's icon, and the empty list's picture.
static void chefHat(int cx, int cy, int s, int t) {
  int r = s / 2, bw = s * 62 / 100, bandY = cy + r * 28 / 100, bandH = r * 52 / 100, base = cy - r * 5 / 100;
  auto puff = [&](int inset, uint16_t c) {
    canvas->fillCircle(cx - r * 46 / 100, cy - r * 18 / 100, r * 38 / 100 - inset, c);
    canvas->fillCircle(cx + r * 46 / 100, cy - r * 18 / 100, r * 38 / 100 - inset, c);
    canvas->fillCircle(cx, cy - r * 42 / 100, r * 48 / 100 - inset, c);
    canvas->fillRect(cx - bw / 2 + inset, base, bw - 2 * inset, bandY - base + 1, c);
  };
  puff(0, INK);
  puff(t, PAPER);
  canvas->fillRect(cx - bw / 2 + t, cy - r * 30 / 100, bw - 2 * t, bandY - (cy - r * 30 / 100), PAPER);  // where the circles meet
  canvas->fillRoundRect(cx - bw / 2, bandY, bw, bandH, 3, INK);
  for (int i = 1; i < 3; i++) canvas->fillRect(cx - bw / 2 + i * bw / 3 - 1, bandY + 3, 2, bandH - 6, PAPER);  // its pleats
}

static const GFXfont *recipeBody() { return TALL ? &FreeSans12pt7b : &FreeSans18pt7b; }
static const GFXfont *recipeBold() { return TALL ? &FreeSansBold12pt7b : &FreeSansBold18pt7b; }
static int recipeLine() { return TALL ? 32 : 42; }

// ---- one recipe: its blocks, cut into pages

static const int RECIPE_FOOT_H = 70;

static int recipeTextX() { return TALL ? 66 : 82; }

static int recipeBlockH(const RecipeBlock &b) {
  const Recipe &r = recipeShown;
  int w = W - recipeTextX() - 24, L = recipeLine();
  switch (b.kind) {
    case 0: return wrapped(&FreeSansBold24pt7b, r.title, W - 48).size() * 52 + 54;
    case 1: return 58;
    case 2: {
      const RecipeIngredient &in = r.ingredients[b.index];
      String s = in.qty.length() ? in.qty + "  " + in.item : in.item;
      return max(44, (int)wrapped(recipeBody(), s, w).size() * L + 12);
    }
    case 3: return wrapped(recipeBody(), r.steps[b.index], w).size() * L + 16;
    default: return wrapped(recipeBody(), r.tips[b.index], w).size() * L + 12;
  }
}

static std::vector<RecipeBlock> recipeBlocks() {
  std::vector<RecipeBlock> out;
  const Recipe &r = recipeShown;
  auto add = [&](int kind, int index) {
    RecipeBlock b = {(uint8_t)kind, (int16_t)index, 0};
    b.h = recipeBlockH(b);
    out.push_back(b);
  };
  add(0, 0);
  if (r.ingredients.size()) add(1, 0);
  for (size_t i = 0; i < r.ingredients.size(); i++) add(2, i);
  if (r.steps.size()) add(1, 1);
  for (size_t i = 0; i < r.steps.size(); i++) add(3, i);
  if (r.tips.size()) add(1, 2);
  for (size_t i = 0; i < r.tips.size(); i++) add(4, i);
  return out;
}

// Where each page starts; a heading never ends a page, and a block taller
// than a page gets one of its own (cut at its foot).
static std::vector<int> recipePageStarts(const std::vector<RecipeBlock> &blocks) {
  std::vector<int> starts = {0};
  int top = BODY_Y + 12, bottom = H - RECIPE_FOOT_H - 6, y = top;
  for (int i = 0; i < (int)blocks.size(); i++) {
    int need = blocks[i].h + (blocks[i].kind == 1 && i + 1 < (int)blocks.size() ? blocks[i + 1].h : 0);
    if (y + need > bottom && i > starts.back()) starts.push_back(i), y = top + (blocks[i].kind == 1 ? 0 : 16);  // "Method, more"
    y += blocks[i].h;
  }
  return starts;
}

static void drawRecipeOpen() {
  const Recipe &r = recipeShown;
  std::vector<RecipeBlock> blocks = recipeBlocks();
  std::vector<int> starts = recipePageStarts(blocks);
  recipePages = starts.size();
  recipePage = constrain(recipePage, 0, recipePages - 1);
  int first = starts[recipePage], last = recipePage + 1 < recipePages ? starts[recipePage + 1] : blocks.size();
  int y = BODY_Y + 12, tx = recipeTextX(), w = W - tx - 24, L = recipeLine(), bottom = H - RECIPE_FOOT_H - 6;
  recipeTickHit.clear();
  recipeTickBottom.clear();
  const char *const HEADS[] = {T(S_INGREDIENTS), T(S_METHOD), T(S_TIPS)};
  char line[80];
  if (first > 0 && blocks[first].kind != 1) {  // a page that carries on a section: its name again, small
    int k = blocks[first].kind == 2 ? 0 : blocks[first].kind == 3 ? 1 : 2;
    snprintf(line, sizeof line, T(S_SECTION_MORE), HEADS[k]);
    text(24, y + 10, &FreeSansBold9pt7b, line);
    y += 16;
  }
  for (int i = first; i < last; i++) {
    const RecipeBlock &b = blocks[i];
    if (y + b.h > bottom + 4 && i > first) break;
    switch (b.kind) {
      case 0: {  // the title, then the time and how many it serves
        std::vector<String> lines = wrapped(&FreeSansBold24pt7b, r.title, W - 48);
        for (size_t k = 0; k < lines.size(); k++) text(24, y + 42 + k * 52, &FreeSansBold24pt7b, lines[k].c_str());
        int my = y + lines.size() * 52 + 30, mx = 24;
        if (r.time.length()) {
          clockGlyph(mx + 13, my - 8, 26);
          text(mx + 36, my, &FreeSansBold12pt7b, r.time.c_str());
          mx = canvas->getCursorX() + 30;
        }
        if (r.serves) {
          personGlyph(mx + 12, my - 8, 26);
          snprintf(line, sizeof line, T(S_SERVES), r.serves);
          text(mx + 32, my, &FreeSansBold12pt7b, line);
          mx = canvas->getCursorX() + 30;
        }
        snprintf(line, sizeof line, T(S_RECIPE_COUNTS), TP(S_INGREDIENTS_N, r.ingredients.size()).c_str(), TP(S_STEPS_N, r.steps.size()).c_str());
        if (mx + textW(&FreeSans12pt7b, line) < W - 24) text(mx, my, &FreeSans12pt7b, line);
        break;
      }
      case 1: {  // a section: its picture and name, a rule under it
        int cy = y + 30;
        if (b.index == 0) bowlGlyph(40, cy, 30);
        else if (b.index == 1) stepsGlyph(40, cy, 30);
        else bulbGlyph(40, cy, 30);
        text(68, cy + 10, &FreeSansBold18pt7b, HEADS[b.index]);
        canvas->drawFastHLine(24, y + b.h - 6, W - 48, INK);
        canvas->drawFastHLine(24, y + b.h - 5, W - 48, INK);
        break;
      }
      case 2: {  // an ingredient: a tick box, the amount in bold, then what
        const RecipeIngredient &in = r.ingredients[b.index];
        bool done = recipeTicks >> b.index & 1;
        checkBox(24, y + (TALL ? 4 : 8), done);
        recipeTickHit.push_back({(int16_t)y, (int16_t)b.index});
        recipeTickBottom.push_back(y + b.h);
        std::vector<String> lines = wrapped(recipeBody(), in.qty.length() ? in.qty + "  " + in.item : in.item, w);
        for (size_t k = 0; k < lines.size(); k++) {
          int ly = y + (k + 1) * L - (TALL ? 4 : 8);
          if (k == 0 && in.qty.length() && lines[0].startsWith(in.qty)) {  // the amount bold
            text(tx, ly, recipeBold(), in.qty.c_str());
            text(canvas->getCursorX(), ly, recipeBody(), lines[0].substring(in.qty.length()).c_str());
          } else text(tx, ly, recipeBody(), lines[k].c_str());
          if (done) canvas->drawFastHLine(tx, ly - L / 3, textW(recipeBody(), lines[k].c_str()), INK);
        }
        break;
      }
      case 3: {  // a step: its number in a black disc
        int rr = TALL ? 15 : 18;
        canvas->fillCircle(24 + rr, y + rr + 4, rr, INK);
        canvas->setTextColor(PAPER);
        snprintf(line, sizeof line, "%d", b.index + 1);
        textCentre(24 + rr, y + rr + 11, &FreeSansBold12pt7b, line);
        canvas->setTextColor(INK);
        std::vector<String> lines = wrapped(recipeBody(), r.steps[b.index], w);
        for (size_t k = 0; k < lines.size(); k++) {
          int ly = y + (k + 1) * L - (TALL ? 6 : 8);
          if (ly > bottom) break;
          text(tx, ly, recipeBody(), lines[k].c_str());
        }
        break;
      }
      default: {  // a tip
        canvas->fillCircle(38, y + L / 2, 5, INK);
        std::vector<String> lines = wrapped(recipeBody(), r.tips[b.index], w);
        for (size_t k = 0; k < lines.size(); k++) text(tx, y + (k + 1) * L - (TALL ? 6 : 8), recipeBody(), lines[k].c_str());
      }
    }
    y += b.h;
  }
  // The foot: Back, where this page is, Delete (tap twice).
  int fy = H - RECIPE_FOOT_H + 6, bh = RECIPE_FOOT_H - 16, bw = TALL ? 120 : 150;
  pillButton(16, fy, bw, bh, fitted(&FreeSansBold12pt7b, T(S_BACK), bw - 16).c_str(), false, &FreeSansBold12pt7b);
  bool demoOne = r.file.startsWith("demo:") || !r.file.length();
  if (!demoOne || recipesDemoOn())
    pillButton(W - 16 - bw, fy, bw, bh, fitted(&FreeSansBold12pt7b, T(recipeDeleteArmed ? S_RECIPE_SURE : S_NOTE_DELETE), bw - 16).c_str(), recipeDeleteArmed, &FreeSansBold12pt7b);
  if (recipePages > 1) {
    snprintf(line, sizeof line, "%d / %d", recipePage + 1, recipePages);
    textCentre(W / 2, fy + bh / 2 - (TALL ? 2 : 0), &FreeSansBold12pt7b, line);
    textCentre(W / 2, fy + bh / 2 + 22, &FreeSans9pt7b, T(recipePage + 1 < recipePages ? S_LIST_MORE : S_LIST_BACK));
  }
}

// ---- the saved list

static const int RECIPE_ROW = 66;
static int recipeListTop() { return BODY_Y + (TALL ? 196 : 132); }
static int recipeListRows() { return max(1, (H - recipeListTop() - 34) / RECIPE_ROW); }
static int recipeAskW() { return TALL ? (W - 64) / 2 : 250; }

static void drawRecipeList() {
  std::vector<RecipeEntry> &all = recipesList();
  // The two ways to ask, side by side.
  int y = BODY_Y + 14, bw = recipeAskW(), bh = 64;
  for (int k = 0; k < 2; k++) {
    int x = 24 + k * (bw + 16);
    bool on = k == 0 && recipeListening;
    if (on || k == 0) canvas->fillRoundRect(x, y, bw, bh, 32, INK);
    else canvas->drawRoundRect(x, y, bw, bh, 32, INK), canvas->drawRoundRect(x + 1, y + 1, bw - 2, bh - 2, 31, INK);
    uint16_t fg = k == 0 ? PAPER : INK;
    if (k == 0) micGlyph(x + 40, y + bh / 2, fg);
    else keyboardGlyph(x + 42, y + bh / 2, fg);
    canvas->setTextColor(fg);
    text(x + 74, y + bh / 2 + 8, &FreeSansBold12pt7b, T(k == 0 ? (recipeListening ? S_LISTENING : S_RECIPE_SAY) : S_RECIPE_TYPE));
    canvas->setTextColor(INK);
  }
  // What's happening, or what the AI said.
  int sy = y + bh + (TALL ? 34 : 32);
  String say = recipeListening ? String(T(S_KB_LISTENING)) : recipeThinking() ? String(T(S_RECIPE_WRITING)) : recipeSay.length() ? recipeSay : String(T(S_RECIPE_HINT));
  const GFXfont *sf = recipeThinking() || recipeListening ? &FreeSansBold12pt7b : &FreeSans12pt7b;
  if (TALL) {
    std::vector<String> lines = wrapped(sf, say, W - 48);
    for (size_t i = 0; i < lines.size() && i < 3; i++) text(24, sy + i * 28, sf, lines[i].c_str());
  } else text(24, sy, sf, fitted(sf, say, W - 48).c_str());
  int top = recipeListTop();
  canvas->drawFastHLine(24, top - 10, W - 48, INK);
  recipeRowHitTop = top;
  recipeRowsShown = 0;
  if (all.empty()) {
    chefHat(W / 2, top + (TALL ? 120 : 90), TALL ? 120 : 100, 5);
    textCentre(W / 2, top + (TALL ? 240 : 190), &FreeSansBold12pt7b, T(S_RECIPES_EMPTY));
    std::vector<String> lines = wrapped(&FreeSans12pt7b, T(S_RECIPE_TRY), W - 60);
    for (size_t i = 0; i < lines.size(); i++) textCentre(W / 2, top + (TALL ? 276 : 224) + i * 28, &FreeSans12pt7b, lines[i].c_str());
    return;
  }
  int per = recipeListRows(), pages = (all.size() + per - 1) / per;
  recipeListPage = constrain(recipeListPage, 0, pages - 1);
  char line[48];
  for (int row = 0; row < per; row++) {
    int at = recipeListPage * per + row;
    if (at >= (int)all.size()) break;
    const RecipeEntry &e = all[at];
    int ry = top + row * RECIPE_ROW;
    recipeRowsShown++;
    chefHat(46, ry + RECIPE_ROW / 2 - 4, 36, 3);
    text(82, ry + 28, &FreeSansBold12pt7b, fitted(&FreeSansBold12pt7b, e.title, W - 82 - 50).c_str());
    String meta = e.time;
    if (e.serves) meta += String(meta.length() ? ", " : "") + TF(S_SERVES_LOWER, e.serves);
    if (e.added > 1700000000) {
      time_t t = e.added;
      tStrftime(line, sizeof line, T(S_SAVED_ON), localtime(&t));
      meta += String(meta.length() ? ", " : "") + line;
    }
    text(82, ry + 54, &FreeSans9pt7b, fitted(&FreeSans9pt7b, meta, W - 82 - 50).c_str());
    chevron(W - 26, ry + RECIPE_ROW / 2 - 4);
    if (row + 1 < per && at + 1 < (int)all.size()) canvas->drawFastHLine(82, ry + RECIPE_ROW - 2, W - 106, INK);
  }
  snprintf(line, sizeof line, pages > 1 ? "%d saved   %d / %d   swipe up for more" : "%d saved", (int)all.size(), recipeListPage + 1, pages);
  textRight(W - 24, H - 10, &FreeSans9pt7b, line);
}

static void drawRecipes() {
  if (recipeMode == RM_TYPING) return keyboardDraw(noteKb, BODY_Y + 4);
  if (!notesAiConfigured() && recipesList().empty() && recipeMode == RM_LIST && !demoMode)
    return drawSetupHint(appName(APP_RECIPES), T(S_RECIPES_SETUP));
  if (recipeMode == RM_OPEN) return drawRecipeOpen();
  drawRecipeList();
}

// Opens a saved one (or a demo one), ticks cleared.
static void recipeOpenEntry(const RecipeEntry &e) {
  String why;
  bool ok = e.file.startsWith("demo:") ? recipeDemoLoad(e.file.substring(5).toInt(), recipeShown) : recipeLoad(e.file, recipeShown, why);
  if (!ok) {
    recipeSay = TF(S_RECIPE_UNREADABLE, why.c_str());
    recipeMode = RM_LIST;
  } else {
    recipeMode = RM_OPEN;
    recipePage = 0;
    recipeTicks = 0;
    recipeDeleteArmed = false;
  }
  render(false);
}

// A request, typed or heard: the notes task asks the AI (notesPoll gets the answer).
static void recipeAsk(NotesJob kind, int16_t *pcm, size_t samples, const String &typed) {
  String why;
  if (!notesAiConfigured()) {
    free(pcm);
    recipeSay = T(S_RECIPE_NO_KEY);
  } else if (!netUp()) {
    free(pcm);
    recipeSay = T(S_RECIPE_NO_WIFI);
  } else if (!notesStart(kind, pcm, samples, typed, why)) {
    recipeSay = why;
  } else {
    recipeJob = true;
    recipeSay = "";
  }
  voiceBusy = notesBusy();
  recipeMode = RM_LIST;
  recipeListPage = 0;
  render(false);
}

// Say a dish: tap the button, speak, tap again (or hold OK and let go).
static void recipeVoice(bool byTouch) {
  if (notesBusy()) {
    recipeSay = T(recipeThinking() ? S_RECIPE_STILL : S_RECIPE_BUSY_NOTE);
    if (byTouch) waitForLift();
    return render(false);
  }
  recipeListening = true;
  voiceBusy = true;
  listenHint = T(byTouch ? S_LISTEN_HINT : S_LISTEN_HINT_OK);
  render(false);
  int16_t *pcm = nullptr;
  micTapPhase = 0;
  size_t samples = byTouch ? micRecord(keepListeningTouch, &pcm) : micRecord([] { return digitalRead(PIN_BTN_OK) == LOW; }, &pcm);
  recipeListening = false;
  listenHint = nullptr;
  if (byTouch) waitForLift();
  voiceNotes++;
  beep(2000, 40);
  if (samples < 16000 / 2) {
    free(pcm);
    voiceBusy = false;
    recipeSay = samples ? T(S_TOO_SHORT_SENT) : micError();
    return render(false);
  }
  recipeAsk(JOB_RECIPE_VOICE, pcm, samples, "");
}

static void recipeType() {
  keyboardBegin(noteKb, "", T(S_RECIPE_ASK), T(S_RECIPE_EXAMPLE), 200);
  recipeMode = RM_TYPING;
  render(false);
}

static void recipeTypeResult(int r) {
  if (r == KB_CHANGED) return redrawSoon();
  if (r == KB_CANCEL) {
    if (noteJobPending()) notesCancel();  // dictation on its way: not wanted now
    recipeMode = RM_LIST;
    return render(false);
  }
  if (r != KB_DONE) return;
  if (notesBusy()) {
    noteKb.note = T(S_KB_STILL_SPEECH);
    return render(false);
  }
  String typed = noteKb.text;
  typed.trim();
  if (!typed.length()) {
    recipeMode = RM_LIST;
    return render(false);
  }
  recipeAsk(JOB_RECIPE_TYPED, nullptr, 0, typed);
}

// The AI's answer, on the loop: parsed, saved (the flash is written here) and opened.
static void recipeArrived(const String &say, const String &heard, const String &raw) {
  recipeJob = false;
  if (say.length()) {
    recipeSay = say;
  } else {
    Recipe r;
    String why, dropped;
    if (!recipeParse(raw, r, why)) {
      recipeSay = why;
      Serial.printf("recipes: not a recipe: %s\n", raw.substring(0, 200).c_str());
    } else {
      bool saved = recipeSave(r, dropped);
      recipeShown = r;
      recipeMode = RM_OPEN;
      recipePage = 0;
      recipeTicks = 0;
      recipeDeleteArmed = false;
      recipeSay = !saved && !recipesDemoOn() ? String(T(S_RECIPE_SAVE_FAILED))
                  : dropped.length()           ? TF(S_RECIPE_SAVED_DROPPED, dropped.c_str())
                                               : TF(S_RECIPE_SAVED, r.title.c_str());
    }
  }
  Serial.printf("recipes: asked \"%s\": %s\n", heard.c_str(), recipeSay.c_str());
  if (screen == SCREEN_APP && app == APP_RECIPES) render(false);
}

static void recipesTap(int x, int y) {
  if (recipeMode == RM_TYPING) return recipeTypeResult(keyboardTap(noteKb, x, y));
  if (recipeMode == RM_LIST && recipeThinking()) {  // the Thinking card covers the list: a tap anywhere cancels
    notesCancel();
    recipeJob = false;
    recipeSay = T(S_CANCELLED);
    return render(false);
  }
  if (recipeMode == RM_OPEN) {
    if (y >= H - RECIPE_FOOT_H) {  // the foot
      int bw = TALL ? 120 : 150;
      if (x < 16 + bw + 10) {
        recipeMode = RM_LIST;
        return render(false);
      }
      if (x > W - 16 - bw - 10 && !recipeShown.file.startsWith("demo:")) {
        if (!recipeDeleteArmed) {
          recipeDeleteArmed = true;
          return render(false);
        }
        recipeDelete(recipeShown.file);
        recipeSay = TF(S_RECIPE_DELETED, recipeShown.title.c_str());
        recipeMode = RM_LIST;
        recipeDeleteArmed = false;
        return render(false);
      }
      return;
    }
    if (recipeDeleteArmed) {
      recipeDeleteArmed = false;
      return render(false);
    }
    for (size_t i = 0; i < recipeTickHit.size(); i++)  // an ingredient: tick it, or untick
      if (y >= recipeTickHit[i].first && y < recipeTickBottom[i]) {
        recipeTicks ^= 1ULL << recipeTickHit[i].second;
        return render(false);
      }
    return;
  }
  if (!notesAiConfigured() && recipesList().empty() && !demoMode) return;  // the setup card
  int askY = BODY_Y + 14, bw = recipeAskW();
  if (y >= askY - 6 && y < askY + 64 + 10) {
    if (x < 24 + bw + 8) return recipeVoice(true);
    if (x < 24 + 2 * bw + 24) {
      if (recipeThinking()) return;
      return recipeType();
    }
    return;
  }
  if (recipeThinking() && y < recipeListTop() - 10) {  // the line says "tap here to cancel"
    notesCancel();
    recipeJob = false;
    recipeSay = T(S_CANCELLED);
    return render(false);
  }
  if (y >= recipeRowHitTop) {
    int row = (y - recipeRowHitTop) / RECIPE_ROW;
    if (row < recipeRowsShown) recipeOpenEntry(recipesList()[recipeListPage * recipeListRows() + row]);
  }
}

// Up and down: the pages (of the list, or of the recipe). Sideways changes app, as everywhere.
static bool recipesSwipe(int dx, int dy) {
  if (recipeMode == RM_TYPING) return true;  // typing: a sloppy tap mustn't change app
  if (abs(dx) > abs(dy)) return false;
  if (recipeMode == RM_OPEN) {
    if (dy > 0 && recipePage == 0) {
      recipeMode = RM_LIST;
      render(false);
      return true;
    }
    int before = recipePage;
    recipePage = constrain(recipePage + (dy < 0 ? 1 : -1), 0, recipePages - 1);
    if (recipePage != before) render(false);
    return true;
  }
  int per = recipeListRows(), pages = max(1, ((int)recipesList().size() + per - 1) / per), before = recipeListPage;
  recipeListPage = constrain(recipeListPage + (dy < 0 ? 1 : -1), 0, pages - 1);
  if (recipeListPage != before) render(false);
  return true;
}

// OK: Done while typing, cancel while it writes, the next page (round to the first) of a recipe.
static void recipesAction() {
  if (recipeMode == RM_TYPING) return recipeTypeResult(KB_DONE);
  if (recipeThinking()) {
    notesCancel();
    recipeJob = false;
    recipeSay = T(S_CANCELLED);
    return render(false);
  }
  if (recipeMode == RM_OPEN) {
    recipePage = recipePage + 1 < recipePages ? recipePage + 1 : 0;
    return render(false);
  }
  int per = recipeListRows(), pages = max(1, ((int)recipesList().size() + per - 1) / per);
  recipeListPage = (recipeListPage + 1) % pages;
  render(false);
}
