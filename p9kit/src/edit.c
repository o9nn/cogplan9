/*
 * Copyright (C) 2026 by OpenCog Foundation
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
/*
 * Text editing shared by field and textarea: the selection, the
 * clipboard, clicks and the keys that mean the same in both.
 *
 * The selection runs between n->mark and n->cursor, in either order;
 * they are equal when nothing is selected.  Both are byte offsets.
 */
#include <u.h>
#include <libc.h>
#include <draw.h>
#include <thread.h>
#include <mouse.h>
#include <keyboard.h>
#include "kit.h"
#include "impl.h"

enum { Doubleclick = 500, Near = 3 };	/* milliseconds, pixels */

int
kistextarea(Knode *n)
{
	return n != nil && strcmp(n->class->name, "textarea") == 0;
}

int
keditable(Knode *n)
{
	return n != nil && (strcmp(n->class->name, "field") == 0 || kistextarea(n));
}

static int
readonly(Knode *n)
{
	return n->disabled || kattrint(n, "readonly", 0);
}

int
knextrune(char *s, int i)
{
	Rune r;

	return s[i] == 0 ? i : i + chartorune(&r, s+i);
}

int
kprevrune(char *s, int i)
{
	if(i <= 0)
		return 0;
	i--;
	while(i > 0 && (s[i] & 0xC0) == 0x80)
		i--;
	return i;
}

void
kselrange(Knode *n, int *from, int *to)
{
	*from = n->mark < n->cursor ? n->mark : n->cursor;
	*to = n->mark < n->cursor ? n->cursor : n->mark;
}

static int
bound(char *s, int i)
{
	int len;

	len = strlen(s);
	if(i < 0)
		return 0;
	if(i > len)
		return len;
	while(i > 0 && (s[i] & 0xC0) == 0x80)
		i--;
	return i;
}

void
ksetsel(Kit *k, Knode *n, int from, int to)
{
	n->mark = bound(n->text, from);
	n->cursor = bound(n->text, to);
	n->goal = -1;
	if(kistextarea(n))
		ktextreveal(k, n);
}

char*
kgetsel(Knode *n)
{
	int from, to;
	char *s;

	kselrange(n, &from, &to);
	s = kmalloc(to-from+1);
	memmove(s, n->text+from, to-from);
	s[to-from] = 0;
	return s;
}

/* put ins where from..to was, leaving the cursor after it */
static void
replace(Kit *k, Knode *n, int from, int to, char *ins)
{
	int len, ni;
	char *s;

	len = strlen(n->text);
	ni = strlen(ins);
	s = kmalloc(from + ni + len-to + 1);
	memmove(s, n->text, from);
	memmove(s+from, ins, ni);
	memmove(s+from+ni, n->text+to, len-to);
	s[from+ni+len-to] = 0;
	free(n->text);
	n->text = s;
	n->ver++;
	n->mark = n->cursor = from + ni;
	n->goal = -1;
	if(kistextarea(n))
		ktextreveal(k, n);
	kemit(k, n, Kchange);
}

int
kinsert(Kit *k, Knode *n, char *s)
{
	int from, to;

	kselrange(n, &from, &to);
	if(from == to && s[0] == 0)
		return 0;
	replace(k, n, from, to, s);
	return 1;
}

/*
 * The clipboard.  Without a display (the logic tests) it is private.
 */
static char *private;

void
ksnarfput(char *s)
{
	if(display != nil){
		kplatputsnarf(s);
		return;
	}
	free(private);
	private = kstrdup(s);
}

char*
ksnarfget(void)
{
	if(display != nil)
		return kplatgetsnarf();
	return private != nil ? kstrdup(private) : nil;
}

int
kcopy(Kit *k, Knode *n)
{
	char *s;

	USED(k);
	if(n->mark == n->cursor)
		return 0;	/* keep what is on the clipboard */
	s = kgetsel(n);
	ksnarfput(s);
	free(s);
	return 1;
}

int
kcut(Kit *k, Knode *n)
{
	if(readonly(n) || !kcopy(k, n))
		return 0;
	return kinsert(k, n, "");
}

/* what other programs put on the clipboard, made fit for this element */
static void
clean(char *s, int multi)
{
	char *r, *w;
	int len;

	if(!multi){
		len = strlen(s);
		while(len > 0 && (s[len-1] == '\n' || s[len-1] == '\r'))
			s[--len] = 0;
	}
	for(r=w=s; *r!=0; r++){
		if(*r == '\n' || *r == '\t')
			*w++ = multi ? *r : ' ';
		else if((uchar)*r >= 0x20 && *r != 0x7F)
			*w++ = *r;
	}
	*w = 0;
}

int
kpaste(Kit *k, Knode *n)
{
	char *s;
	int r;

	if(readonly(n) || (s = ksnarfget()) == nil)
		return 0;
	clean(s, kistextarea(n));
	r = s[0] != 0 && kinsert(k, n, s);
	free(s);
	return r;
}

/*
 * Clicks
 */

/* 0 space, 1 word, 2 anything else, 3 the end of a line */
static int
kind(char *s, int i)
{
	int c;

	c = (uchar)s[i];
	if(c == 0 || c == '\n')
		return 3;
	if(c == ' ' || c == '\t')
		return 0;
	if(c >= 0x80 || c == '_' || (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'))
		return 1;
	return 2;
}

static void
selectword(Knode *n, int i)
{
	char *s;
	int from, to, c;

	s = n->text;
	if(kind(s, i) == 3 && i > 0 && kind(s, i-1) != 3)
		i = kprevrune(s, i);	/* past the end of a line: its last word */
	c = kind(s, i);
	from = to = i;
	if(c != 3){
		while(from > 0 && kind(s, from-1) == c)
			from--;
		while(kind(s, to) == c)
			to++;
	}
	n->mark = from;
	n->cursor = to;
}

static void
selectline(Knode *n, int i)
{
	char *s;
	int from, to;

	s = n->text;
	for(from=i; from>0 && s[from-1]!='\n'; from--)
		;
	for(to=i; s[to]!=0 && s[to]!='\n'; to++)
		;
	if(s[to] == '\n')
		to++;
	n->mark = from;
	n->cursor = to;
}

/* a press or drag that reached text offset off */
int
keditmouse(Kit *k, Knode *n, int what, Mouse *m, int off)
{
	Point d;

	if(what == Mdrag){
		if(k->nclick > 1 || n->cursor == off)
			return 0;
		n->cursor = off;
		n->goal = -1;
		return 1;
	}
	d = subpt(m->xy, k->clickxy);
	if(!k->extend && m->msec != 0 && k->clicknode == n && m->msec - k->clickmsec < Doubleclick
	&& abs(d.x) <= Near && abs(d.y) <= Near)
		k->nclick = k->nclick%3 + 1;
	else
		k->nclick = 1;
	k->clicknode = n;
	k->clickmsec = m->msec;
	k->clickxy = m->xy;
	n->goal = -1;
	switch(k->nclick){
	case 1:
		n->cursor = off;
		if(!k->extend)
			n->mark = off;
		break;
	case 2:
		selectword(n, off);
		break;
	case 3:
		selectline(n, off);
		break;
	}
	return 1;
}

static int
wordback(char *s, int i)
{
	while(i > 0 && kind(s, i-1) != 1 && s[i-1] != '\n')
		i--;
	if(i > 0 && s[i-1] == '\n')
		return i;
	while(i > 0 && kind(s, i-1) == 1)
		i--;
	return i;
}

/* keys that do the same in a field and a textarea: -1 if r is not one of them */
int
keditkey(Kit *k, Knode *n, Rune r)
{
	char buf[UTFmax+1];
	int from, to, i;

	kselrange(n, &from, &to);
	switch(r){
	case Kleft:
	case Kright:
		if(from == to)
			i = r == Kleft ? kprevrune(n->text, from) : knextrune(n->text, to);
		else
			i = r == Kleft ? from : to;
		ksetsel(k, n, i, i);
		return 1;
	case 0x03:	/* ^C */
		return kcopy(k, n);
	case 0x18:	/* ^X */
		return kcut(k, n);
	case 0x16:	/* ^V */
		return kpaste(k, n);
	case Kbs:
	case Kdel:
	case 0x17:	/* ^W: the word before the cursor */
		if(readonly(n))
			return 0;
		if(from == to){
			if(r == Kbs)
				from = kprevrune(n->text, from);
			else if(r == Kdel)
				to = knextrune(n->text, to);
			else{
				from = wordback(n->text, from);
				if(from == to)
					from = kprevrune(n->text, from);
			}
		}
		if(from == to)
			return 0;
		replace(k, n, from, to, "");
		return 1;
	}
	if(r < 0x20 || (r >= 0x7F && r < 0xA0) || (r >= KF && r < KF+0x1000))
		return -1;
	if(readonly(n))
		return 0;
	i = runetochar(buf, &r);
	buf[i] = 0;
	replace(k, n, from, to, buf);
	return 1;
}

/* the text offset under p */
int
keditoff(Kit *k, Knode *n, Point p)
{
	return kistextarea(n) ? ktextoff(k, n, p) : kfieldoff(k, n, p);
}

/*
 * The menu on button 3 in text that has no context= of its own.  It
 * lives apart from k->overlay so that kitfmt and the generator do not
 * take it for part of the layout.
 */
static char menutext[] =
	"menu id=kitedit\n"
	"\titem id=kiteditcut text=Cut shortcut=^X\n"
	"\titem id=kiteditcopy text=Copy shortcut=^C\n"
	"\titem id=kiteditpaste text=Paste shortcut=^V\n"
	"\tdivider\n"
	"\titem id=kiteditall text='Select all'\n";

static void
chosen(Kevent *e)
{
	Knode *n;
	char *what;

	n = e->kit->focus;
	if(!keditable(n))
		return;
	what = e->node->id + strlen("kitedit");
	if(strcmp(what, "cut") == 0)
		kcut(e->kit, n);
	else if(strcmp(what, "copy") == 0)
		kcopy(e->kit, n);
	else if(strcmp(what, "paste") == 0)
		kpaste(e->kit, n);
	else
		ksetsel(e->kit, n, 0, strlen(n->text));
}

Knode*
keditmenu(Kit *k)
{
	Knode **l, *c;

	if(k->editmenu != nil)
		return k->editmenu;
	if(kitaddlayout(k, menutext) < 0)
		return nil;
	for(l=&k->overlay; *l!=nil; l=&(*l)->next)
		if(strcmp((*l)->id, "kitedit") == 0){
			k->editmenu = *l;
			*l = (*l)->next;
			k->editmenu->next = nil;
			break;
		}
	if(k->editmenu != nil)
		for(c=k->editmenu->child; c!=nil; c=c->next)
			c->fn = chosen;
	return k->editmenu;
}

/* the edit menu is about to open for n at p: focus n and grey out what cannot be done */
void
keditmenuprep(Kit *k, Knode *n, Point p)
{
	Knode *c;
	int from, to, off, ro;

	k->focus = n;
	k->focusring = 0;
	off = keditoff(k, n, p);
	kselrange(n, &from, &to);
	if(off < from || off > to || from == to)
		n->mark = n->cursor = off;
	ro = readonly(n);
	for(c=k->editmenu->child; c!=nil; c=c->next){
		if(c->id == nil)
			continue;
		if(strcmp(c->id, "kiteditcut") == 0)
			c->disabled = ro || n->mark == n->cursor;
		else if(strcmp(c->id, "kiteditcopy") == 0)
			c->disabled = n->mark == n->cursor;
		else if(strcmp(c->id, "kiteditpaste") == 0)
			c->disabled = ro;
		else
			c->disabled = n->text[0] == 0;
	}
}
