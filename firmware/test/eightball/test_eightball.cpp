// The 8 Ball's answers and the Decisions API's reply (eightball.h), on this computer: ./run.sh
#include <cstdio>
#include <string>

#include "eightball.h"

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

int main() {
  using namespace eightball;
  // Ten answers, five yes, two maybe, three no; keys unique; no quotes or backslashes in what goes in the JSON.
  int kinds[3] = {};
  for (int i = 0; i < COUNT; i++) {
    kinds[ANSWERS[i].kind]++;
    CHECK(keyIndex(ANSWERS[i].key, strlen(ANSWERS[i].key)) == i);
    for (const char *p : {ANSWERS[i].key, ANSWERS[i].criterion}) CHECK(!strchr(p, '"') && !strchr(p, '\\'));
  }
  CHECK(kinds[YES] == 5 && kinds[MAYBE] == 2 && kinds[NO] == 3);
  CHECK(!strchr(STATE_INTRO, '"') && !strchr(STATE_INTRO, '\\'));

  std::string q;
  appendQuestions(q);
  CHECK(q.rfind("{\"ball\":{\"type\":\"choice\",", 0) == 0);
  CHECK(q.find("\"no_way\":\"A firm no") != std::string::npos);
  int depth = 0;
  for (char c : q) depth += c == '{' ? 1 : c == '}' ? -1 : 0;
  CHECK(depth == 0);

  // A reply as the API gives it.
  CHECK(parseChoice("{\"id\":\"x\",\"model\":\"liquid/d1.3-ultra\",\"answers\":{\"ball\":{\"type\":\"choice\",\"choice\":\"no_way\","
                    "\"probabilities\":{\"no_way\":0.8,\"not_likely\":0.2},\"confidence\":0.8}},\"usage\":{}}") == 9);
  CHECK(parseChoice("{\"answers\": {\"ball\": {\"type\": \"choice\", \"choice\" : \"absolutely_yes\"}}}") == 0);
  CHECK(parseChoice("{\"answers\":{\"ball\":{\"choice\":\"hard_to_say\",\"type\":\"choice\"}}}") == 6);
  // Not an answer: a refusal, an error, an unknown key, nothing.
  CHECK(parseChoice("{\"answers\":{\"ball\":{\"type\":\"refusal\",\"refusal\":\"no\"}}}") == -1);
  CHECK(parseChoice("{\"error\":{\"code\":400,\"message\":\"choice must be one of\"}}") == -1);
  CHECK(parseChoice("{\"answers\":{\"ball\":{\"type\":\"choice\",\"choice\":\"maybe_later\"}}}") == -1);
  CHECK(parseChoice("{\"answers\":{\"ball\":{\"type\":\"choice\",\"choice\":\"no_w") == -1);
  CHECK(parseChoice("") == -1 && parseChoice(nullptr) == -1);

  std::printf(failures ? "eightball: %d failed\n" : "eightball: all passed\n", failures);
  return failures ? 1 : 0;
}
