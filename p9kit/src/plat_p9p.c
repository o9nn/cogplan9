/*
 * Copyright (C) 2026 by OpenCog Foundation
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
/*
 * plan9port: the window size is asked for through the winsize global.
 *
 * The clipboard is written with putsnarf, which claims both the X
 * PRIMARY selection and CLIPBOARD.  Reading it back with getsnarf
 * prefers PRIMARY, so once a Plan 9 program has copied anything,
 * text copied later in Windows (through WSLg) or in a modern X
 * program, which claim only CLIPBOARD, would never be seen.  So
 * CLIPBOARD is read here directly, with the X library found at run
 * time; where there is none (a Mac) getsnarf does the job.
 */
#include <u.h>
#include <dlfcn.h>
#include <libc.h>
#include <draw.h>
#include <thread.h>
#include <mouse.h>
#include <keyboard.h>
#include "kit.h"

int
kplatopen(char *title, int w, int h)
{
	winsize = smprint("%dx%d", w, h);
	return initdraw(nil, nil, title);
}

void
kplatresize(int w, int h)
{
	drawresizewindow(Rect(0, 0, w, h));
}

/* the few pieces of Xlib used; its headers clash with draw.h */
typedef unsigned long Xid;
typedef union Xev Xev;
union Xev {
	int type;
	struct {
		int type;
		ulong serial;
		int sendevent;
		void *display;
		Xid requestor, selection, target, property, time;
	} sel;
	long pad[24];
};

enum { Selectionnotify = 31, Wait = 500, Maxclip = 16*1024*1024 };	/* Wait: milliseconds */

static struct {
	int state;	/* 0 not tried, 1 working, -1 cannot */
	void *d;
	Xid win, clipboard, utf8, string, prop;
	Xid (*atom)(void*, char*, int);
	Xid (*owner)(void*, Xid);
	int (*convert)(void*, Xid, Xid, Xid, Xid, Xid);
	int (*pending)(void*);
	int (*next)(void*, Xev*);
	int (*getprop)(void*, Xid, Xid, long, long, int, Xid, Xid*, int*, ulong*, ulong*, uchar**);
	int (*xfree)(void*);
} x;

static int
xstart(void)
{
	void *lib;
	void *(*open)(char*);
	Xid (*root)(void*);
	Xid (*window)(void*, Xid, int, int, uint, uint, uint, ulong, ulong);

	if(x.state != 0)
		return x.state;
	x.state = -1;
	lib = dlopen("libX11.so.6", RTLD_NOW);
	if(lib == nil)
		return -1;
	open = dlsym(lib, "XOpenDisplay");
	root = dlsym(lib, "XDefaultRootWindow");
	window = dlsym(lib, "XCreateSimpleWindow");
	x.atom = dlsym(lib, "XInternAtom");
	x.owner = dlsym(lib, "XGetSelectionOwner");
	x.convert = dlsym(lib, "XConvertSelection");
	x.pending = dlsym(lib, "XPending");
	x.next = dlsym(lib, "XNextEvent");
	x.getprop = dlsym(lib, "XGetWindowProperty");
	x.xfree = dlsym(lib, "XFree");
	if(open == nil || root == nil || window == nil || x.atom == nil || x.owner == nil || x.convert == nil
	|| x.pending == nil || x.next == nil || x.getprop == nil || x.xfree == nil || (x.d = open(nil)) == nil)
		return -1;
	x.win = window(x.d, root(x.d), 0, 0, 1, 1, 0, 0, 0);
	x.clipboard = x.atom(x.d, "CLIPBOARD", 0);
	x.utf8 = x.atom(x.d, "UTF8_STRING", 0);
	x.string = x.atom(x.d, "STRING", 0);
	x.prop = x.atom(x.d, "KIT_CLIPBOARD", 0);
	return x.state = 1;
}

static char*
xread(Xid target)
{
	Xev e;
	Xid type;
	uchar *data;
	char *s;
	ulong n, more;
	int i, fmt;

	x.convert(x.d, x.clipboard, target, x.prop, x.win, 0);
	for(i=0; i<Wait/5; ){
		if(x.pending(x.d) == 0){
			i++;
			usleep(5*1000);
			continue;
		}
		x.next(x.d, &e);
		if(e.type != Selectionnotify || e.sel.target != target)
			continue;
		if(e.sel.property == 0)
			return nil;
		data = nil;
		if(x.getprop(x.d, x.win, x.prop, 0, Maxclip/4, 1, 0, &type, &fmt, &n, &more, &data) != 0 || data == nil)
			return nil;
		s = nil;
		if(type == target && fmt == 8 && n > 0){
			s = kmalloc(n+1);
			memmove(s, data, n);
			s[n] = 0;
		}
		x.xfree(data);
		return s;
	}
	return nil;
}

char*
kplatgetsnarf(void)
{
	char *s;

	if(xstart() > 0 && x.owner(x.d, x.clipboard) != 0){
		s = xread(x.utf8);
		if(s == nil)
			s = xread(x.string);
		if(s != nil)
			return s;
	}
	s = getsnarf();
	if(s != nil && s[0] == 0){
		free(s);
		return nil;
	}
	return s;
}

void
kplatputsnarf(char *s)
{
	putsnarf(s);
}
