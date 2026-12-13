// Exercise the same library, emulator, audio and renderer used in the target process.
#include "library.h"
#include <assert.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static uint8_t title[HEIGHT][WIDTH], board[HEIGHT][WIDTH];
static int audio;

static void settle(int frames) {
    for (int i=0; i<frames; i++) assert(library_tick(0, false, audio));
}
int main(int argc, char **argv) {
    assert(argc == 3 && library_open(argv[1]));
    audio = open(argv[2], O_WRONLY|O_CREAT|O_TRUNC, 0600);
    assert(audio >= 0);
    for (int game = 0; game < 2; game++) {
        if (game) { library_tick(RIGHT, false, -1); library_tick(0, false, -1); }
        assert(library_tick(A, false, audio));
        settle(180);
        memcpy(title, screen, sizeof(title));
        int dark = 0;
        for (int y=0; y<HEIGHT; y++) for (int x=0; x<WIDTH; x++) dark += screen[y][x] != 0;
        assert(dark > 100 && dark < WIDTH*HEIGHT);
        library_tick(START, false, audio);
        settle(15);
        memcpy(board, screen, sizeof(board));
        assert(memcmp(title, board, sizeof(title)));
        library_tick(RIGHT, false, audio);
        settle(10);
        assert(memcmp(screen, board, sizeof(board)));
        assert(!library_tick(0, true, audio));
        printf("Game %d: menu launch, title (%d nonwhite pixels), start, move, menu return OK\n", game+1,dark);
    }
    close(audio);
    library_close();
    return 0;
}
