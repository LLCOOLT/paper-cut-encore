/* In front of the files that Paper Cut's battle scripts are in (extern/paper_cut, features/gc_scripts/README.txt): what its own
 * port_prefix.h gives them. */
#ifndef GC_PREFIX_H
#define GC_PREFIX_H
#include <ctype.h>
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define __declspec(...)
#define PORT_ENUM_BASE(type) : type
#define PORT_HOST_DATA
#define sincosf ttyd_sincosf
#define select ttyd_select
#define rand ttyd_rand
#define srand ttyd_srand
int ttyd_rand(void);
#define __fabsf(x) fabsf(x)
#define __fabs(x) fabs(x)
#endif
