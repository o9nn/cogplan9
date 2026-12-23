/*
 * Copyright (C) 2026 by OpenCog Foundation
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
/*
 * Plan 9 proper (4th edition, 9front): there is no winsize global and no
 * drawresizewindow; a program resizes its own rio window by writing to
 * /dev/wctl.  NOT YET COMPILED OR RUN on a real system: build it with
 * mkfile.plan9 there and fix what the compiler finds.
 */
#include <u.h>
#include <libc.h>
#include <draw.h>
#include <thread.h>
#include <mouse.h>
#include <keyboard.h>
#include "kit.h"

void
kplatresize(int w, int h)
{
	int fd;

	fd = open("/dev/wctl", OWRITE);
	if(fd < 0)
		return;
	/* the window's border is 4 pixels on each side */
	fprint(fd, "resize -dx %d -dy %d", w+8, h+8);
	close(fd);
}

int
kplatopen(char *title, int w, int h)
{
	if(initdraw(nil, nil, title) < 0)
		return -1;
	kplatresize(w, h);
	return getwindow(display, Refnone);
}

/* rio's snarf buffer */
char*
kplatgetsnarf(void)
{
	char *s;

	s = kreadfile("/dev/snarf");
	if(s != nil && s[0] == 0){
		free(s);
		return nil;
	}
	return s;
}

void
kplatputsnarf(char *s)
{
	int fd, n, m, len;

	fd = open("/dev/snarf", OWRITE|OTRUNC);
	if(fd < 0)
		return;
	len = strlen(s);
	for(n=0; n<len; n+=m){
		m = len-n > 8192 ? 8192 : len-n;
		if(write(fd, s+n, m) != m)
			break;
	}
	close(fd);
}
