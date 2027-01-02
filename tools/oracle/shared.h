// State shared by runner.exe (writes inputs and requests) and hook.dll inside the original game.
#pragma once

static const char kSharedName[] = "Local\\re-startopia-oracle";
static const unsigned kShotMessage = 0x8000 + 0x5307;  // WM_APP + x: capture now

struct Shared {
    long x, y;                  // mouse pointer in screen coordinates of the hidden desktop
    unsigned char keys[256];    // 1 = held, index = virtual key code
    volatile long hooked;       // hook.dll: every block is in place
    volatile long flips;        // Flip calls of the game
    volatile long blits;        // Blt/BltFast/Unlock on the visible surface
    volatile long flip_delay;   // ms of extra sleep per Flip, to change the frame rate
    volatile long shot_request;  // runner counts up, the hook captures at the next presentation
    volatile long shot_done;     // equals shot_request once the file is written
    long width, height;          // size of the last image
    char shot_path[260];
    volatile long dump_request;  // same pair for a dump of the writable sections of the exe
    volatile long dump_done;
    char dump_path[260];
    unsigned long peek_address, peek_bytes;  // address set: the dump is the block that the pointer there names
    volatile long trace_request;  // and for the Direct3D calls of one whole frame
    volatile long trace_done;
    char trace_path[260];
    volatile long random_request;  // and for calls of the game's own random generator on the game's thread
    volatile long random_done;
    unsigned long random_seed, random_mask;
    long random_count;  // at most kRandomMax
    unsigned long random_out[8];
    volatile long space_request;  // and for the game's check whether a room fits, also on the game's thread
    volatile long space_done;
    int space_type, space_along, space_across, space_wall;
    long space_count;  // at most kSpaceMax
    int space_x[32], space_y[32], space_deck[32], space_out[32];
    volatile long demolish_request;  // and for tearing a room down on the game's thread
    volatile long demolish_done;
    int demolish_deck, demolish_x, demolish_y, demolish_damaged, demolish_found;
    volatile long chart_request;  // and for opening the research chart on the game's thread
    volatile long chart_done;
};
static const int kRandomMax = 8;
static const int kSpaceMax = 32;
