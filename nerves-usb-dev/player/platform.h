#pragma once

enum platform_id { GB, FC, SFC, MD, GBA, PCE, PLATFORM_COUNT };
struct game_platform {
    const char *directory, *extension, *label, *core_file, *core_override;
};
extern const struct game_platform platforms[PLATFORM_COUNT];
enum platform_id platform_for(const char *name);
