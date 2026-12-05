/* Mac Hobbit 1.1 port: flat big-endian memory model.
 *
 * The original keeps its state in three places, all modelled as one 68000-style
 * address space M[] so that 32-bit pointers stored in the data keep working:
 *   0x10000  CODE 1   (read-only constants: built-in messages, tables)
 *   0x17000  CODE 2
 *   A5 - n   A5 globals (initialised from CODE 256 + relocations), A5 = 0x16000;
 *            n is 0xEC8 in The Hobbit (so 0x15138), a few bytes more in the others
 *   0x20000  the database buffer (DAT_00015148, 32000 bytes)
 * The program's globals are in struct game (game.h); M[] holds the code
 * constants, the start-up values from CODE 256 and the database.
 */
#ifndef MEM_H
#define MEM_H
#include <stdint.h>

#define MEMSIZE 0x30000
#define DBADDR  0x20000
#define A5      0x16000
extern uint8_t M[MEMSIZE];

typedef uint32_t addr;

#ifdef MEMCHECK
void memfault(addr a);
/* reads of low memory happen in the original (a null context's registers) */
#define CHK(a) do { if ((a) + 4 > MEMSIZE) memfault(a); } while (0)
#define CHKW(a) do { if ((a) + 4 > MEMSIZE || (a) < 0x100) memfault(a); } while (0)
#else
#define CHK(a) ((void)0)
#define CHKW(a) ((void)0)
#endif

static inline uint8_t  rb(addr a) { CHK(a); return M[a]; }
static inline int8_t   sb(addr a) { return (int8_t)M[a]; }
static inline uint16_t rw(addr a) { CHK(a); return (uint16_t)(M[a] << 8 | M[a + 1]); }
static inline int16_t  sw(addr a) { return (int16_t)rw(a); }
static inline uint32_t rl(addr a) { CHK(a); return (uint32_t)M[a] << 24 | (uint32_t)M[a + 1] << 16 | M[a + 2] << 8 | M[a + 3]; }
static inline void wb(addr a, uint8_t v) { CHKW(a); M[a] = v; }
static inline void ww(addr a, uint16_t v) { CHKW(a); M[a] = v >> 8; M[a + 1] = (uint8_t)v; }
static inline void wl(addr a, uint32_t v) { CHKW(a); M[a] = v >> 24; M[a + 1] = v >> 16; M[a + 2] = v >> 8; M[a + 3] = (uint8_t)v; }

/* ---- work areas in M[] (the Mac kept these among its globals) ---- */
#define WORDBUF   0x28000  /* decoded dictionary word (DAT_00015f32) */
#define LINE      0x28100  /* output line being wrapped (DAT_00015946) */
#define PREVLINE  0x28200  /* the last input line, for "@" (DAT_00015f6c) */
#define WORDTMP   0x28300  /* a typed word being looked up */
#define CONSTS    0x28400  /* the strings below (CODE 1 has them at addresses that
                              differ between the games; mem_init copies them here) */

/* constant strings */
#define CSTR_STOP_NL (CONSTS)       /* ".\n" (in The Hobbit's CODE 1 at 13988, 13cc4, ...) */
#define CSTR_NL      (CONSTS + 3)   /* "\n" (138ea) */
#define CSTR_WORDS   (CONSTS + 5)   /* the words lookup_program_words needs (10d64..) */

/* ---- helpers shared by the port ---- */
addr off2ptr(uint16_t off);          /* jt_03: offset -> pointer */
uint16_t ptr2off(addr p);            /* jt_04: pointer -> offset */
#endif
