// Games: the 8 Ball (games_eightball.ino). English only for now: T() shows English where a language
// has no row. The ten answers are in eightball.h's order (S_8B_A0 ... S_8B_A9): five yes, two maybe, three no.
S(S_G_EIGHTBALL, "8 Ball")  // the game's name: under its tile (12pt, ~110 px), the status bar
S(S_8B_LINE, "Ask it anything")  // the launcher's line under the name (9pt, two short lines at most)
S(S_8B_LINE_LAST, "Last: %s")  // the launcher's line: the last answer
S(S_8B_PROMPT, "Ask a yes-or-no question")  // under the ball before the first question (bold 12pt)
S(S_8B_SPEAK, "Speak")  // the round microphone button's label (9pt, under it)
S(S_8B_TYPE, "Type")  // the round keyboard button's label (9pt, under it)
S(S_8B_AGAIN, "Ask again")  // the button: the same question once more
S(S_8B_KB, "Ask the 8 ball...")  // the keyboard's prompt
S(S_8B_KB_EG, "Will it be sunny tomorrow?")  // the keyboard's grey example
S(S_8B_SHAKING, "The 8 ball is thinking...")  // while the decision model answers (bold 12pt)
S(S_8B_BY_MODEL, "Picked by d1.3-ultra")  // the small line under the answer: the decision model chose it
S(S_8B_BY_CHANCE, "Picked at random")  // the small line: the board chose it, as the toy does
S(S_8B_BY_CHANCE_WHY, "Picked at random: %s")  // ... and why not the model, in a few words
S(S_8B_NO_PICK, "the model didn't pick one")  // why: a reply with no answer of the ten
S(S_8B_NOT_OPENROUTER, "the AI service isn't OpenRouter")  // why: decision models are on OpenRouter only
S(S_8B_A0, "Absolutely, yes.")
S(S_8B_A1, "The stars say yes.")
S(S_8B_A2, "Count on it.")
S(S_8B_A3, "Looks good to me.")
S(S_8B_A4, "Probably, yes.")
S(S_8B_A5, "Can't tell yet. Ask again.")
S(S_8B_A6, "Hard to say.")
S(S_8B_A7, "Not likely.")
S(S_8B_A8, "I wouldn't bet on it.")
S(S_8B_A9, "No way.")
