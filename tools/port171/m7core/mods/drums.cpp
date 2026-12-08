/* m7core module kick (1.7.1): the drum engines eu4_work/drums/kick.cpp (DaisySP kick/snare/hihat/clap, 909 snare,
 * analog, Syncussion) from the translated tree. Its entries (kick_render, kick_voice, kick_enable, kick_command_probe,
 * kick_route, kick_analog_enter/osc, kick_sync_clock) are reached through the full build's adapters (kick_build.py WRAP
 * table -> 'sym' hooks, package 3 item 3); inside m7core other modules call them by symbol (own_api.h).
 * GPL-3.0-or-later. */
#include "m7core_api.h"
#include "kick.cpp"
