#include "community_hub.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HASH "0123456789abcdef0123456789ABCDEF0123456789abcdef0123456789abcdef"
static KdcHubCatalog catalog;

static bool Parse(const char *courses)
{
    static char text[1 << 16];
    snprintf(text, sizeof(text), "{\"version\":1,\"name\":\"List\",\"courses\":[%s]}", courses);
    return KdcHubParse(text, strlen(text), &catalog);
}

static bool Takes(const char *id, const char *file, const char *hash)
{
    char entry[1024];
    snprintf(entry, sizeof(entry), "{\"id\":\"%s\",\"title\":\"T\",\"file\":\"%s\",\"sha256\":\"%s\"}", id, file, hash);
    assert(Parse(entry) && catalog.count + catalog.refused == 1);
    return catalog.count == 1;
}

int main(int argc, char **argv)
{
    assert(KdcHubUrlAllowed("https://example.com/a.json") && KdcHubUrlAllowed("http://127.0.0.1:80/a") && KdcHubUrlAllowed("http://localhost/a"));
    static const char *const bad_urls[] = {"", "http://example.com/a", "file:///etc/passwd", "https://", "https:///x", "ftp://example.com/x",
        "http://localhost.example.com/", "http://127.0.0.1.example.com/", "http://127.0.0.1@example.com/", "https://user@example.com/a",
        "https://example.com/a b", "https://example.com/{a,b}", "https://example.com/[1-9]", "https://example.com/\n", "-o/tmp/x https://e.com"};
    for (unsigned i = 0; i < sizeof(bad_urls) / sizeof(*bad_urls); ++i) assert(!KdcHubUrlAllowed(bad_urls[i]));

    char url[KDC_HUB_URL];
    assert(KdcHubJoin("https://e.com/list/a.json?v=1/2", "c/x.kdccourse", url, sizeof(url)) && !strcmp(url, "https://e.com/list/c/x.kdccourse"));
    assert(KdcHubJoin("https://e.com", "x", url, sizeof(url)) && !strcmp(url, "https://e.com/x"));
    static const char *const bad_paths[] = {"", "/etc/passwd", "../x", "a/../x", "a/..", "a//b", "a/", ".x", "a/.x", "a\\\\b", "C:x", "http://e/x", "a?b", "a%2e", "a b"};
    for (unsigned i = 0; i < sizeof(bad_paths) / sizeof(*bad_paths); ++i) {
        assert(!KdcHubPathAllowed(bad_paths[i]) && !Takes("good", bad_paths[i], HASH));
    }
    static const char *const bad_ids[] = {"", "..", "a/b", "A", "-o", "a.b", "a b", "con", "com1", "abcdefghijklmnopqrstuvwxyz"};
    for (unsigned i = 0; i < sizeof(bad_ids) / sizeof(*bad_ids); ++i) assert(!Takes(bad_ids[i], "a", HASH));
    assert(Takes("two-enemies", "a/b.kdccourse", HASH) && catalog.course[0].sha256[0] == 0x01 && catalog.course[0].sha256[31] == 0xef);
    assert(!Takes("a", "a", "12") && !Takes("a", "a", HASH "00") && !Takes("a", "a", "g123456789abcdef0123456789ABCDEF0123456789abcdef0123456789abcdef"));
    assert(!strcmp(catalog.name, "List"));

    /* A name twice; a proof without its hash; what is not an object. */
    #define ENTRY(id, more) "{\"id\":\"" id "\",\"title\":\"T\",\"file\":\"f\",\"sha256\":\"" HASH "\"" more "}"
    assert(Parse(ENTRY("a", "") "," ENTRY("a", "") "," ENTRY("b", ",\"proof\":\"p\"") ",3,null,[]," ENTRY("c", ",\"shots\":-4"))
           && catalog.count == 1 && catalog.refused == 6);
    assert(Parse(ENTRY("a", ",\"proof\":\"p\",\"proof_sha256\":\"" HASH "\",\"preview\":\"KDC1-nonsense\",\"shots\":5,\"author\":\"\\u0007x\""))
           && catalog.count == 1 && catalog.course[0].shots == 5 && !catalog.course[0].wide && !strcmp(catalog.course[0].author, "?x"));
    if (argc > 1) {
        char entry[4096];
        snprintf(entry, sizeof(entry), ENTRY("a", ",\"preview\":\"%s\""), argv[1]);
        assert(Parse(entry) && catalog.count == 1 && catalog.course[0].wide && catalog.course[0].high);
        int tees = 0, foes = 0;
        for (int y = 0; y < KDC_HUB_PREVIEW; ++y)
            for (int x = 0; x < KDC_HUB_PREVIEW; ++x) {
                tees += (catalog.course[0].cell[y][x] & KDC_HUB_TEE) != 0;
                foes += (catalog.course[0].cell[y][x] & KDC_HUB_FOE) != 0;
            }
        assert(tees == 1 && foes == 2);
    }

    static const char *const not_lists[] = {"", "{}", "[]", "null", "{\"version\":2,\"courses\":[]}", "{\"version\":1,\"courses\":{}}", "{\"version\":1,\"courses\":["};
    for (unsigned i = 0; i < sizeof(not_lists) / sizeof(*not_lists); ++i) assert(!KdcHubParse(not_lists[i], strlen(not_lists[i]), &catalog));
    /* Cut and damaged ones do nothing worse than fail. */
    assert(Parse(ENTRY("a", ",\"par\":7") "," ENTRY("b", ",\"par\":7,\"shots\":5") "," ENTRY("c", ",\"par\":-1"))
           && catalog.count == 2 && catalog.refused == 1 && catalog.course[0].shots == 7 && catalog.course[1].shots == 5);
    const char *whole = "{\"version\":1,\"courses\":[" ENTRY("a", ",\"shots\":5") "," ENTRY("b", "") "]}";
    char copy[1024];
    const size_t length = strlen(whole);
    srand(7);
    for (size_t i = 0; i < length; ++i) (void)KdcHubParse(whole, i, &catalog);
    for (int i = 0; i < 20000; ++i) {
        memcpy(copy, whole, length);
        for (int n = rand() % 4; n >= 0; --n) copy[(size_t)rand() % length] = (char)rand();
        if (KdcHubParse(copy, length, &catalog))
            for (int c = 0; c < catalog.count; ++c) assert(KdcHubPathAllowed(catalog.course[c].file) && !strchr(catalog.course[c].id, '/'));
    }
    assert(Parse("") && !catalog.count);

    KdcHubConfig config;
    KdcHubConfigParse("", &config);
    assert(!config.on && !config.url[0]);
    KdcHubConfigParse("# x\r\nEnableCommunityHub = 1\r\nCatalogUrl = https://e.com/a.json\r\n", &config);
    assert(config.on && !strcmp(config.url, "https://e.com/a.json"));
    KdcHubConfigParse("EnableCommunityHub = yes\nCatalogUrl = file:///x", &config);
    assert(!config.on && !config.url[0]);
    puts("ok");
    return 0;
}
