// Fork: the Articles app's plain parts (articles.h): the articles.source
// setting, GitHub's folder listing (fixtures/articles-listing.json is a real
// reply), safe names and the API's addresses; its library (BookLibrary's
// flat mode, on a folder under build/articles_test); and Markdown's meta
// lines ("Title: ...") kept off the pages.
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

static void sources() {
  ArticleSource s;
  CHECK(articlesSourceParse("https://github.com/me/reading/tree/main/articles", s));
  CHECK(s.owner == "me" && s.repo == "reading" && s.ref == "main" && s.path == "articles");
  CHECK(articlesSourceParse("  https://github.com/me/reading/tree/dev/a/b/  ", s));
  CHECK(s.ref == "dev" && s.path == "a/b");
  CHECK(articlesSourceParse("https://github.com/me/reading", s));
  CHECK(s.owner == "me" && s.repo == "reading" && s.ref.empty() && s.path.empty());
  CHECK(articlesSourceParse("github.com/me/reading.git", s) && s.repo == "reading");
  CHECK(articlesSourceParse("me/reading/articles", s));
  CHECK(s.ref.empty() && s.path == "articles");
  CHECK(articlesSourceParse("me/reading/tree/x", s) && s.ref.empty() && s.path == "tree/x");  // not a URL: "tree" is a folder
  CHECK(articlesSourceParse("https://github.com/me/reading/tree/main/articles?tab=readme#top", s) && s.path == "articles");
  CHECK(!articlesSourceParse("", s));
  CHECK(!articlesSourceParse("me", s));
  CHECK(!articlesSourceParse("https://github.com/me", s));
  CHECK(!articlesSourceParse("me/../x", s));
  CHECK(!articlesSourceParse("me/re po", s));

  articlesSourceParse("https://github.com/me/reading/tree/main/my articles", s);  // a space: refused
  CHECK(s.owner.empty());
  articlesSourceParse("https://github.com/me/reading/tree/main/articles", s);
  CHECK(articlesListUrl(s) == "https://api.github.com/repos/me/reading/contents/articles?ref=main");
  CHECK(articlesFileUrl(s, "Wellbeing & AI.md") == "https://api.github.com/repos/me/reading/contents/articles/Wellbeing%20%26%20AI.md?ref=main");
  articlesSourceParse("me/reading", s);
  CHECK(articlesListUrl(s) == "https://api.github.com/repos/me/reading/contents");
  CHECK(articlesFileUrl(s, "a.md") == "https://api.github.com/repos/me/reading/contents/a.md");
}

static void names() {
  CHECK(articlesSafeName("wellbeing-and-ai-use.md"));
  CHECK(articlesSafeName("Café notes.txt"));
  CHECK(!articlesSafeName(""));
  CHECK(!articlesSafeName(".hidden.md"));
  CHECK(!articlesSafeName("a/b.md"));
  CHECK(!articlesSafeName("a:b.md"));
  CHECK(!articlesSafeName("what?.md"));
  CHECK(!articlesSafeName("ends with space "));
  CHECK(!articlesSafeName(std::string(121, 'a').c_str()));
}

static void listings(const char *fixtures) {
  std::string json = readFile(std::string(fixtures) + "/articles-listing.json");
  CHECK(json.size() > 1000);
  std::vector<ArticleRemote> out;
  CHECK(articlesParseListing(json.data(), json.size(), out));
  // The docs folder: three Markdown files; the two folders and the picture are left out.
  CHECK(out.size() == 3);
  if (out.size() == 3) {
    CHECK(out[0].name == "development.md" && out[0].sha.size() == 40 && out[0].size > 1000);
    CHECK(out[1].name == "guide.md");
    CHECK(out[2].name == "protocol.md");
  }
  // Escapes in a name; a dir; a file Books can't read; an unsafe name.
  const char *mine =
      "[{\"name\": \"Caf\\u00e9 \\\"notes\\\".md\", \"sha\": \"abc\", \"size\": 12, \"type\": \"file\"},"
      " {\"name\": \"sub\", \"sha\": \"def\", \"size\": 0, \"type\": \"dir\"},"
      " {\"name\": \"photo.jpg\", \"sha\": \"123\", \"size\": 9, \"type\": \"file\"},"
      " {\"name\": \".secret.md\", \"sha\": \"456\", \"size\": 9, \"type\": \"file\"},"
      " {\"name\": \"book.epub\", \"sha\": \"789\", \"size\": 40000, \"type\": \"file\", \"_links\": {\"self\": \"x\"}}]";
  CHECK(articlesParseListing(mine, strlen(mine), out));
  CHECK(out.size() == 1);  // the first has a quote in its name: unsafe on the card
  if (out.size() == 1) CHECK(out[0].name == "book.epub" && out[0].size == 40000 && out[0].sha == "789");
  const char *cafe = "[{\"name\": \"Caf\\u00e9.md\", \"sha\": \"abc\", \"size\": 12, \"type\": \"file\"}]";
  CHECK(articlesParseListing(cafe, strlen(cafe), out) && out.size() == 1 && out[0].name == "Caf\xC3\xA9.md");
  // A file's own entry, or GitHub's error: not a listing.
  const char *one = "{\"name\": \"a.md\", \"type\": \"file\"}";
  CHECK(!articlesParseListing(one, strlen(one), out));
  CHECK(articlesParseListing("[]", 2, out) && out.empty());
}

static void flatLibrary() {
  std::string root = "build/articles_test";
  if (system(("rm -rf '" + root + "'").c_str()) != 0) abort();
  mkdir(root.c_str(), 0777);
  mkdir((root + "/sub").c_str(), 0777);
  mkdir((root + "/.sticky").c_str(), 0777);
  writeFile(root + "/one.md", "Title: The First\nAuthor: Someone\n\n# The First\n\nWords.\n");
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
  const char *fixtures = argc > 1 ? argv[1] : "fixtures";
  sources();
  names();
  listings(fixtures);
  flatLibrary();
  if (fails) printf("articles: %d failed\n", fails);
  else printf("articles: ok\n");
  return fails ? 1 : 0;
}
