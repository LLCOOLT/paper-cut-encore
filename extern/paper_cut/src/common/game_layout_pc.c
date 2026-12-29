/* The text layout for the game's windows (port/include/port/postgame_extra.h portGameLayout): lines and pages of a text
 * before it is a message. Nothing of the game: cut out of port/src/aurora/battlex_aurora.c, unchanged. */
#include "port/postgame_extra.h"

#include <stdio.h>
#include <string.h>

/* A page's last line ends where the window's next-page star sits (its bottom right, the <k> wait's): that line
 * leaves the star its room, so no word runs under it (the bubble's other lines, and text with no pages, the
 * whole width). */
#define STAR_COLS 2
static int lineCols(int cols, int pageLines, int lines) {
    return pageLines > 0 && lines >= pageLines ? cols - STAR_COLS : cols;
}

/* A text (UTF-8, before portModsSetMessage makes it the game's) laid out as
 * the game's own messages are: the game's font never wraps, so lines of at
 * most cols columns (a Japanese letter is two; it breaks between letters),
 * and for speech (pageLines > 0) pages of that many lines, each ending in a
 * key wait (<k>, then <p> on a line of its own, as the game's texts have
 * it). The text's own <p> starts a page; its <k> before one, or at its end,
 * is kept; other tags are copied and take no room. One long line ran off
 * the bubble's edge, and a bare <p> without its <k> made no page. */
static void layoutInto(char* o, size_t size, const char* in, int cols, int pageLines) {
    size_t n = 0;
    int line = 0, lines = 1, wait = 0, prevCjk = 0;
    /* A Japanese text written with its words apart (the JP font's own forms: "Paper Cutの　せつめい") keeps them
       apart and breaks only between words, as the JP game's own messages do; one with none breaks between letters */
    const int spaced = strstr(in, "\xE3\x80\x80") != NULL;
    int sep = 0; /* the space before this word: 1 a space, 2 an ideographic one */
#define IDEO_SPACE(p) ((unsigned char)(p)[0] == 0xE3 && (unsigned char)(p)[1] == 0x80 && (unsigned char)(p)[2] == 0x80)
#define PUT(str) (n + strlen(str) + 1 < size ? (memcpy(o + n, str, strlen(str)), n += strlen(str)) : 0)
    /* a line or page break; right after a tag (a <wait 250>) one more: msgAnalize takes a line break right after a
       tag as the tag's own and skips it, so two lines ran into one, past the bubble's edge */
#define BREAK(str) ((n > 0 && o[n - 1] == '>' ? PUT("\n") : 0), PUT(str))
    while (*in != '\0') {
        const char* w = in;
        int width = 0;
        if (*in == ' ' || *in == '\n') {
            in++;
            sep = sep > 0 ? sep : 1;
            continue;
        }
        if (IDEO_SPACE(in)) {
            in += 3; /* an ideographic space: a word's end */
            sep = 2;
            continue;
        }
        if (spaced && *in != '<') {
            /* a word: up to a space, a line break or a tag; a Japanese letter two columns */
            while (*in != '\0' && *in != ' ' && *in != '\n' && *in != '<' && !IDEO_SPACE(in)) {
                if ((unsigned char)*in >= 0xE0) {
                    in++;
                    while ((unsigned char)*in >= 0x80 && (unsigned char)*in < 0xC0) {
                        in++;
                    }
                    width += 2;
                } else {
                    width += ((unsigned char)*in & 0xC0) != 0x80;
                    in++;
                }
            }
            if (width > lineCols(cols, pageLines, lines)) {
                /* a word longer than a line (a whole sentence between two ideographic spaces) ran off the
                   bubble's edge: its letters as an unspaced text's, broken between any two (its space kept) */
                const int gap = line > 0 ? sep : 0;
                if (gap > 0 && line + gap < lineCols(cols, pageLines, lines)) {
                    PUT(gap == 2 ? "\xE3\x80\x80" : " ");
                    line += gap;
                }
                sep = 0;
                in = w;
                width = 0;
            } else {
                const int gap = line > 0 ? sep : 0;
                if (line > 0 && line + gap + width > lineCols(cols, pageLines, lines)) {
                    if (pageLines > 0 && lines >= pageLines) {
                        BREAK("\n<k>\n<p>\n");
                        lines = 1;
                    } else {
                        BREAK("\n");
                        lines++;
                    }
                    line = 0;
                } else if (gap > 0) {
                    PUT(gap == 2 ? "\xE3\x80\x80" : " ");
                    line += gap;
                }
                if (n + (size_t)(in - w) + 1 < size) {
                    memcpy(o + n, w, (size_t)(in - w));
                    n += (size_t)(in - w);
                }
                line += width;
                sep = 0;
                continue;
            }
        }
        if (*in == '<') {
            const char* end = strchr(in, '>');
            const size_t len = end != NULL ? (size_t)(end - in) + 1 : strlen(in);
            if (len == 3 && in[1] == 'k') {
                wait = 1;
            } else if (len == 3 && in[1] == 'p') {
                BREAK("\n<k>\n<p>\n");
                wait = 0;
                line = 0;
                lines = 1;
            } else if (n + len + 1 < size) {
                memcpy(o + n, in, len);
                n += len;
            }
            in += len;
            continue;
        }
        if ((unsigned char)*in >= 0xE0) {
            /* a Japanese letter: a word of its own */
            int k;
            const int seq = (unsigned char)*in >= 0xF0 ? 4 : 3;
            for (k = 0; k < seq && *in != '\0'; k++) { /* (a sequence cut short at the end: not past the NUL) */
                in++;
            }
            while ((unsigned char)*in >= 0x80 && (unsigned char)*in < 0xC0) {
                in++;
            }
            width = 2;
        } else {
            int glued = 0;
            for (;;) {
                const char* start = in;
                int number = 1, digits = 0;
                while (*in != '\0' && *in != ' ' && *in != '\n' && *in != '<' && (unsigned char)*in < 0xE0) {
                    digits += *in >= '0' && *in <= '9';
                    number = number && ((*in >= '0' && *in <= '9') || *in == ',' || *in == '.' || *in == '/');
                    width += ((unsigned char)*in & 0xC0) != 0x80; /* (a letter, not its continuation) */
                    in++;
                }
                /* a number and the word after it on one line ("0 coins"): Jolene's "...send your savings home: 0"
                   ended a page and "coins." began the next (review r62_adfix16) */
                if (glued || in == start || !number || digits == 0 || in[0] != ' ' || (unsigned char)in[1] < 'A' ||
                    (unsigned char)in[1] >= 0xE0 || in[1] == '<') {
                    break;
                }
                glued = 1;
                in++;
                width++;
            }
        }
        {
            const int cjk = (unsigned char)*w >= 0xE0;
            const int gap = line > 0 && !cjk && !prevCjk;
            if (line > 0 && line + gap + width > lineCols(cols, pageLines, lines)) {
                if (pageLines > 0 && lines >= pageLines) {
                    BREAK("\n<k>\n<p>\n");
                    lines = 1;
                } else {
                    BREAK("\n");
                    lines++;
                }
                line = 0;
            } else if (gap) {
                PUT(" ");
                line++;
            }
            if (n + (size_t)(in - w) + 1 < size) {
                memcpy(o + n, w, (size_t)(in - w));
                n += (size_t)(in - w);
            }
            line += width;
            prevCjk = cjk;
        }
    }
    if (wait) {
        PUT("\n<k>");
    }
#undef BREAK
#undef PUT
#undef IDEO_SPACE
    o[n] = '\0';
}

/* --- pages at sentence ends --- */

/* A laid-out piece's size: its lines, its last line's columns, and whether it ran past one page */
typedef struct {
    int lines, lastCols, over;
} LaidSize;

static LaidSize laidSize(const char* in, size_t len, int cols, int pageLines) {
    static char piece[2048], laid[2560];
    LaidSize s = {1, 0, 0};
    const char* p;
    if (len >= sizeof(piece)) {
        len = sizeof(piece) - 1;
    }
    memcpy(piece, in, len);
    piece[len] = '\0';
    layoutInto(laid, sizeof(laid), piece, cols, pageLines);
    s.over = strstr(laid, "<p>") != NULL;
    for (p = laid; *p != '\0';) {
        if (*p == '\n') {
            s.lines++;
            s.lastCols = 0;
            while (*p == '\n') { /* (a tag's extra line break is no line) */
                p++;
            }
        } else if (*p == '<') {
            const char* end = strchr(p, '>');
            p = end != NULL ? end + 1 : p + strlen(p);
        } else {
            if ((unsigned char)*p >= 0xE0) {
                s.lastCols += 2;
            } else if (((unsigned char)*p & 0xC0) != 0x80) {
                s.lastCols++;
            }
            p++;
        }
    }
    return s;
}

/* p starts one of the list's three-byte UTF-8 letters */
static int isAny3(const char* p, const char* list) {
    for (; *list != '\0'; list += 3) {
        if (memcmp(p, list, 3) == 0) {
            return 1;
        }
    }
    return 0;
}

/* (UTF-8's 。 、 」 of the menus' Japanese, as bytes: patterns looked for in text that has them, which is drawn
 * whole in the bundled Noto font, never in the game's, which has none of them) font_chars: off */
#define JP_ENDS "\xE3\x80\x82\xEF\xBC\x81\xEF\xBC\x9F"     /* the JP full stop, ! and ? */
#define JP_CLOSERS "\xE3\x80\x8D\xE3\x80\x8F\xEF\xBC\x89" /* the JP closing quotes and bracket */
#define JP_COMMA "\xE3\x80\x81"
/* font_chars: on */

/* Whether a page may end after the letter ending at text[i] (tags may follow it up to next, the byte after the
 * candidate: a space or the next letter): 2 after a sentence's end (". ! ?", a ": " before a capital, the JP
 * full stop, ! and ?), 1 after a clause's (", ;" and the JP comma), 0 between two words; -1 nowhere. */
static int breakKind(const char* text, size_t i, size_t next, size_t len) {
    const unsigned char after = next < len ? (unsigned char)text[next] : 0;
    const size_t letterEnd = i;
    if (i == 0 || next >= len) {
        return -1;
    }
    /* back over closing quotes and brackets */
    while (i > 0 && (text[i - 1] == '"' || text[i - 1] == '\'' || text[i - 1] == ')')) {
        i--;
    }
    while (i >= 3 && isAny3(text + i - 3, JP_CLOSERS)) {
        i -= 3;
    }
    if (i >= 3 && isAny3(text + i - 3, JP_ENDS)) {
        return 2;
    }
    if (i >= 3 && memcmp(text + i - 3, JP_COMMA, 3) == 0) {
        return 1;
    }
    if (after != ' ' && after != '\n') {
        /* unspaced Japanese: between any two letters */
        return (unsigned char)text[letterEnd - 1] >= 0x80 && after >= 0xE0 ? 0 : -1;
    }
    if (i == 0) {
        return 0;
    }
    {
        size_t j = next, wordStart = i, k;
        unsigned char first;
        int digits = 0, number = 1;
        /* the next word's first letter */
        while (j < len && (text[j] == ' ' || text[j] == '\n')) {
            j++;
        }
        first = j < len ? (unsigned char)text[j] : 0;
        if (first == '"' || first == '\'' || first == '(') {
            first = j + 1 < len ? (unsigned char)text[j + 1] : 0;
        }
        while (wordStart > 0 && text[wordStart - 1] != ' ' && text[wordStart - 1] != '\n') {
            wordStart--;
        }
        switch (text[i - 1]) {
        case '!':
        case '?':
            return first >= 'a' && first <= 'z' ? 0 : 2;
        case '.': {
            /* not an initial ("Zess T."), a title ("Mr.") or a trail-off before a small letter ("Hmm... so") */
            static const char* const kTitles[] = {"Mr", "Mrs", "Ms", "Dr", "St", "Jr", "vs", "Prof", "Gen", "Lt"};
            const size_t word = i - 1 - wordStart;
            size_t t;
            if (first >= 'a' && first <= 'z') {
                return 0;
            }
            if (word == 1 && text[wordStart] >= 'A' && text[wordStart] <= 'Z') {
                return 0;
            }
            for (t = 0; t < sizeof(kTitles) / sizeof(kTitles[0]); t++) {
                if (strlen(kTitles[t]) == word && memcmp(text + wordStart, kTitles[t], word) == 0) {
                    return 0;
                }
            }
            return 2;
        }
        case ':':
            return first >= 'A' && first <= 'Z' ? 2 : 1;
        case ',':
        case ';':
            return 1;
        default:
            break;
        }
        /* a number and the word after it stay together ("0 coins"), as on a line */
        for (k = wordStart; k < letterEnd; k++) {
            digits += text[k] >= '0' && text[k] <= '9';
            number = number && ((text[k] >= '0' && text[k] <= '9') || text[k] == ',' || text[k] == '.' ||
                                text[k] == '/');
        }
        if (number && digits > 0 && first >= 'A' && first < 0x80) {
            return -1;
        }
    }
    return 0;
}

/* the byte after a page break's spaces */
static size_t skipSpaces(const char* text, size_t at, size_t len) {
    while (at < len && (text[at] == ' ' || text[at] == '\n')) {
        at++;
    }
    return at;
}

/* the candidates in text[0..len), outside tags: their offsets and kinds */
#define MAX_BREAKS 512
static int findBreaks(const char* text, size_t len, size_t* at, signed char* kind) {
    const int spaced = strstr(text, "\xE3\x80\x80") != NULL;
    int count = 0;
    size_t i = 0;
    while (i < len && count < MAX_BREAKS) {
        size_t j;
        int k;
        if (text[i] == '<') {
            const char* end = memchr(text + i, '>', len - i);
            i = end != NULL ? (size_t)(end - text) + 1 : len;
            continue;
        }
        i++;
        while (i < len && ((unsigned char)text[i] & 0xC0) == 0x80) {
            i++; /* (a letter's continuation bytes) */
        }
        /* a break after the tags that follow the letter ("Hi!<wait 250> Bye": the wait stays on its page) */
        j = i;
        while (j < len && text[j] == '<') {
            const char* end = memchr(text + j, '>', len - j);
            if (end == NULL) {
                break;
            }
            j = (size_t)(end - text) + 1;
        }
        if (j >= len || (j > i && text[j] != ' ' && text[j] != '\n')) {
            continue;
        }
        k = breakKind(text, i, j, len);
        if (k == 0 && spaced && j < len && (unsigned char)text[j] >= 0xE0 && memcmp(text + j, "\xE3\x80\x80", 3) != 0) {
            continue; /* (a Japanese text with its words apart: between words only, as its lines) */
        }
        if (k >= 0 && (count == 0 || at[count - 1] != j)) {
            at[count] = j;
            kind[count] = (signed char)k;
            count++;
        }
    }
    return count;
}

/* the break between two pages (one more line break after a tag: msgAnalize takes it as the tag's) */
static size_t putPageBreak(char* o, size_t n, size_t size) {
    const char* brk = n > 0 && o[n - 1] == '>' ? "\n\n<k>\n<p>\n" : "\n<k>\n<p>\n";
    if (n + strlen(brk) + 1 < size) {
        memcpy(o + n, brk, strlen(brk));
        n += strlen(brk);
    }
    return n;
}

static size_t putText(char* o, size_t n, size_t size, const char* text) {
    const size_t l = strlen(text);
    if (n + l + 1 < size) {
        memcpy(o + n, text, l);
        n += l;
    }
    o[n] = '\0';
    return n;
}

/* One text with no <p> or <k> of its own, as pages: each page ends where a sentence does (one that ends on
 * the page's line 2 or 3), else at a clause's or the last line's end; the rest of a sentence carried to the
 * next page is never a word or two (the page before gives it a line's end instead). The pages, laid out, to o. */
static void pagesInto(char* o, size_t size, const char* text, int cols, int pageLines) {
    static size_t at[MAX_BREAKS];
    static signed char kind[MAX_BREAKS];
    static char laid[3072], piece[3072];
    const size_t len = strlen(text);
    const int count = findBreaks(text, len, at, kind);
    const int minLines = pageLines >= 3 ? pageLines - 1 : 1;
    size_t pos = skipSpaces(text, 0, len), n = 0;
    o[0] = '\0';
    while (pos < len) {
        size_t end = len, plen;
        if (laidSize(text + pos, len - pos, cols, pageLines).over) {
            int best = -1, clause = -1, fit = -1, i;
            for (i = 0; i < count; i++) {
                LaidSize s;
                if (at[i] <= pos) {
                    continue;
                }
                s = laidSize(text + pos, at[i] - pos, cols, pageLines);
                if (s.over) {
                    break;
                }
                fit = i;
                if (kind[i] == 2 && s.lines >= minLines) {
                    best = i;
                } else if (kind[i] == 1 && s.lines >= minLines) {
                    clause = i;
                }
            }
            if (best < 0) {
                /* no sentence ends on the page: a clause's end, else the last word that fits; then the
                   sentence's rest on the next page at least ~12 columns, pulled down from this page */
                int b = clause >= 0 ? clause : fit;
                if (b >= 0) {
                    int sentEnd = b + 1;
                    while (sentEnd < count && kind[sentEnd] != 2) {
                        sentEnd++;
                    }
                    for (;;) {
                        const size_t from = skipSpaces(text, at[b], len);
                        const size_t to = sentEnd < count ? at[sentEnd] : len;
                        const LaidSize rest = laidSize(text + from, to - from, cols, pageLines);
                        if (rest.lines > 1 || rest.lastCols >= 12 || b == 0 || at[b - 1] <= pos ||
                            laidSize(text + pos, at[b - 1] - pos, cols, pageLines).lines < minLines) {
                            break;
                        }
                        b--;
                    }
                }
                best = b;
            }
            if (best >= 0) {
                end = at[best];
            }
            /* (else one word longer than a page: the plain layout pages it) */
        }
        plen = end - pos < sizeof(piece) ? end - pos : sizeof(piece) - 1;
        memcpy(piece, text + pos, plen);
        piece[plen] = '\0';
        layoutInto(laid, sizeof(laid), piece, cols, pageLines);
        if (n > 0) {
            n = putPageBreak(o, n, size);
        }
        n = putText(o, n, size, laid);
        pos = skipSpaces(text, end, len);
    }
}

/* the text laid out; speech (pageLines > 0) paged at sentence ends, each of the text's own <p> a page */
static const char* gameLayout(const char* in, int cols, int pageLines) {
    static char out[2][3072]; /* (a Japanese letter is three bytes) */
    static char chunk[3072], laid[3072];
    static int which;
    char* o = out[which ^= 1];
    const size_t size = sizeof(out[0]);
    size_t n = 0;
    int wait = 0;
    if (pageLines <= 0) {
        layoutInto(o, size, in, cols, pageLines);
        return o;
    }
    o[0] = '\0';
    for (;;) {
        /* one of the text's own pages, without its <k>s (one after the last <p>: a <k> at the end) */
        const char* p = strstr(in, "<p>");
        const size_t clen = p != NULL ? (size_t)(p - in) : strlen(in);
        size_t c = 0, i;
        wait = 0;
        for (i = 0; i < clen && c + 1 < sizeof(chunk); i++) {
            if (in[i] == '<' && i + 2 < clen && in[i + 1] == 'k' && in[i + 2] == '>') {
                wait = 1;
                i += 2;
                continue;
            }
            chunk[c++] = in[i];
        }
        chunk[c] = '\0';
        pagesInto(laid, sizeof(laid), chunk, cols, pageLines);
        if (n > 0) {
            n = putPageBreak(o, n, size);
        }
        n = putText(o, n, size, laid);
        if (p == NULL) {
            break;
        }
        in = p + 3;
    }
    if (wait) {
        n = putText(o, n, size, "\n<k>");
    }
    return o;
}

/* (port/include/port/postgame_extra.h: the post-game's speech, laid out alike) */
const char* portGameLayout(const char* in, int cols, int pageLines) {
    return gameLayout(in, cols, pageLines);
}
