/*
 * test_page_embed.c - the C string generated from web_page.html must be
 * byte-for-byte the same as the HTML file (no lost quotes or backslashes).
 */
#include <stdlib.h>
#include <string.h>
#include "test_runner.h"
#include "web_page.h"

static char *read_file(const char *path, size_t *len) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    char *buf = malloc((size_t)n + 1);
    size_t got = fread(buf, 1, (size_t)n, f);
    fclose(f);
    size_t w = 0;                                   /* drop CRs, like the generator */
    for (size_t r = 0; r < got; r++) if (buf[r] != '\r') buf[w++] = buf[r];
    buf[w] = '\0'; *len = w;
    return buf;
}

static const char *html_path;

TEST(test_embedded_page_matches_html) {
    size_t len = 0;
    char *html = read_file(html_path, &len);
    CHECK(html != NULL);
    if (!html) return;
    CHECK_EQ(sizeof(WEB_PAGE_HTML) - 1, len);
    CHECK(memcmp(WEB_PAGE_HTML, html, len) == 0);
    free(html);
}

int main(int argc, char **argv) {
    html_path = argc > 1 ? argv[1] : "net/web_page.html";
    RUN(test_embedded_page_matches_html);
    return test_summary();
}
