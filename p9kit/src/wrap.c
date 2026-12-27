/*
 * Copyright (C) 2026 by OpenCog Foundation
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
/*
 * Text broken into lines to fit a width, for textarea and label wrap=1;
 * and the \n escapes that let a one-line layout setting hold it.
 */
#include <u.h>
#include <libc.h>
#include <draw.h>
#include <thread.h>
#include <mouse.h>
#include <keyboard.h>
#include "kit.h"
#include "impl.h"

enum { Tabstop = 4 };	/* in widths of a 0 */

/* how far the character at s moves right from x, and its length in bytes */
static int
advance(Kit *k, int f, char *s, int x, int *len)
{
	Rune r;
	int t;

	*len = chartorune(&r, s);
	if(r == '\t'){
		t = Tabstop*ktextnwidth(k, f, "0", 1);
		return t - x%t;
	}
	return ktextnwidth(k, f, s, *len);
}

/* the width of s[from..to), which starts a line */
int
kwrapx(Kit *k, int f, char *s, int from, int to)
{
	int x, len;

	for(x=0; from<to; from+=len)
		x += advance(k, f, s+from, x, &len);
	return x;
}

/* the offset in a line nearest to x */
int
kwrapoff(Kit *k, int f, char *s, Kline *l, int x)
{
	int i, px, w, len;

	px = 0;
	for(i=l->start; i<l->end; i+=len){
		w = advance(k, f, s+i, px, &len);
		if(x < px + w/2)
			return i;
		px += w;
	}
	/* where a line was broken to fit, its end is also the next line's start: stay on this one */
	if(l->soft && l->end > l->start)
		return kprevrune(s, l->end);
	return l->end;
}

static Kwrap*
addline(Kwrap *w, int start, int end, int soft)
{
	if(w->n >= w->max){
		w->max = w->max*2 + 16;
		w = realloc(w, sizeof *w + w->max*sizeof w->line[0]);
		if(w == nil)
			sysfatal("out of memory");
	}
	w->line[w->n].start = start;
	w->line[w->n].end = end;
	w->line[w->n].soft = soft;
	w->n++;
	return w;
}

/* n->text in lines at most width wide; kept until the text, width or font changes */
Kwrap*
kwrap(Kit *k, Knode *n, int f, int width)
{
	Kwrap *w;
	Font *font;
	char *s;
	int i, start, brk, x, a, len;

	font = k->theme->attached ? k->theme->font[f] : nil;
	w = n->wrap;
	if(w != nil && w->ver == n->ver && w->width == width && w->font == font)
		return w;
	if(w == nil)
		w = kmalloc(sizeof *w);
	w->n = 0;
	w->ver = n->ver;
	w->width = width;
	w->font = font;
	s = n->text;
	start = brk = x = 0;
	for(i=0; s[i]!=0; ){
		if(s[i] == '\n'){
			w = addline(w, start, i, 0);
			start = brk = ++i;
			x = 0;
			continue;
		}
		a = advance(k, f, s+i, x, &len);
		/* spaces may hang over the edge; anything else goes to the next line */
		if(x + a > width && i > start && s[i] != ' '){
			if(brk > start)
				i = brk;
			w = addline(w, start, i, 1);
			start = brk = i;
			x = 0;
			continue;
		}
		x += a;
		i += len;
		if(s[i-len] == ' ' || s[i-len] == '\t' || s[i-len] == '-')
			brk = i;
	}
	w = addline(w, start, i, 0);
	n->wrap = w;
	return w;
}

/* the line that shows offset off */
int
kwrapline(Kwrap *w, int off)
{
	int lo, hi, mid;

	lo = 0;
	hi = w->n - 1;
	while(lo < hi){
		mid = (lo + hi + 1)/2;
		if(w->line[mid].start <= off)
			lo = mid;
		else
			hi = mid-1;
	}
	return lo;
}

/* s[from..to), which starts a line, with its tabs */
void
kwrapdraw(Kit *k, Image *dst, Point p, int f, Image *col, char *s, int from, int to)
{
	Font *font;
	int i, x, len;

	font = k->theme->font[f];
	x = 0;
	while(from < to){
		for(i=from; i<to && s[i]!='\t'; i++)
			;
		if(i > from){
			stringn(dst, Pt(p.x+x, p.y), col, ZP, font, s+from, utfnlen(s+from, i-from));
			x += ktextnwidth(k, f, s+from, i-from);
		}
		if(i < to){
			x += advance(k, f, s+i, x, &len);
			i++;
		}
		from = i;
	}
}

/* \n is a new line, \t a tab, and \ before anything else is that character */
char*
kunescape(char *s)
{
	char *t, *w;

	w = t = kmalloc(strlen(s)+1);
	for(; *s!=0; s++){
		if(*s == '\\' && s[1] != 0){
			s++;
			*w++ = *s == 'n' ? '\n' : *s == 't' ? '\t' : *s;
		}else
			*w++ = *s;
	}
	*w = 0;
	return t;
}

char*
kescape(char *s)
{
	char *t, *w;

	w = t = kmalloc(2*strlen(s)+1);
	for(; *s!=0; s++){
		if(*s == '\r')
			continue;
		if(*s == '\n' || *s == '\t' || *s == '\\')
			*w++ = '\\';
		*w++ = *s == '\n' ? 'n' : *s == '\t' ? 't' : *s;
	}
	*w = 0;
	return t;
}
