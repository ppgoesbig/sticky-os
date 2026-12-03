// Fork: the Articles app's plain parts (articles.h): links, Jina Reader's
// title, file names; its library (BookLibrary's flat mode, on a folder under
// build/articles_test); and the meta lines ("Title: ...", Jina's "URL
// Source: ...") kept off the pages.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <string>
#include <vector>

#include "articles.h"
#include "booklib.h"
#include "ebook.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static std::string readFile(const std::string &path) {
  std::string s;
  FILE *f = fopen(path.c_str(), "rb");
  if (!f) return s;
  char b[4096];
  size_t n;
  while ((n = fread(b, 1, sizeof b, f)) > 0) s.append(b, n);
  fclose(f);
  return s;
}
static void writeFile(const std::string &path, const std::string &text) {
  FILE *f = fopen(path.c_str(), "wb");
  if (!f) abort();
  fwrite(text.data(), 1, text.size(), f);
  fclose(f);
}

static void links() {
  std::string out;
  CHECK(articlesLinkOk("https://www.anthropic.com/research/wellbeing-ai-use", out));
  CHECK(out == "https://www.anthropic.com/research/wellbeing-ai-use");
  CHECK(articlesLinkOk("  http://example.org/a?b=c#d \n", out) && out == "http://example.org/a?b=c#d");
  CHECK(articlesLinkOk("HTTPS://Example.org", out));
  CHECK(!articlesLinkOk("", out) && out.empty());
  CHECK(!articlesLinkOk("example.org/page", out));
  CHECK(!articlesLinkOk("ftp://example.org/x", out));
  CHECK(!articlesLinkOk("https://localhost/x", out));  // no dot: not a site on the internet
  CHECK(!articlesLinkOk("https://exa mple.org/x", out));
  CHECK(!articlesLinkOk(("https://example.org/" + std::string(1000, 'a')).c_str(), out));
  CHECK(articlesReaderUrl("https://example.org/a") == "https://r.jina.ai/https://example.org/a");
}

static void titles() {
  const char *jina = "Title: Wellbeing and AI use: a study of 2,000 Claude users \\ Anthropic\r\n\r\nURL Source: https://x.org/\n\nMarkdown Content:\n# Hi\n";
  CHECK(articlesReplyTitle(jina, strlen(jina)) == "Wellbeing and AI use: a study of 2,000 Claude users \\ Anthropic");
  const char *none = "# Just text\n\nTitle: too late\n";
  CHECK(articlesReplyTitle(none, 10) == "");
  CHECK(articlesFileName("Wellbeing and AI use: a study of 2,000 Claude users \\ Anthropic", "https://x.org", ".md") ==
        "Wellbeing and AI use a study of 2,000 Claude users Anthropic.md");
  CHECK(articlesFileName("", "https://www.example.org/blog/post-one/?utm=x", ".html") == "example.org blog post-one.html");
  CHECK(articlesFileName("...", "https://", ".md") == "Article.md");
  CHECK(articlesFileName("  .hidden title. ", "https://x.org", ".md") == "hidden title.md");
  std::string longName = articlesFileName(std::string(79, 'a') + "\xC3\xA9" + "zzz", "https://x.org", ".md");
  CHECK(longName == std::string(79, 'a') + ".md");  // not cut inside the é
  CHECK(articlesSafeName(articlesFileName("Q&A: what? <yes> | no", "https://x.org", ".md").c_str()));
  CHECK(!articlesSafeName(".hidden.md") && !articlesSafeName("a/b.md") && articlesSafeName("Café.md"));
}

static void flatLibrary() {
  std::string root = "build/articles_test";
  if (system(("rm -rf '" + root + "'").c_str()) != 0) abort();
  mkdir(root.c_str(), 0777);
  mkdir((root + "/sub").c_str(), 0777);
  mkdir((root + "/.sticky").c_str(), 0777);
  writeFile(root + "/one.md", "Title: The First\nAuthor: Someone\n\nURL Source: https://x.org/\n\nMarkdown Content:\n# The First\n\nWords.\n");
  writeFile(root + "/sub/two.txt", "Two.\n");
  writeFile(root + "/.sticky/fetched.txt", "one.md\tabc\n");  // the app's own: not an article
  writeFile(root + "/photo.jpg", "x");
  BookLibrary lib(root.c_str(), true);
  lib.scanBegin();
  while (lib.scanStep()) {}
  CHECK(lib.state() == LS_OK);
  CHECK(lib.count() == 2);
  std::vector<std::string> paths;
  LibBook b;
  for (int i = 0; i < lib.count(); i++)
    if (lib.book(i, b)) paths.push_back(b.path);
  CHECK(paths.size() == 2);
  bool one = false, two = false;
  for (const std::string &p : paths) one |= p == "one.md", two |= p == "sub/two.txt";
  CHECK(one && two);
  // Opened: the meta lines make its title and author, and aren't on its pages.
  int i = -1;
  for (int k = 0; k < lib.count(); k++)
    if (lib.book(k, b) && !strcmp(b.path, "one.md")) i = k;
  CHECK(i >= 0);
  if (i >= 0) {
    CHECK(lib.openBegin(i, 1000));
    int p;
    while ((p = lib.openStep()) >= 0 && p < BOOK_DONE) {}
    CHECK(p == BOOK_DONE);
    CHECK(!strcmp(lib.openTitle(), "The First") && !strcmp(lib.openAuthor(), "Someone"));
    std::string flow = readFile(lib.flowPath());
    CHECK(flow.find("Words.") != std::string::npos);
    CHECK(flow.find("Title:") == std::string::npos && flow.find("Author:") == std::string::npos);
    CHECK(flow.find("URL Source") == std::string::npos && flow.find("Markdown Content") == std::string::npos);
    lib.closeBook();
  }
  // An empty folder is empty, not "no folder".
  std::string empty = root + "/../articles_test_empty";
  if (system(("rm -rf '" + empty + "'").c_str()) != 0) abort();
  mkdir(empty.c_str(), 0777);
  BookLibrary none(empty.c_str(), true);
  none.scanBegin();
  CHECK(none.state() == LS_EMPTY);
}

int main(int argc, char **argv) {
  links();
  titles();
  flatLibrary();
  if (fails) printf("articles: %d failed\n", fails);
  else printf("articles: ok\n");
  return fails ? 1 : 0;
}
