#include "emulator.h"
#include "scores.h"
#include "retro_player.h"
#include <strings.h>
static bool retro_running;
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "vendor/minigb_apu/minigb_apu.h"
uint8_t audio_read(uint16_t addr);
void audio_write(uint16_t addr, uint8_t value);
#define ENABLE_SOUND 1
#include "vendor/peanut_gb.h"

uint8_t screen[HEIGHT][WIDTH];
static struct gb_s gb;
static struct minigb_apu_ctx apu;
static uint8_t *rom, *sram;
static size_t rom_size, ram_size;
static char save_path[PATH_MAX];
static bool dirty;
static jmp_buf bad_frame;

uint8_t audio_read(uint16_t addr) { return minigb_apu_audio_read(&apu, addr); }
void audio_write(uint16_t addr, uint8_t value) { minigb_apu_audio_write(&apu, addr, value); }

static uint8_t read_rom(struct gb_s *g, uint_fast32_t addr) {
    (void)g;
    return addr < rom_size ? rom[addr] : 0xff;
}
static uint8_t read_ram(struct gb_s *g, uint_fast32_t addr) {
    (void)g;
    return addr < ram_size ? sram[addr] : 0xff;
}
static void write_ram(struct gb_s *g, uint_fast32_t addr, uint8_t value) {
    (void)g;
    if (addr < ram_size && sram[addr] != value) {
        sram[addr] = value;
        dirty = true;
    }
}
static void error_at(struct gb_s *g, enum gb_error_e error, uint16_t addr) {
    (void)g;
    fprintf(stderr, "Game Boy error %d at %04x\n", error, addr);
    longjmp(bad_frame, 1);
}
static void draw_line(struct gb_s *g, const uint8_t pixels[WIDTH], uint_fast8_t row) {
    (void)g;
    if (row >= HEIGHT) return;
    for (unsigned x = 0; x < WIDTH; x++) screen[row][x] = pixels[x] & 3;
}

void game_close(void) {
    if(retro_running){retro_close();retro_running=false;}
    if (dirty && ram_size) {
        char temp[PATH_MAX + 16];
        snprintf(temp, sizeof(temp), "%s.XXXXXX", save_path);
        int fd = mkstemp(temp);
        if (fd >= 0) {
            bool saved = write(fd, sram, ram_size) == (ssize_t)ram_size && fsync(fd) == 0;
            if (close(fd) != 0 || !saved || rename(temp, save_path) != 0) {
                perror("save");
                unlink(temp);
            }
        }
    }
    free(rom);
    free(sram);
    rom = sram = NULL;
    ram_size = rom_size = 0;
    dirty = false;
}

bool game_open(const char *path) {
    game_close();
    scores_open(path);
    enum platform_id id = platform_for(path);
    if (id == PLATFORM_COUNT) return false;
    if (id != GB) return retro_running = retro_open(id, path);
    struct stat st;
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    if (fstat(fileno(f), &st) || !S_ISREG(st.st_mode) || st.st_size < 32768 || st.st_size > (8 << 20)) {
        fclose(f);
        return false;
    }
    rom_size = st.st_size;
    rom = malloc(rom_size);
    bool loaded = rom && fread(rom, 1, rom_size, f) == rom_size;
    fclose(f);
    if (!loaded || rom[0x143] == 0xc0 || rom[0x148] > 8 || rom[0x149] > 5 ||
        rom_size != (size_t)32768 << rom[0x148]) goto failed;
    memset(&gb, 0, sizeof(gb));
    memset(screen, 0, sizeof(screen));
    memset(&apu, 0, sizeof(apu));
    minigb_apu_audio_init(&apu);
    if (setjmp(bad_frame) || gb_init(&gb, read_rom, read_ram, write_ram, error_at, NULL) != GB_INIT_NO_ERROR)
        goto failed;
    if (gb_get_save_size_s(&gb, &ram_size) < 0 || ram_size > (128 << 10)) goto failed;
    if (ram_size) {
        if (snprintf(save_path, sizeof(save_path), "%s.sav", path) >= (int)sizeof(save_path)) goto failed;
        sram = malloc(ram_size);
        if (!sram) goto failed;
        memset(sram, 0xff, ram_size);
        FILE *save = fopen(save_path, "rb");
        if (save) {
            size_t count = fread(sram, 1, ram_size, save);
            if (count != ram_size) memset(sram, 0xff, ram_size);
            fclose(save);
        }
    }
    gb_init_lcd(&gb, draw_line);
    return true;
failed:
    game_close();
    return false;
}

bool game_frame(uint16_t pressed, int pcm_fd) {
    if (setjmp(bad_frame)) return false;
    if(retro_running){retro_frame(pressed,pcm_fd);return true;}
    gb.direct.joypad = ~pressed;
    gb_run_frame(&gb);
    if(gb.hram_io[IO_LCDC]&0x80) scores_gb(gb.wram,gb.vram,sram,ram_size);
    audio_sample_t samples[AUDIO_SAMPLES_TOTAL];
    minigb_apu_audio_callback(&apu, samples);
    if (pcm_fd >= 0) {
        ssize_t written = write(pcm_fd, samples, sizeof(samples));
        (void)written; // Nonblocking audio drops a frame when the output is busy.
    }
    return true;
}
