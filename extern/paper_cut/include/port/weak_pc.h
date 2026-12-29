#ifndef PORT_WEAK_PC_H
#define PORT_WEAK_PC_H
/* The finding behind portLowMemoryGfx and portLowEndPc (port/handheld.h; core/src/aurora/weak_pc_aurora.c). */

#ifdef __cplusplus
extern "C" {
#endif

/* the machine's memory in MiB, 0 unknown */
unsigned long portMachineMiB(void);
/* Once, before the graphics start: looks at the memory and the threads; handheld is portHandheld's answer. Until then
 * both answers are 0. Returns portLowMemoryGfx's. */
int portWeakPcFind(int handheld);

#ifdef __cplusplus
}
#endif
#endif
