/*
 * mem_trace.h  The memory trace for finding rollback's smallest state (port/sys/mem_trace.c, CVS2_MTRACE builds)
 */

#ifndef MEM_TRACE_H
#define MEM_TRACE_H

void mtrace_frame(void);    /* at each frame's start */
void mtrace_report(void);   /* at exit */

#endif
