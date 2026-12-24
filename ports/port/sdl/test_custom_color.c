/*
 * test_custom_color.c  Hostile input for the players' own colours: damaged and made-up PNGs, file names, things that
 * aren't files, and another player's bytes. MAINTAINING.md's "Colours" has its build, with ASan and UBSan (Linux)
 */
#define _GNU_SOURCE
#include "custom_color.c"
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

#define CHECK(x) do { if (!(x)) { printf("line %d: %s\n", __LINE__, #x); abort(); } } while (0)
enum { TIMES = 4000000 };

/* the game's side, not there */
uint32_t host_ram_size;
void (*nl_palette_show)(uint16_t* lines);
void host_log(const char* f, ...) { (void)f; }
const char* host_save_path(const char* name) { return name; }
const char* config_get(const char* key) { (void)key; return NULL; }
void config_set(const char* key, const char* v) { (void)key; (void)v; }
const HOST_PROGRAM* naomi_program(void) { return NULL; }
int net_play(void) { return 1; }
int net_over(void) { return 0; }
int net_mine(int pl) { return pl == 0; }
int net_share(int slot, const void* piece, int size) { (void)slot; (void)piece; (void)size; return 1; }
int net_share_first(void) { return 0; }
int net_shared(int slot, void* piece) { (void)slot; (void)piece; return 0; }

static uint64_t seed = 88172645463325252ULL;

static uint32_t rnd(uint32_t n) {
    seed ^= seed << 13, seed ^= seed >> 7, seed ^= seed << 17;
    return (uint32_t)(seed >> 16) % n;
}

static uint32_t sum(const uint8_t* p, size_t n) {
    uint32_t c = 0xFFFFFFFFu;
    int k;
    while (n-- > 0) {
        c ^= *p++;
        for (k = 0; k < 8; k++) {
            c = c & 1 ? 0xEDB88320u ^ c >> 1 : c >> 1;
        }
    }
    return ~c;
}

static void put(uint8_t* p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24), p[1] = (uint8_t)(v >> 16), p[2] = (uint8_t)(v >> 8), p[3] = (uint8_t)v;
}

/* PNGs of a few chunks, most with good checksums, some with a size that lies, bytes changed or the end cut off. Each
   is read from a block of its exact size, so that a byte read past it is caught */
static void pngs(void) {
    static const char* const types[] = { "PLTE", "IHDR", "IDAT", "tEXt", "iCCP", "IEND", "tRNS" };
    static const uint32_t lies[] = { 0xFFFFFFFF, 0x7FFFFFFF, 0x80000000, 0xFFFFFFF4, 0xFFFFFFF3, 0xFFFFFFF8 };
    uint32_t* out = malloc(COLOR_FILE_MOST * sizeof *out);
    int i, taken = 0;
    CHECK(out != NULL);
    for (i = 0; i < TIMES; i++) {
        uint8_t b[4096], *own;
        size_t n = 8, size;
        const char* why = NULL;
        uint32_t k, chunks = rnd(5) + 1;
        int got;
        memcpy(b, "\x89PNG\r\n\x1a\n", 8);
        while (chunks-- > 0) {
            int head = n == 8 && rnd(20) != 0;
            uint32_t len = head ? 13 : rnd(3) ? rnd(257) * 3 : rnd(800);
            uint8_t* p = b + n;
            if (n + 12 + len > sizeof b) {
                break;
            }
            put(p, len);
            memcpy(p + 4, head ? "IHDR" : types[rnd(7)], 4);
            for (k = 0; k < len; k++) {
                p[8 + k] = (uint8_t)rnd(256);
            }
            if (head) {
                put(p + 8, rnd(30) ? rnd(16384) + 1 : rnd(0xFFFFFFFF));
                put(p + 12, rnd(30) ? rnd(16384) + 1 : rnd(0xFFFFFFFF));
                p[17] = rnd(20) ? 3 : p[17];
            }
            put(p + 8 + len, rnd(12) ? sum(p + 4, len + 4) : rnd(0xFFFFFFFF));
            if (rnd(40) == 0) {
                put(p, rnd(2) ? lies[rnd(6)] : rnd(5000));
            }
            n += 12 + len;
        }
        for (k = rnd(8) == 0 ? rnd(6) : 0; k > 0; k--) {
            b[rnd((uint32_t)n)] = (uint8_t)rnd(256);
        }
        size = rnd(5) ? n : rnd((uint32_t)n + 1);
        own = malloc(size > 0 ? size : 1);
        CHECK(own != NULL);
        memcpy(own, b, size);
        got = color_png(own, size, out, &why);
        CHECK(got >= 0 && got <= COLOR_FILE_MOST && why != NULL);
        taken += got > 0;
        free(own);
    }
    free(out);
    CHECK(taken > 0);
    printf("PNGs: %d, %d with a list\n", TIMES, taken);
}

/* another player's bytes: refused, or a fighter's colours with none clear but the first */
static void pieces(void) {
    int i, taken = 0;
    for (i = 0; i < TIMES; i++) {
        COLORS c, again;
        int n = rnd(2) ? (int)rnd(SHARE_MOST + 1) : 3 + 30 * (int)rnd(7), r, k;
        uint8_t* p = malloc(n > 0 ? (size_t)n : 1), back[SHARE_MOST];
        CHECK(p != NULL);
        for (k = 0; k < n; k++) {
            p[k] = (uint8_t)rnd(256);
        }
        if (n > 2 && rnd(8)) {
            p[0] %= 50, p[1] %= 9;
            p[2] = rnd(8) ? (uint8_t)((1 << (n - 3) / 30) - 1) : p[2];
        }
        if (n > 40 && rnd(10) == 0) {
            memset(p + 3, 7, 30);       /* a row of one colour */
        }
        if (unpack(&c, p, n)) {
            taken++;
            CHECK(c.who >= 0 && c.who < FIGHTERS && c.color >= 0 && c.color < SETS && c.rows >> ROWS == 0);
            for (r = 0; r < ROWS; r++) {
                for (k = 0; k < ROW && c.rows >> r & 1; k++) {
                    CHECK(k == 0 ? c.own[r][k] == 0 : c.own[r][k] & 0x8000);
                }
            }
            k = pack(&c, back);
            CHECK(k <= PIECE_MOST && unpack(&again, back, k) && again.rows == c.rows && again.who == c.who);
        } else {
            CHECK(c.who == -1 && c.rows == 0);
        }
        free(p);
    }
    CHECK(taken > 0);
    printf("another player's: %d, %d taken\n", TIMES, taken);
}

static void names_test(void) {
    static const char* const parts[] = { "iori", "ryu", "evil", "-hp", "-", ".png", ".PNG", "chun", "li", " ", "ppp" };
    static const struct { const char* file; int who, button; } known[] = {
        { "iori-hp.png", 17, 2 }, { "Iori HP.PNG", 17, 2 }, { "orochi iori-lp.png", 31, 0 }, { "evil ryu.png", 15, -1 },
        { "ryu blue-ppp.png", 0, 6 }, { "M. Bison-hk.png", 10, 5 }, { "chun-li.png", 2, -1 },
    };
    static const char* const none[] = { "kingdom.png", "iori.jpg", ".png", "hp.png", "iori\n.png", "iori\x1b[2J.png" };
    int i, who, button, taken = 0;
    for (i = 0; i < (int)(sizeof known / sizeof known[0]); i++) {
        CHECK(color_file_name(known[i].file, names, buttons, &who, &button));
        CHECK(who == known[i].who && button == known[i].button);
    }
    for (i = 0; i < (int)(sizeof none / sizeof none[0]); i++) {
        CHECK(!color_file_name(none[i], names, buttons, &who, &button));
    }
    for (i = 0; i < TIMES; i++) {
        char f[300] = "", *own;
        uint32_t k, n;
        for (k = rnd(6); k > 0; k--) {
            strcat(f, parts[rnd(11)]);
        }
        n = (uint32_t)strlen(f);
        for (k = rnd(8) ? rnd(4) : rnd(240); k > 0; k--) {
            f[n++] = (char)(rnd(255) + 1);
        }
        f[n] = 0;
        strcat(f, rnd(2) ? ".png" : "");
        own = strdup(f);
        CHECK(own != NULL);
        taken += color_file_name(own, names, buttons, &who, &button);
        free(own);
    }
    printf("names: %d, %d taken\n", TIMES, taken);
}

/* a pipe, a device, a folder and a link to nothing, named as files: refused, and none waited for */
static void not_files(void) {
    static const int who[] = { 17, 0, 29, 1 };
    char dir[] = "/tmp/colorsXXXXXX";
    COLORS c;
    int i;
    CHECK(mkdtemp(dir) != NULL && chdir(dir) == 0 && mkdir("palettes", 0777) == 0);
    CHECK(mkfifo("palettes/iori.png", 0666) == 0 && symlink("/dev/zero", "palettes/ryu.png") == 0);
    CHECK(mkdir("palettes/king.png", 0777) == 0 && symlink("/nowhere", "palettes/ken.png") == 0);
    alarm(10);
    for (i = 0; i < 4; i++) {
        read_file(&c, who[i], 0);
        CHECK(c.rows == 0);
    }
    alarm(0);
    printf("not files: refused\n");
}

int main(void) {
    names_test();
    not_files();
    pngs();
    pieces();
    printf("ok\n");
    return 0;
}
