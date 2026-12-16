/*
 * DOS text-mode adaptation of fake-bsod-w95/fake-bsod/fake_bsod.c.
 * This only changes the display; it does not crash or alter the machine.
 *
 * None of the on-screen text is built in: it comes from the command line or from a file.
 */
#include <conio.h>
#include <dos.h>
#include <stdio.h>
#include <string.h>

enum { SCREEN_COLS = 80, SCREEN_ROWS = 25, BLUE = 0x1f, TITLE = 0x71 };

/* BIOS tick counter at 0040:006C: about 18.2 ticks per second, reset to 0 at midnight. */
#define TICKS_PER_DAY 0x1800B0UL

/* The text to show. A title or prompt that was not given stays empty and is not drawn. */
enum { MAX_LINES = SCREEN_ROWS - 5, TAIL_MAX = 127 };
static char title[SCREEN_COLS + 1];
static char prompt[SCREEN_COLS + 1];
static char body[MAX_LINES][SCREEN_COLS + 1];
static int line_count;
static int under_windows;

static const char usage[] =
    "Shows a fake crash screen with your text.\n"
    "\n"
    "FAKEBSOD [/T:title] [/P:prompt] [\"line\"]... [@file]\n"
    "\n"
    "  /T:  title block          /P:  prompt, followed by a blinking cursor\n"
    "  /L:  a line of text       (an argument without a prefix is a line too)\n"
    "  /W:  line shown only under Windows     /D:  line shown only in plain DOS\n"
    "  @file  read one item per line from a file, without quotes\n";

/* One command-line argument or one line of a file. Returns 0 if there are too many lines. */
static int add_item(const char *item)
{
    char *target;
    int windows_only = 0, dos_only = 0;

    if (item[0] == '/' && item[1] && item[2] == ':') {
        switch (item[1] | 0x20) { /* lower case */
        case 't': strncpy(title, item + 3, SCREEN_COLS); return 1;
        case 'p': strncpy(prompt, item + 3, SCREEN_COLS); return 1;
        case 'l': item += 3; break;
        case 'w': item += 3; windows_only = 1; break;
        case 'd': item += 3; dos_only = 1; break;
        }
    }
    if ((windows_only && !under_windows) || (dos_only && under_windows)) return 1;
    if (line_count == MAX_LINES) {
        fprintf(stderr, "FAKEBSOD: more than %d lines of text\n", MAX_LINES);
        return 0;
    }
    target = body[line_count++];
    strncpy(target, item, SCREEN_COLS); /* longer lines are cut off at the screen edge */
    return 1;
}

static int add_file(const char *name)
{
    char line[160];
    int ok = 1;
    FILE *file = fopen(name, "r");

    if (!file) {
        fprintf(stderr, "FAKEBSOD: cannot open %s\n", name);
        return 0;
    }
    while (ok && fgets(line, sizeof line, file)) {
        size_t n = strlen(line);
        int whole = n && line[n - 1] == '\n';
        while (n && (line[n - 1] == '\n' || line[n - 1] == '\r' || line[n - 1] == 0x1a)) line[--n] = 0;
        ok = add_item(line);
        if (!whole && !feof(file)) { /* skip the rest of an over-long line */
            int ch;
            while ((ch = fgetc(file)) != EOF && ch != '\n') {}
        }
    }
    fclose(file);
    return ok;
}

/* Split the command tail in the PSP (length at 80h, text from 81h) into arguments. Double
 * quotes group words; argv is not used because the start-up code's quoting rules are its own. */
static int read_arguments(void)
{
    union REGS in_regs, out_regs;
    volatile unsigned char __far *psp;
    char arg[TAIL_MAX + 1];
    int length, i, n = 0, quoted = 0, have = 0;

    in_regs.x.ax = 0x6200;
    int86(0x21, &in_regs, &out_regs);
    psp = (volatile unsigned char __far *) MK_FP(out_regs.x.bx, 0);
    length = psp[0x80];
    if (length > TAIL_MAX - 1) length = TAIL_MAX - 1;

    for (i = 0; i <= length; ++i) {
        char ch = i < length ? (char) psp[0x81 + i] : '\r';
        int space = ch == ' ' || ch == '\t' || ch == '\0';
        if (ch == '"') {
            quoted = !quoted;
            have = 1;
        } else if (ch == '\r' || (space && !quoted)) {
            if (have) {
                arg[n] = 0;
                if (!(arg[0] == '@' ? add_file(arg + 1) : add_item(arg))) return 0;
            }
            n = 0;
            have = 0;
            if (ch == '\r') break;
        } else {
            arg[n++] = space ? ' ' : ch;
            have = 1;
        }
    }
    return 1;
}

/* Text page saved before drawing and put back afterwards (80x25 text modes only). */
static unsigned short saved_screen[SCREEN_COLS * SCREEN_ROWS];

static void set_video_mode(unsigned char mode)
{
    union REGS in_regs, out_regs;
    in_regs.x.ax = mode;
    int86(0x10, &in_regs, &out_regs);
}

static void write_cell(int x, int y, char ch, unsigned char attr)
{
    volatile unsigned short __far *video;
    video = (volatile unsigned short __far *) MK_FP(0xb800, 0);
    video[y * SCREEN_COLS + x] = (unsigned short) (unsigned char) ch |
                                  ((unsigned short) attr << 8);
}

static void write_text(int x, int y, const char *text, unsigned char attr)
{
    while (*text && x < SCREEN_COLS) {
        write_cell(x++, y, *text++, attr);
    }
}

static int text_length(const char *text)
{
    int length = 0;
    while (text[length]) ++length;
    return length;
}

static void fill_screen(void)
{
    int x, y;
    for (y = 0; y < SCREEN_ROWS; ++y)
        for (x = 0; x < SCREEN_COLS; ++x)
            write_cell(x, y, ' ', BLUE);
}

/* Read the tick counter from BIOS data instead of with INT 1Ah function 00h: that call
 * clears the BIOS midnight flag, so DOS would miss a date change while this screen is up. */
static unsigned long bios_ticks(void)
{
    volatile unsigned long __far *ticks;
    unsigned long a, b;
    ticks = (volatile unsigned long __far *) MK_FP(0x40, 0x6c);
    do { /* the timer interrupt can update it between the two 16-bit halves */
        a = *ticks;
        b = *ticks;
    } while (a != b);
    return a;
}

static unsigned long ticks_since(unsigned long then, unsigned long now)
{
    return now >= then ? now - then : now + TICKS_PER_DAY - then; /* across midnight */
}

/* Under Windows, give the rest of the time slice back while waiting for a key, instead of
 * keeping the DOS session busy (INT 2Fh AX=1680h, "release current VM time slice"). */
static void release_time_slice(void)
{
    union REGS in_regs, out_regs;
    in_regs.x.ax = 0x1680;
    int86(0x2f, &in_regs, &out_regs);
}

/* Enhanced-mode Windows (Windows 3.x 386 mode, Windows 95) running us in a DOS box? */
static int running_under_windows(void)
{
    union REGS in_regs, out_regs;
    in_regs.x.ax = 0x1600;
    int86(0x2f, &in_regs, &out_regs);
    return out_regs.h.al != 0x00 && out_regs.h.al != 0x80;
}

static unsigned char bios_byte(unsigned offset)
{
    return *(volatile unsigned char __far *) MK_FP(0x40, offset);
}

static unsigned short bios_word(unsigned offset)
{
    return *(volatile unsigned short __far *) MK_FP(0x40, offset);
}

/* Save the visible text page if it is a plain 80x25 colour or mono text mode. Returns the
 * page's address, or a null pointer if there is nothing we can restore. */
static volatile unsigned short __far *save_text_page(unsigned char mode)
{
    volatile unsigned short __far *page;
    unsigned rows = bios_byte(0x84) ? bios_byte(0x84) + 1u : 25u; /* 0 before EGA */
    unsigned i;
    if (mode != 2 && mode != 3 && mode != 7) return 0;
    if (bios_word(0x4a) != SCREEN_COLS || rows != SCREEN_ROWS) return 0;
    page = (volatile unsigned short __far *) MK_FP(mode == 7 ? 0xb000 : 0xb800, bios_word(0x4e));
    for (i = 0; i < SCREEN_COLS * SCREEN_ROWS; ++i) saved_screen[i] = page[i];
    return page;
}

static int centred(int width)
{
    int x = (SCREEN_COLS - width) / 2;
    return x < 0 ? 0 : x;
}

static void draw_fake_bsod(int *cursor_x, int *prompt_y)
{
    int i;
    int top;
    int prompt_x;

    top = (SCREEN_ROWS - (line_count + 5)) / 2;
    if (top < 0) top = 0;

    fill_screen();

    if (title[0]) {
        int x = centred(text_length(title) + 2);
        write_text(x, top, " ", TITLE);
        write_text(x + 1, top, title, TITLE);
        write_text(x + 1 + text_length(title), top, " ", TITLE);
    }

    for (i = 0; i < line_count; ++i)
        write_text(2, top + 2 + i, body[i], BLUE);

    *prompt_y = top + line_count + 4;
    *cursor_x = -1; /* no prompt, no cursor */
    if (prompt[0]) {
        prompt_x = centred(text_length(prompt) + 2);
        write_text(prompt_x, *prompt_y, prompt, BLUE);
        *cursor_x = prompt_x + text_length(prompt) + 1;
        if (*cursor_x > SCREEN_COLS - 1) *cursor_x = SCREEN_COLS - 1;
        write_cell(*cursor_x, *prompt_y, '_', BLUE);
    }
}

int main(void)
{
    union REGS in_regs, out_regs;
    unsigned char old_mode;
    unsigned char old_page;
    unsigned char cursor_start;
    unsigned char cursor_end;
    unsigned short old_cursor_pos;
    unsigned long last_blink;
    int cursor_x, prompt_y, cursor_on = 1;
    int key;
    unsigned i;
    volatile unsigned short __far *old_page_mem;

    under_windows = running_under_windows();
    if (!read_arguments()) return 1;
    if (!title[0] && !prompt[0] && !line_count) {
        fputs(usage, stdout);
        return 2;
    }

    in_regs.x.ax = 0x0f00;
    int86(0x10, &in_regs, &out_regs);
    old_mode = out_regs.h.al;
    old_page = out_regs.h.bh;

    in_regs.x.ax = 0x0300;
    in_regs.h.bh = old_page;
    int86(0x10, &in_regs, &out_regs);
    cursor_start = out_regs.h.ch;
    cursor_end = out_regs.h.cl;
    old_cursor_pos = out_regs.x.dx;
    old_page_mem = save_text_page(old_mode);

    set_video_mode(3);
    in_regs.x.ax = 0x0100;
    in_regs.x.cx = 0x2000;
    int86(0x10, &in_regs, &out_regs);

    draw_fake_bsod(&cursor_x, &prompt_y);
    last_blink = bios_ticks();

    while (!kbhit()) {
        unsigned long now = bios_ticks();
        if (cursor_x >= 0 && ticks_since(last_blink, now) >= 9UL) {
            cursor_on = !cursor_on;
            write_cell(cursor_x, prompt_y, cursor_on ? '_' : ' ', BLUE);
            last_blink = now;
        }
        if (under_windows) release_time_slice();
    }

    key = getch();
    if (key == 0) (void) getch(); /* consume the scan code for an extended key */

    set_video_mode(old_mode);
    if (old_page_mem) {
        in_regs.x.ax = 0x0500 | old_page; /* the mode switch selected page 0 */
        int86(0x10, &in_regs, &out_regs);
        for (i = 0; i < SCREEN_COLS * SCREEN_ROWS; ++i) old_page_mem[i] = saved_screen[i];
    }
    in_regs.x.ax = 0x0100;
    in_regs.x.cx = ((unsigned short) cursor_start << 8) | cursor_end;
    int86(0x10, &in_regs, &out_regs);
    in_regs.x.ax = 0x0200;
    in_regs.h.bh = old_page;
    in_regs.x.dx = old_cursor_pos;
    int86(0x10, &in_regs, &out_regs);
    return 0;
}
