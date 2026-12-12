/* m7core (1.7.1): the build-generated API header of the 1.6.x full build, as link-time symbols inside m7core.bin
 * (build_m7core.py stages it over the tree copy). Never a fixed flash address. GPL-3.0-or-later. */
#pragma once
extern char m7sym_arp_press[] __asm__("arp_press");
#define ARP_PRESS ((u32)m7sym_arp_press)
extern char m7sym_arp_release[] __asm__("arp_release");
#define ARP_RELEASE ((u32)m7sym_arp_release)
extern char m7sym_arp_clock[] __asm__("arp_clock");
#define ARP_CLOCK ((u32)m7sym_arp_clock)
extern char m7sym_arp_block[] __asm__("arp_block");
#define ARP_BLOCK ((u32)m7sym_arp_block)
