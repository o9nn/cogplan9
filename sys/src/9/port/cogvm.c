/*
 * Copyright (C) 2025-2026 by OpenCog Foundation
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
/*
 * Cognitive Virtual Machine (CogVM)
 * 
 * Kernel-level cognitive processor inspired by Inferno's Dis VM.
 * Executes cognitive operations as first-class kernel primitives.
 * 
 * The CogVM is a revolutionary approach where thinking and reasoning
 * are not layered on top of the OS, but ARE the OS itself.
 * 
 * Core concepts:
 *   - Cognitive Instructions: Kernel-level cognitive operations
 *   - Cognitive Processes: Processes that think and reason
 *   - Cognitive Scheduler: Schedules based on attention values
 *   - Cognitive Memory: AtomSpace-aware memory management
 */

#include	"u.h"
#include	"../port/lib.h"
#include	"mem.h"
#include	"dat.h"
#include	"fns.h"
#include	"../port/error.h"

/*
 * The instruction set (COGnop .. COGhalt) and CogProc are
 * declared in portdat.h; CogProgram is private to this file.
 */

/* Cognitive Instruction */
typedef struct CogInstr CogInstr;
struct CogInstr {
	int	op;		/* Operation code */
	int	arg1;		/* Argument 1 */
	int	arg2;		/* Argument 2 */
	int	arg3;		/* Argument 3 */
	void	*data;		/* Operation data */
};

/* Cognitive Program */
struct CogProgram {
	CogInstr	*instrs;	/* Instructions */
	int		ninstr;		/* Number of instructions */
	int		pc;		/* Program counter */
	Lock;
};

/* Global Cognitive VM State */
static struct {
	CogProc		**procs;	/* Cognitive processes */
	int		nprocs;		/* Number of processes */
	int		maxprocs;	/* Maximum processes */
	int		nextpid;	/* Next cognitive process ID */
	ulong		totalcycles;	/* Total cycles */
	ulong		totalinfer;	/* Total inferences */
	int		quantum;	/* Cognitive time quantum */
	Lock;
} cogvm;

/* Initialize Cognitive VM */
void
cogvminit(void)
{
	cogvm.maxprocs = 1024;
	cogvm.procs = malloc(cogvm.maxprocs * sizeof(CogProc*));
	if(cogvm.procs == nil)
		panic("cogvminit: no memory");
	cogvm.nprocs = 0;
	cogvm.totalcycles = 0;
	cogvm.totalinfer = 0;
	cogvm.quantum = 10;	/* 10 cognitive cycles per quantum */
}

/* Create cognitive process */
CogProc*
cogproccreate(Proc *p)
{
	CogProc *cp;

	lock(&cogvm);
	if(cogvm.nprocs >= cogvm.maxprocs) {
		unlock(&cogvm);
		return nil;
	}

	cp = malloc(sizeof(CogProc));
	if(cp == nil) {
		unlock(&cogvm);
		return nil;
	}

	cp->cogpid = cogvm.nextpid++;
	cp->proc = p;
	cp->program = nil;
	cp->nregs = 16;
	cp->regs = malloc(cp->nregs * sizeof(int));
	if(cp->regs == nil) {
		free(cp);
		unlock(&cogvm);
		return nil;
	}
	cp->sti = 100;		/* Initial STI */
	cp->lti = 50;		/* Initial LTI */
	cp->ncycles = 0;

	cogvm.procs[cogvm.nprocs++] = cp;
	unlock(&cogvm);

	return cp;
}

/* Free cognitive process */
void
cogprocfree(CogProc *cp)
{
	int i;

	if(cp == nil)
		return;
	lock(&cogvm);
	for(i = 0; i < cogvm.nprocs; i++)
		if(cogvm.procs[i] == cp){
			cogvm.procs[i] = cogvm.procs[--cogvm.nprocs];
			cogvm.procs[cogvm.nprocs] = nil;
			break;
		}
	unlock(&cogvm);
	free(cp->regs);
	free(cp);
}

/*
 * Execute one cognitive instruction.
 * Returns 0 to go on, 1 on COGhalt, -1 on a bad opcode.
 */
static int
cogvmexec(CogProc *cp, CogInstr *instr)
{
	lock(cp);

	switch(instr->op) {
	case COGnop:
		/* No operation */
		break;

	case COGcreate:
		/* Create atom */
		/* For full implementation, would call cogcreate (cogatom.c) */
		/* Placeholder increments cycle counter */
		break;

	case COGlink:
		/* Link atoms together */
		/* For full implementation, would call coglink (cogatom.c) */
		break;

	case COGquery:
		/* Query AtomSpace */
		/* For full implementation, would call cogquery (cogatom.c) */
		instr->arg1 = 0;  /* Return number of matching atoms */
		break;

	case COGinfer:
		/* Perform TLN inference */
		/* For full implementation, would call cogtlninfer (cogatom.c) */
		cogvm.totalinfer++;
		break;

	case COGfocus:
		/* Update attention focus */
		/* For full implementation, would call cogecanstimulate (cogatom.c) */
		break;

	case COGspread:
		/* Spread activation through graph */
		/* For full implementation, would call cogecanspread (cogatom.c) */
		break;

	case COGpattern:
		/* Pattern matching */
		/* For full implementation, would traverse kernel AtomSpace */
		break;

	case COGmine:
		/* Pattern mining */
		/* For full implementation, would discover patterns in AtomSpace */
		break;

	case COGreason:
		/* Symbolic reasoning */
		/* For full implementation, would chain multiple inference rules */
		cogvm.totalinfer++;
		break;

	case COGlearn:
		/* Learning operation */
		/* For full implementation, would update link weights and attention */
		break;

	case COGhalt:
		cp->ncycles++;
		cogvm.totalcycles++;
		unlock(cp);
		return 1;

	default:
		unlock(cp);
		return -1;
	}

	cp->ncycles++;
	cogvm.totalcycles++;
	unlock(cp);
	return 0;
}

/*
 * Execute one instruction of the process's program.
 * Returns 0 to continue, 1 when the program is done, -1 on error.
 */
int
cogvmstep(CogProc *cp)
{
	CogProgram *prog;
	int r;

	if(cp == nil || cp->program == nil)
		return -1;

	prog = cp->program;
	lock(prog);
	if(prog->pc >= prog->ninstr){
		unlock(prog);
		return 1;
	}
	r = cogvmexec(cp, &prog->instrs[prog->pc]);
	if(r < 0){
		unlock(prog);
		return -1;
	}
	if(r == 1)
		prog->pc = prog->ninstr;	/* COGhalt */
	else
		prog->pc++;
	r = prog->pc < prog->ninstr ? 0 : 1;
	unlock(prog);
	return r;
}

/* Execute cognitive program for one quantum */
int
cogvmrun(CogProc *cp)
{
	int i, r;

	r = -1;
	for(i = 0; i < cogvm.quantum; i++){
		r = cogvmstep(cp);
		if(r != 0)
			break;
	}
	return r;	/* 0=continue, 1=done, -1=error */
}

/* Cognitive Scheduler - Schedule based on attention values */
CogProc*
cogschedule(void)
{
	CogProc *best, *cp;
	int i, maxpri;

	lock(&cogvm);
	
	best = nil;
	maxpri = -1;
	
	/* Find process with highest STI (short-term importance) */
	for(i = 0; i < cogvm.nprocs; i++) {
		cp = cogvm.procs[i];
		if(cp->sti > maxpri) {
			maxpri = cp->sti;
			best = cp;
		}
	}
	
	unlock(&cogvm);
	return best;
}

/* Allocate cognitive attention to process */
void
cogallocate(CogProc *cp, short sti, short lti)
{
	lock(cp);
	cp->sti += sti;
	cp->lti += lti;
	unlock(cp);
}

/* Decay attention values for all cognitive processes */
void
cogdecay(float rate)
{
	int i;
	CogProc *cp;

	lock(&cogvm);
	for(i = 0; i < cogvm.nprocs; i++) {
		cp = cogvm.procs[i];
		lock(cp);
		cp->sti = (short)(cp->sti * rate);
		unlock(cp);
	}
	unlock(&cogvm);
}

/* Get cognitive VM statistics */
void
cogvmstats(ulong *ncycles, ulong *inferences, int *nprocs)
{
	lock(&cogvm);
	*ncycles = cogvm.totalcycles;
	*inferences = cogvm.totalinfer;
	*nprocs = cogvm.nprocs;
	unlock(&cogvm);
}

/* Cognitive fork - Create child cognitive process */
CogProc*
cogfork(CogProc *parent)
{
	CogProc *child;
	int i;

	child = cogproccreate(parent->proc);
	if(child == nil)
		return nil;

	/* Inherit cognitive state from parent */
	lock(parent);
	child->sti = parent->sti / 2;	/* Split attention */
	child->lti = parent->lti / 2;
	
	/* Copy registers */
	for(i = 0; i < parent->nregs && i < child->nregs; i++)
		child->regs[i] = parent->regs[i];
	
	unlock(parent);
	return child;
}

/* Cognitive merge - Merge two cognitive processes */
int
cogmerge(CogProc *cp1, CogProc *cp2)
{
	lock(cp1);
	lock(cp2);
	
	/* Merge attention values */
	cp1->sti += cp2->sti;
	cp1->lti += cp2->lti;
	cp1->ncycles += cp2->ncycles;
	
	unlock(cp2);
	unlock(cp1);
	
	return 0;
}

/* Integrate cognitive VM with kernel scheduler */
void
cogintegrate(Proc *p)
{
	CogProc *cp;

	/* Create cognitive process for kernel process */
	cp = cogproccreate(p);
	if(cp == nil)
		return;

	/* Link back to kernel process */
	/* This would require extending Proc structure */
	/* p->cogproc = cp; */
}

/*
 * The cognitive system calls (syscogthink, syscogwait, syscoginfer,
 * syscogfocus, syscogspread) are in syscog.c.
 */
