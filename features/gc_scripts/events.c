/* Steps through the scripts of Paper Cut's own moves (gc.h). What each command does is as in the GameCube game's own event manager; what
 * differs is the time: a script waits in sixtieths of a second there, and here the frames may be shorter or longer. */
#include "gc.h"

#include "evt/evt_cmd.h"
#include "manager/evtmgr.h"
#include "manager/evtmgr_cmd.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define EVENTS 96
#define RESULT_NATIVE 1000 /* the function is one of this game's: gNativePending */

typedef struct {
    double time;   /* until when its frames are counted */
    float frames;  /* that it may still run */
    int isInFrame, isCalling, native, freeAfter;
    EventEntry* caller; /* the event, or the script that it called, whose call this game makes */
} Extra;

static EventEntry sEvents[EVENTS + 1];
static Extra sExtra[EVENTS + 1];
static EventWork sWork;
static int sNextId = 1;
static int sPending;

/* natives.c: the script's function is this game's number `native` */
s32 gcNative(EventEntry* event, int native);
s32 gcNative(EventEntry* event, int native) {
    (void)event;
    sPending = native;
    return RESULT_NATIVE;
}

EventWork* evtGetWork(void) {
    return &sWork;
}

static f32 toFloat(EvtWord word) {
    const s32 value = (s32)word;
    if (value > EVTDAT_POINTER_MAX && value <= EVTDAT_FLOAT_MAX && word == value) {
        return (f32)(value + EVTDAT_FLOAT_BASE) / 1024.0f;
    }
    return (f32)value;
}
static s32 fromFloat(f32 value) {
    return (s32)(value * 1024.0f) - EVTDAT_FLOAT_BASE;
}
/* What a variable holds, as a whole number: a pointer stays one. */
static EvtWord toInt(EvtWord word) {
    return word > EVTDAT_POINTER_MAX && word <= EVTDAT_FLOAT_MAX ? (s32)toFloat(word) : word;
}
/* Pointers lie above every number of a script; those below are the GameCube's addresses. */
static int isPointer(EvtWord word) {
    return word > 0x7fffffff || word <= EVTDAT_ADDR_MAX;
}

/* The place of a variable, or NULL when `word` is a number of its own. */
static EvtWord* findWord(EventEntry* e, EvtWord word) {
    if (isPointer(word) || word <= EVTDAT_FLOAT_MAX) {
        return NULL;
    }
    if (word > EVTDAT_UF_MAX && word <= EVTDAT_UW_MAX) {
        return e->uwBase != NULL ? &e->uwBase[word + EVTDAT_UW_BASE] : NULL;
    }
    if (word > EVTDAT_LF_MAX && word <= EVTDAT_GW_MAX) {
        return &sWork.gwData[(word + EVTDAT_GW_BASE) % EVT_GW_COUNT];
    }
    if (word > EVTDAT_GW_MAX && word <= EVTDAT_LW_MAX) {
        return &e->lwData[(word + EVTDAT_LW_BASE) % EVT_LW_COUNT];
    }
    return NULL;
}
static s32* findFlag(EventEntry* e, EvtWord word, s32* mask) {
    EvtWord index = 0;
    s32* bits = NULL;
    if (isPointer(word) || word <= EVTDAT_FLOAT_MAX) {
        return NULL;
    }
    if (word <= EVTDAT_UF_MAX) {
        index = word + EVTDAT_UF_BASE;
        bits = e->ufBase;
    } else if (word > EVTDAT_LSWF_MAX && word <= EVTDAT_GF_MAX) {
        index = (word + EVTDAT_GF_BASE) % EVT_GF_COUNT;
        bits = sWork.gfData;
    } else if (word > EVTDAT_GF_MAX && word <= EVTDAT_LF_MAX) {
        index = (word + EVTDAT_LF_BASE) % EVT_LF_COUNT;
        bits = e->lfData;
    }
    if (bits == NULL) {
        return NULL;
    }
    *mask = (s32)(1u << (index % 32));
    return &bits[index / 32];
}

EvtWord evtGetValue(EventEntry* e, EvtWord word) {
    s32 mask;
    const EvtWord* const at = findWord(e, word);
    const s32* const flag = at == NULL ? findFlag(e, word, &mask) : NULL;
    if (at != NULL) {
        return isPointer(*at) ? *at : toInt(*at);
    }
    if (flag != NULL) {
        return (*flag & mask) != 0;
    }
    return isPointer(word) ? word : toInt(word);
}
EvtWord evtSetValue(EventEntry* e, EvtWord word, EvtWord value) {
    s32 mask;
    EvtWord* const at = findWord(e, word);
    s32* const flag = at == NULL ? findFlag(e, word, &mask) : NULL;
    if (at != NULL) {
        const EvtWord before = *at;
        *at = value;
        return before;
    }
    if (flag != NULL) {
        *flag = value != 0 ? *flag | mask : *flag & ~mask;
    }
    return value;
}
f32 evtGetFloat(EventEntry* e, EvtWord word) {
    s32 mask;
    const EvtWord* const at = findWord(e, word);
    const s32* const flag = at == NULL ? findFlag(e, word, &mask) : NULL;
    if (flag != NULL) {
        return (*flag & mask) != 0 ? 1.0f : 0.0f;
    }
    return toFloat(at != NULL ? *at : word);
}
f32 evtSetFloat(EventEntry* e, EvtWord word, f32 value) {
    s32 mask;
    EvtWord* const at = findWord(e, word);
    s32* const flag = at == NULL ? findFlag(e, word, &mask) : NULL;
    if (at != NULL) {
        const f32 before = toFloat(*at);
        *at = fromFloat(value);
        return before;
    }
    if (flag != NULL) {
        *flag = value != 0.0f ? *flag | mask : *flag & ~mask;
    }
    return value;
}

/* ---------------------------------------------------------------- the events */

static void findLabels(EventEntry* e) {
    const EvtWord* at = e->nextCommand;
    int count = 0;
    for (;;) {
        const s32 opcode = *at & 0xFFFF, params = (s32)(*at >> 16);
        at++;
        if (opcode == OPCODE_LABEL && count < 16) {
            e->labelIdTable[count] = (s8)*at;
            e->labelAddressTable[count++] = (EvtWord*)at + params;
        }
        at += params;
        if (opcode == OPCODE_END_SCRIPT) {
            break;
        }
    }
    while (count < 16) {
        e->labelIdTable[count++] = -1;
    }
}

static EventEntry* start(const void* script, u8 priority, u8 type) {
    int i = 0;
    EventEntry* e;
    while (i < EVENTS && (sEvents[i].flags & EVENT_ACTIVE)) {
        i++;
    }
    if (i == EVENTS) {
        printf("[scripts] too many events\n");
    }
    e = &sEvents[i];
    memset(e, 0, sizeof(*e));
    memset(&sExtra[i], 0, sizeof(sExtra[i]));
    sExtra[i].time = gcHostTime();
    sExtra[i].frames = 1.0f;
    e->flags = i < EVENTS ? EVENT_ACTIVE : 0;
    e->nextCommand = e->restartFrom = e->currCommand = (void*)script;
    e->priority = priority;
    e->type = type;
    e->eventId = sNextId++;
    e->unitId = -1;
    e->loopDepth = e->switchDepth = -1;
    e->timescale = 1.0f;
    e->caseId = -1;
    findLabels(e);
    return e;
}

/* Those that this game steps are given to it only when they are complete: the functions below still write into them. */
static int sNew[EVENTS], sNewCount;
static EventEntry* announce(EventEntry* e) {
    if ((e->flags & EVENT_ACTIVE) && sNewCount < EVENTS) {
        sNew[sNewCount++] = e->eventId;
    }
    return e;
}
static void runNew(void) {
    while (sNewCount > 0) {
        gcHostRun(sNew[--sNewCount]);
    }
}

int gcRunNew(void) {
    const int last = sNewCount > 0 ? sNew[sNewCount - 1] : 0;
    runNew();
    return last;
}

EventEntry* evtEntryType(void* script, u8 priority, u8 flags, u8 type) {
    (void)flags;
    return announce(start(script, priority, type));
}
EventEntry* evtEntry(void* script, u8 priority, u8 flags) {
    return evtEntryType(script, priority, flags, 0xEF);
}

static void inherit(EventEntry* e, const EventEntry* from) {
    memcpy(e->lwData, from->lwData, sizeof(e->lwData));
    memcpy(e->lfData, from->lfData, sizeof(e->lfData));
    e->unitId = from->unitId;
    e->ownerNPC = from->ownerNPC;
    e->uwBase = from->uwBase;
    e->ufBase = from->ufBase;
    e->readAddr = from->readAddr;
}
EventEntry* evtChildEntry(EventEntry* parent, void* script, u8 flags) {
    EventEntry* const e = start(script, parent->priority, parent->type);
    (void)flags;
    if (e->flags & EVENT_ACTIVE) {
        inherit(e, parent);
        e->waitingEvent = parent;
        parent->waitingOnEvent = e;
        parent->flags |= EVENT_WAITING_ON_CHILD;
    }
    return e;
}

void evtDelete(EventEntry* e) {
    int i;
    EventEntry* parent;
    if (e == NULL || !(e->flags & EVENT_ACTIVE)) {
        return;
    }
    if (e->waitingOnEvent != NULL) {
        evtDelete(e->waitingOnEvent);
    }
    for (i = 0; i < EVENTS; i++) {
        if ((sEvents[i].flags & EVENT_ACTIVE) && sEvents[i].brotherEvent == e) {
            evtDelete(&sEvents[i]);
        }
    }
    parent = e->waitingEvent;
    if (parent != NULL) {
        parent->flags &= ~EVENT_WAITING_ON_CHILD;
        parent->waitingOnEvent = NULL;
        memcpy(parent->lwData, e->lwData, sizeof(parent->lwData));
        memcpy(parent->lfData, e->lfData, sizeof(parent->lfData));
    }
    memset(e, 0, sizeof(*e));
}
EventEntry* evtGetPtrID(s32 id) {
    int i;
    for (i = 0; i < EVENTS; i++) {
        if ((sEvents[i].flags & EVENT_ACTIVE) && sEvents[i].eventId == id) {
            return &sEvents[i];
        }
    }
    return NULL;
}
void evtDeleteID(s32 id) {
    evtDelete(evtGetPtrID(id));
}
BOOL evtCheckID(s32 id) {
    return evtGetPtrID(id) != NULL;
}
static void setStopped(s32 id, int isStopped) {
    EventEntry* const e = evtGetPtrID(id);
    if (e != NULL) {
        e->flags = isStopped ? e->flags | EVENT_STOPPED : e->flags & ~EVENT_STOPPED;
    }
}
void evtStopID(s32 id) {
    setStopped(id, 1);
}
void evtStartID(s32 id) {
    setStopped(id, 0);
}

/* ---------------------------------------------------------------- the search for the end of a block */

static int isIf(s32 opcode) {
    return opcode >= OPCODE_IF_STR_EQUAL && opcode <= OPCODE_IF_NOT_FLAG;
}
static int isCase(s32 opcode) {
    return opcode >= OPCODE_CASE_EQUAL && opcode <= OPCODE_CASE_BETWEEN;
}
/* The command after the END_IF that belongs to this place, or after the ELSE when `isElse`. */
static EvtWord* findEndIf(const EventEntry* e, int isElse) {
    EvtWord* at = e->nextCommand;
    int depth = 0;
    for (;;) {
        const s32 opcode = *at & 0xFFFF;
        at += 1 + (*at >> 16);
        if (opcode == OPCODE_END_SCRIPT || (opcode == OPCODE_END_IF && --depth < 0) || (isElse && opcode == OPCODE_ELSE && depth == 0)) {
            return at;
        }
        depth += isIf(opcode);
    }
}
/* The END_SWITCH of this place, or before it the next case. */
static EvtWord* findCase(const EventEntry* e, int isEndOnly) {
    EvtWord* at = e->nextCommand;
    int depth = 1;
    for (;;) {
        const s32 opcode = *at & 0xFFFF;
        if (opcode == OPCODE_END_SCRIPT || (opcode == OPCODE_END_SWITCH && --depth == 0) || (!isEndOnly && depth == 1 && isCase(opcode))) {
            return at;
        }
        depth += opcode == OPCODE_SWITCH || opcode == OPCODE_SWITCHI;
        at += 1 + (*at >> 16);
    }
}
/* The END_LOOP of this place, or the command after it. */
static EvtWord* findEndLoop(const EventEntry* e, int isAfter) {
    EvtWord* at = e->nextCommand;
    int depth = 0;
    for (;;) {
        const s32 opcode = *at & 0xFFFF;
        EvtWord* const here = at;
        at += 1 + (*at >> 16);
        if (opcode == OPCODE_END_SCRIPT || (opcode == OPCODE_WHILE && --depth < 0)) {
            return isAfter ? at : here;
        }
        depth += opcode == OPCODE_DO;
    }
}
/* The command after the end of an event written within another. */
static EvtWord* findEndInline(EvtWord* at, s32 end) {
    for (;;) {
        const s32 opcode = *at & 0xFFFF;
        at += 1 + (*at >> 16);
        if (opcode == end || opcode == OPCODE_END_SCRIPT) {
            return at;
        }
    }
}

/* ---------------------------------------------------------------- the commands */

static const char* text(EventEntry* e, EvtWord word) {
    const char* const s = (const char*)evtGetValue(e, word);
    return s != NULL ? s : "";
}

static int isTrue(EventEntry* e, s32 opcode) {
    const EvtWord* const a = e->args;
    if (opcode <= OPCODE_IF_STR_GREATER_EQUAL) {
        const int order = strcmp(text(e, a[0]), text(e, a[1]));
        switch (opcode) {
            case OPCODE_IF_STR_EQUAL: return order == 0;
            case OPCODE_IF_STR_NOT_EQUAL: return order != 0;
            case OPCODE_IF_STR_LESS: return order < 0;
            case OPCODE_IF_STR_GREATER: return order > 0;
            case OPCODE_IF_STR_LESS_EQUAL: return order <= 0;
            default: return order >= 0;
        }
    }
    if (opcode <= OPCODE_IFF_GREATER_EQUAL) {
        const f32 x = evtGetFloat(e, a[0]), y = evtGetFloat(e, a[1]);
        switch (opcode) {
            case OPCODE_IFF_EQUAL: return x == y;
            case OPCODE_IFF_NOT_EQUAL: return x != y;
            case OPCODE_IFF_LESS: return x < y;
            case OPCODE_IFF_GREATER: return x > y;
            case OPCODE_IFF_LESS_EQUAL: return x <= y;
            default: return x >= y;
        }
    }
    {
        const EvtWord x = evtGetValue(e, a[0]), y = opcode >= OPCODE_IF_FLAG ? a[1] : evtGetValue(e, a[1]);
        switch (opcode) {
            case OPCODE_IF_EQUAL: return x == y;
            case OPCODE_IF_NOT_EQUAL: return x != y;
            case OPCODE_IF_LESS: return x < y;
            case OPCODE_IF_GREATER: return x > y;
            case OPCODE_IF_LESS_EQUAL: return x <= y;
            case OPCODE_IF_GREATER_EQUAL: return x >= y;
            case OPCODE_IF_FLAG: return (x & y) != 0;
            default: return (x & y) == 0;
        }
    }
}

/* A case of a switch. Its state: 1 none matched yet, 0 one has, -1 one of a group has, -2 one of a group that needs all has not. */
static void runCase(EventEntry* e, s32 opcode) {
    const EvtWord* const a = e->args;
    const EvtWord value = e->switchValues[e->switchDepth];
    s8* const state = &e->switchStates[e->switchDepth];
    int isMatch = 0;
    if (*state == 0 || (*state < 0 && opcode != OPCODE_CASE_OR && opcode != OPCODE_CASE_AND && opcode != OPCODE_CASE_END)) {
        e->nextCommand = findCase(e, 1);
        return;
    }
    switch (opcode) {
        case OPCODE_CASE_EQUAL: isMatch = value == evtGetValue(e, a[0]); break;
        case OPCODE_CASE_NOT_EQUAL: isMatch = value != evtGetValue(e, a[0]); break;
        case OPCODE_CASE_LESS: isMatch = value < evtGetValue(e, a[0]); break;
        case OPCODE_CASE_GREATER: isMatch = value > evtGetValue(e, a[0]); break;
        case OPCODE_CASE_LESS_EQUAL: isMatch = value <= evtGetValue(e, a[0]); break;
        case OPCODE_CASE_GREATER_EQUAL: isMatch = value >= evtGetValue(e, a[0]); break;
        case OPCODE_CASE_BETWEEN: isMatch = value >= evtGetValue(e, a[0]) && value <= evtGetValue(e, a[1]); break;
        case OPCODE_CASE_FLAG: isMatch = (value & (u32)a[0]) != 0; break;
        case OPCODE_CASE_ETC: isMatch = 1; break;
        case OPCODE_CASE_OR:
            if (value == evtGetValue(e, a[0])) {
                *state = -1;
            } else if (*state != -1) {
                e->nextCommand = findCase(e, 0);
            }
            return;
        case OPCODE_CASE_AND:
            if (*state != -2 && value == evtGetValue(e, a[0])) {
                *state = -1;
            } else {
                *state = -2;
                e->nextCommand = findCase(e, 0);
            }
            return;
        default: /* OPCODE_CASE_END */
            e->nextCommand = findCase(e, *state == -1);
            *state = *state == -1 ? 0 : 1;
            return;
    }
    if (isMatch) {
        *state = 0;
    } else {
        e->nextCommand = findCase(e, 0);
    }
}

static void calculate(EventEntry* e, s32 opcode) {
    const EvtWord* const a = e->args;
    if (opcode >= OPCODE_ADDF && opcode <= OPCODE_DIVF) {
        const f32 x = evtGetFloat(e, a[0]), y = evtGetFloat(e, a[1]);
        evtSetFloat(e, a[0], opcode == OPCODE_ADDF ? x + y : opcode == OPCODE_SUBF ? x - y : opcode == OPCODE_MULF ? x * y : x / y);
        return;
    }
    {
        const EvtWord x = evtGetValue(e, a[0]);
        const EvtWord y = opcode == OPCODE_ANDI || opcode == OPCODE_ORI ? a[1] : evtGetValue(e, a[1]);
        EvtWord z = x;
        switch (opcode) {
            case OPCODE_ADD: z = x + y; break;
            case OPCODE_SUB: z = x - y; break;
            case OPCODE_MUL: z = x * y; break;
            case OPCODE_DIV: z = y != 0 ? x / y : 0; break;
            case OPCODE_MOD: z = y != 0 ? x % y : 0; break;
            case OPCODE_AND: case OPCODE_ANDI: z = x & y; break;
            default: z = x | y; break;
        }
        evtSetValue(e, a[0], z);
    }
}

static void startWithin(EventEntry* e, s32 opcode) {
    EvtWord* const script = e->nextCommand;
    const int isBrother = opcode == OPCODE_BROTHER_EVENT || opcode == OPCODE_BROTHER_EVENT_ID;
    EventEntry* const other = start(script, e->priority, e->type);
    e->nextCommand = findEndInline(script, isBrother ? OPCODE_END_BROTHER : OPCODE_END_INLINE);
    inherit(other, e);
    other->brotherEvent = isBrother ? e : NULL;
    announce(other);
    if (opcode == OPCODE_BROTHER_EVENT_ID || opcode == OPCODE_INLINE_EVENT_ID) {
        evtSetValue(e, e->args[0], other->eventId);
    }
}

/* One command: an EVT_RETURN_*, or RESULT_NATIVE. */
static s32 run(EventEntry* e) {
    const EvtWord* a;
    s32 i;
    if (e->opcode == OPCODE_NEXT) {
        const EvtWord* const at = e->nextCommand;
        e->currCommand = (void*)at;
        e->opcode = (EventOpcode)(*at & 0xFFFF);
        e->params = (u8)(*at >> 16);
        e->args = (EvtWord*)at + 1;
        e->nextCommand = e->args + e->params;
        e->blocked = 0;
    }
    a = e->args;
    if (isIf(e->opcode)) {
        if (!isTrue(e, e->opcode)) {
            e->nextCommand = findEndIf(e, 1);
        }
        return EVT_RETURN_DONE;
    }
    if (isCase(e->opcode)) {
        runCase(e, e->opcode);
        return EVT_RETURN_DONE;
    }
    switch ((s32)e->opcode) {
        case OPCODE_END_SCRIPT:
        case OPCODE_END_EVENT:
        case OPCODE_END_INLINE:
        case OPCODE_END_BROTHER:
            evtDelete(e);
            return EVT_RETURN_FINISH;
        case OPCODE_GOTO: {
            const EvtWord label = evtGetValue(e, a[0]);
            for (i = 0; i < 16; i++) {
                if (e->labelIdTable[i] == label && e->labelAddressTable[i] != NULL) {
                    e->nextCommand = e->labelAddressTable[i];
                    break;
                }
            }
            return EVT_RETURN_DONE;
        }
        case OPCODE_DO:
            e->loopDepth++;
            e->loopStartPtrs[e->loopDepth] = (void*)(a + 1);
            e->loopCounters[e->loopDepth] = a[0];
            return EVT_RETURN_DONE;
        case OPCODE_WHILE: {
            EvtWord left = e->loopCounters[e->loopDepth];
            if (left != 0) {
                if (left >= -10000000) {
                    e->loopCounters[e->loopDepth] = --left;
                } else {
                    const EvtWord variable = left;
                    left = evtGetValue(e, variable) - 1;
                    evtSetValue(e, variable, left);
                }
                if (left == 0) {
                    e->loopDepth--;
                    return EVT_RETURN_DONE;
                }
            }
            e->nextCommand = e->loopStartPtrs[e->loopDepth];
            return EVT_RETURN_DONE;
        }
        case OPCODE_DO_BREAK:
            e->nextCommand = findEndLoop(e, 1);
            e->loopDepth--;
            return EVT_RETURN_DONE;
        case OPCODE_DO_CONTINUE:
            e->nextCommand = findEndLoop(e, 0);
            return EVT_RETURN_DONE;
        case OPCODE_WAIT_FRAME:
        case OPCODE_WAIT_MSEC:
            if (!e->blocked) {
                e->userdata[0] = evtGetValue(e, a[0]);
                if (e->opcode == OPCODE_WAIT_MSEC) {
                    e->userdata[0] = (e->userdata[0] * 60 + 999) / 1000;
                }
                e->blocked = 1;
            }
            if (e->userdata[0] <= 0) {
                return EVT_RETURN_DONE;
            }
            return --e->userdata[0] > 0 ? EVT_RETURN_BLOCK : EVT_RETURN_YIELD;
        case OPCODE_HALT:
            return evtGetValue(e, a[0]) != 0 ? EVT_RETURN_BLOCK : EVT_RETURN_DONE;
        case OPCODE_ELSE:
            e->nextCommand = findEndIf(e, 0);
            return EVT_RETURN_DONE;
        case OPCODE_SWITCH:
        case OPCODE_SWITCHI:
            e->switchDepth++;
            e->switchValues[e->switchDepth] = e->opcode == OPCODE_SWITCH ? evtGetValue(e, a[0]) : a[0];
            e->switchStates[e->switchDepth] = 1;
            return EVT_RETURN_DONE;
        case OPCODE_SWITCH_BREAK:
            e->nextCommand = findCase(e, 1);
            return EVT_RETURN_DONE;
        case OPCODE_END_SWITCH:
            e->switchStates[e->switchDepth] = 0;
            e->switchDepth--;
            return EVT_RETURN_DONE;
        case OPCODE_SET:
            evtSetValue(e, a[0], evtGetValue(e, a[1]));
            return EVT_RETURN_DONE;
        case OPCODE_SETI:
            evtSetValue(e, a[0], a[1]);
            return EVT_RETURN_DONE;
        case OPCODE_SETF:
            evtSetFloat(e, a[0], evtGetFloat(e, a[1]));
            return EVT_RETURN_DONE;
        case OPCODE_ADD: case OPCODE_SUB: case OPCODE_MUL: case OPCODE_DIV: case OPCODE_MOD:
        case OPCODE_ADDF: case OPCODE_SUBF: case OPCODE_MULF: case OPCODE_DIVF:
        case OPCODE_AND: case OPCODE_ANDI: case OPCODE_OR: case OPCODE_ORI:
            calculate(e, e->opcode);
            return EVT_RETURN_DONE;
        case OPCODE_SET_READ:
        case OPCODE_SET_READF:
            e->readAddr = (EvtWord*)evtGetValue(e, a[0]);
            return EVT_RETURN_DONE;
        case OPCODE_READ: case OPCODE_READ2: case OPCODE_READ3: case OPCODE_READ4:
            for (i = 0; i <= (s32)e->opcode - OPCODE_READ; i++) {
                evtSetValue(e, a[i], *e->readAddr++);
            }
            return EVT_RETURN_DONE;
        case OPCODE_READ_N:
            evtSetValue(e, a[0], e->readAddr[evtGetValue(e, a[1])]);
            return EVT_RETURN_DONE;
        case OPCODE_READF: case OPCODE_READF2: case OPCODE_READF3: case OPCODE_READF4:
            for (i = 0; i <= (s32)e->opcode - OPCODE_READF; i++) {
                evtSetFloat(e, a[i], *e->readfAddr++);
            }
            return EVT_RETURN_DONE;
        case OPCODE_READF_N:
            evtSetFloat(e, a[0], (f32)e->readAddr[evtGetValue(e, a[1])]);
            return EVT_RETURN_DONE;
        case OPCODE_SET_USER_WORK:
            e->uwBase = (EvtWord*)evtGetValue(e, a[0]);
            return EVT_RETURN_DONE;
        case OPCODE_SET_USER_FLAG:
            e->ufBase = (s32*)evtGetValue(e, a[0]);
            return EVT_RETURN_DONE;
        case OPCODE_SET_FRAME_FROM_MSEC:
            evtSetValue(e, a[0], evtGetValue(e, a[1]) * 60 / 1000);
            return EVT_RETURN_DONE;
        case OPCODE_SET_MSEC_FROM_FRAME:
            evtSetValue(e, a[0], evtGetValue(e, a[1]) * 1000 / 60);
            return EVT_RETURN_DONE;
        case OPCODE_SETR:
            *(EvtWord*)evtGetValue(e, a[1]) = evtGetValue(e, a[0]);
            return EVT_RETURN_DONE;
        case OPCODE_GETR:
            evtSetValue(e, a[0], *(EvtWord*)evtGetValue(e, a[1]));
            return EVT_RETURN_DONE;
        case OPCODE_USER_FUNC: {
            const int isFirst = !e->blocked;
            const s32 id = e->eventId;
            s32 result;
            if (isFirst) {
                e->userfunc = (UserFunction)evtGetValue(e, a[0]);
                e->args++;
                e->params--;
                e->blocked = 1;
            }
            if (e->userfunc == NULL) {
                return EVT_RETURN_DONE;
            }
            gcUnitsRead();
            result = e->userfunc(e, isFirst);
            if (result != RESULT_NATIVE) {
                gcUnitsWriteBack();
            }
            return evtCheckID(id) ? result : EVT_RETURN_FINISH;
        }
        case OPCODE_RUN_EVENT:
        case OPCODE_RUN_EVENT_ID: {
            void* const script = (void*)evtGetValue(e, a[0]);
            EventEntry* other;
            if (script == NULL) {
                return EVT_RETURN_DONE;
            }
            other = start(script, e->priority, e->type);
            inherit(other, e);
            announce(other);
            if (e->opcode == OPCODE_RUN_EVENT_ID) {
                evtSetValue(e, a[1], other->eventId);
            }
            return EVT_RETURN_DONE;
        }
        case OPCODE_RUN_CHILD_EVENT: {
            void* const script = (void*)evtGetValue(e, a[0]);
            e->opcode = OPCODE_NEXT;
            if (script != NULL) {
                evtChildEntry(e, script, 0);
            }
            return EVT_RETURN_REPEAT; /* the one that it waits for goes on at once */
        }
        case OPCODE_RESTART_EVENT:
            e->nextCommand = e->restartFrom = (void*)evtGetValue(e, a[0]);
            e->loopDepth = e->switchDepth = -1;
            findLabels(e);
            return EVT_RETURN_DONE;
        case OPCODE_DELETE_EVENT: {
            const s32 id = e->eventId;
            evtDeleteID((s32)evtGetValue(e, a[0]));
            return evtCheckID(id) ? EVT_RETURN_DONE : EVT_RETURN_FINISH;
        }
        case OPCODE_STOP_ID:
            evtStopID((s32)evtGetValue(e, a[0]));
            return EVT_RETURN_DONE;
        case OPCODE_START_ID:
            evtStartID((s32)evtGetValue(e, a[0]));
            return EVT_RETURN_DONE;
        case OPCODE_CHECK_EVENT:
            evtSetValue(e, a[1], evtCheckID((s32)evtGetValue(e, a[0])));
            return EVT_RETURN_DONE;
        case OPCODE_INLINE_EVENT: case OPCODE_INLINE_EVENT_ID: case OPCODE_BROTHER_EVENT: case OPCODE_BROTHER_EVENT_ID:
            startWithin(e, e->opcode);
            return EVT_RETURN_DONE;
        default: /* labels, ends of blocks and what is there for the game's makers */
            return EVT_RETURN_DONE;
    }
}

/* ---------------------------------------------------------------- for this game */

int gcEventStart(const void* script, int unit, int isOwn) {
    EventEntry* const e = start(script, 10, 0xEF);
    if (!(e->flags & EVENT_ACTIVE)) {
        return 0;
    }
    e->unitId = unit;
    if (!isOwn) {
        announce(e);
        runNew();
    }
    return e->eventId;
}

int gcEventStep(int id) {
    EventEntry* const e = evtGetPtrID(id);
    Extra* x;
    const double now = gcHostTime();
    int count = 0;
    if (e == NULL) {
        return GC_STEP_END;
    }
    x = &sExtra[e - sEvents];
    if (x->isCalling) {
        /* The call is made. The time that it took is the script's too: what comes next begins now. */
        x->isCalling = 0;
        if (x->caller != NULL && (x->caller->flags & EVENT_ACTIVE)) {
            x->caller->opcode = OPCODE_NEXT;
        }
        x->time = now;
    }
    x->frames += (float)(now - x->time);
    x->time = now;
    if (x->frames > 8.0f) {
        x->frames = 8.0f; /* the game stood still for a moment: the script doesn't leap */
    }
    for (;;) {
        EventEntry* leaf = e;
        s32 result;
        if (!x->isInFrame) {
            if (x->frames < 1.0f || (e->flags & EVENT_STOPPED)) {
                return GC_STEP_WAIT;
            }
            x->frames -= 1.0f;
            x->isInFrame = 1;
        }
        while (leaf->waitingOnEvent != NULL) {
            leaf = leaf->waitingOnEvent;
        }
        result = run(leaf);
        runNew();
        if (!(e->flags & EVENT_ACTIVE) || e->eventId != id) {
            return GC_STEP_END;
        }
        if (result == RESULT_NATIVE) {
            x->isCalling = 1;
            x->caller = leaf;
            return x->native = sPending;
        }
        if (result == EVT_RETURN_BLOCK || result == EVT_RETURN_YIELD) {
            x->isInFrame = 0;
            if (result == EVT_RETURN_YIELD) {
                leaf->opcode = OPCODE_NEXT;
            }
        } else if (result == EVT_RETURN_DONE && (leaf->flags & EVENT_ACTIVE)) {
            leaf->opcode = OPCODE_NEXT;
        }
        if (++count > 100000) {
            printf("[scripts] event %d never waits: stopped\n", id);
            evtDelete(e);
            return GC_STEP_END;
        }
    }
}

void gcEventSetWork(int id, int index, intptr_t value) {
    EventEntry* const e = evtGetPtrID(id);
    if (e != NULL) {
        e->lwData[index] = value;
    }
}
void gcEventStop(int id) {
    evtDeleteID(id);
}
void gcEventStopAll(void) {
    memset(sEvents, 0, sizeof(sEvents));
    sNewCount = 0;
}
int gcEventIsRunning(int id) {
    return evtCheckID(id);
}
int gcEventGetUnit(int id) {
    const EventEntry* const e = evtGetPtrID(id);
    return e != NULL ? e->unitId : -1;
}

static EventEntry* findCaller(int id) {
    EventEntry* const e = evtGetPtrID(id);
    const Extra* const x = e != NULL ? &sExtra[e - sEvents] : NULL;
    return x != NULL && x->isCalling && x->caller != NULL && (x->caller->flags & EVENT_ACTIVE) ? x->caller : NULL;
}
int gcArgCount(int id) {
    const EventEntry* const e = findCaller(id);
    return e != NULL ? e->params : 0;
}
int gcArgInt(int id, int index) {
    EventEntry* const e = findCaller(id);
    return e != NULL && index < e->params ? (int)evtGetValue(e, e->args[index]) : 0;
}
float gcArgFloat(int id, int index) {
    EventEntry* const e = findCaller(id);
    return e != NULL && index < e->params ? evtGetFloat(e, e->args[index]) : 0.0f;
}
const void* gcArgPointer(int id, int index) {
    EventEntry* const e = findCaller(id);
    const EvtWord word = e != NULL && index < e->params ? evtGetValue(e, e->args[index]) : 0;
    return isPointer(word) ? (const void*)word : NULL;
}
void gcArgSetInt(int id, int index, int value) {
    EventEntry* const e = findCaller(id);
    if (e != NULL && index < e->params) {
        evtSetValue(e, e->args[index], value);
    }
}
void gcArgSetFloat(int id, int index, float value) {
    EventEntry* const e = findCaller(id);
    if (e != NULL && index < e->params) {
        evtSetFloat(e, e->args[index], value);
    }
}
void gcArgSetPointer(int id, int index, const void* value) {
    EventEntry* const e = findCaller(id);
    if (e != NULL && index < e->params) {
        evtSetValue(e, e->args[index], (EvtWord)value);
    }
}
